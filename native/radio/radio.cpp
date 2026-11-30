#include "radio.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sstream>
#include <stdexcept>

#include "log.h"
#include "receiver.h"
#include "spectrum.h"
#include "stream88xx.h"
#include "stream_cu.h"

#include <sys/resource.h>
#include <unistd.h>

namespace kp {

int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

namespace {
constexpr double kFs = 40e6;
constexpr double kEdge = 16.5e6;     // usable +- span at 40 MS/s (BW40 DFIR is flat to ~17 MHz)
constexpr double kStep = 20e6;       // a hump up to ~13 MHz wide is fully inside some step's span
constexpr double kCapture = 0.09;    // s of IQ per scan step (60 ms acquisition + ~300 lines)
constexpr double kPsdSpan = 0.012;   // s of it for the spectrum
constexpr int kSettleBanks = 40;     // ~8 ms after a retune (chip AGC)
// A watch at 40 MS/s that restarts this often falls back to 20 MS/s (same picture: the BW20 RX filter is
// +-10 MHz either way). A link that cannot carry 40 MS/s restarts every 0.2-0.3 s (Chrome's WebUSB: ~14k
// transfers/s against the 24.4k needed); a healthy one runs minutes without one.
constexpr int64_t kSnrEveryMs = 500;  // live SNR while watching (~2 % of a core at 20 MS/s)
constexpr double kSnrSpan = 8e6;      // +- span the BW20 RX filter passes flat (-3 dB at ~9.2 MHz)
constexpr int kFallbackFaults = 3;
constexpr int64_t kFallbackWindowMs = 5000;

double thread_cpu_s() {  // cpu time this thread has had: against the wall clock it tells a slow path from not running
  timespec ts{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// Raise this thread's priority (the USB stream thread must never miss a chip deadline; the DSP thread
// must keep up). Best effort: logs what the OS allowed.
// The USB stream thread goes above the others (kUsbNice): the chip gives up on a bank the host has not taken
// once the posted transfers are used up, while every queue after it holds far longer (kepyur-hd, Quest 3S).
constexpr int kUsbNice = -19;
void boost_thread(const char *what, int nice = -10) {
  const int tid = static_cast<int>(gettid());
  const int rc = setpriority(PRIO_PROCESS, tid, nice);
  KP_LOGI("radio: %s thread %d nice %d: %s", what, tid, nice, rc == 0 ? "ok" : "refused");
}

std::vector<double> scan_plan() {
  std::vector<double> p;
  // the common analog bands first (A, B, E, F, R: 5645..5945), then the low band (L: 5362..5621)
  for (double c = 5652e6; c <= 5940e6; c += kStep) p.push_back(c);
  for (double c = 5370e6; c <= 5630e6; c += kStep) p.push_back(c);
  return p;
}
}  // namespace

Radio::Radio(FrameSink frames) : _frames(std::move(frames)) {}

Radio::~Radio() { close(); }

bool Radio::is_open() const {
  std::lock_guard<std::mutex> l(_m);
  return _open;
}

bool Radio::superspeed() const {
  std::lock_guard<std::mutex> l(_m);
  return _superspeed;
}

void Radio::open(int fd) {
  close();
  auto log = std::make_shared<Logger>();
  auto rx = std::make_unique<wsdr::Receiver>(log);
  wsdr::RxSettings s;
  s.freq = 5769e6;
  s.rate_sel = 1;  // 40 MS/s
  s.wide = true;
  s.agc = true;
#ifndef __EMSCRIPTEN__  // (WebUSB reads are queued from JavaScript; not tried there)
  // 31 ms of queued USB reads at 40 MS/s: on a loaded Quest 3S the stream thread is away > 8 ms a few times a
  // minute and the default 256 (10 ms) then missed the chip's deadline (kepyur-hd, 2026-11-24)
  s.depth = 768;
#endif
  KP_LOGI("radio: opening adapter (%s)", fd >= 0 ? "Android fd" : "bus scan");
  rx->open(wsdr::kPid8812bu, s, -1, {}, fd);
  const auto caps = rx->caps();
  KP_LOGI("radio: %s, USB %s, fastest continuous rate %.1f MS/s", caps.chip.c_str(), caps.superspeed ? "3" : "2",
          wsdr::Receiver::rate_of(caps.min_rate_sel) / 1e6);
  if (!caps.superspeed) {
    // 40 MS/s does not stream on USB 2; open at a rate it can, so the stream still comes up for diagnostics
    s.rate_sel = caps.min_rate_sel;
    rx->set(s);
  }
  {
    std::lock_guard<std::mutex> l(_m);
    _superspeed = caps.superspeed;
    _paths = caps.paths;
    _chip = caps.chip;
    _open = true;
    _mode = Mode::Idle;
    _mode_epoch++;
    _req_hz = s.freq;
    _req_rate = s.rate_sel;
    _fallback = false;
  }
  _fd = fd;
  _reopens = 0;
  _banks = 0;
  _dropped = 0;
  for (auto &g : _usb_gaps) g = 0;
  _stop = false;
  _rx = std::move(rx);
  _ddropped = 0;
  _dsp = std::thread([this] { dsp_loop(); });
  _decoder = std::thread([this] { decode_loop(); });
  start_stream();
}

void Radio::start_stream() {
  _rx->start([this](const uint8_t *b, size_t n, const wsdr::BankMeta &m) {
    on_bank(b, n, m.seq, m.gen, m.fs, m.centre_hz, m.shift_hz);
  });
}

// On some USB 3 hosts (a Quest 3S; wifi-sdr FINDINGS, the C2H wedge) the chip's send path jams and no stream
// restart gets a packet out of it again: only a fresh bring-up does (about 1.6 s on the Quest). The receiver does
// this itself except with a granted fd (Android), which only its owner can open again.
bool Radio::reopen() {
  std::lock_guard<std::mutex> l(_rxm);
  if (_stop) return false;
  const auto t0 = now_ms();
  try {
    _rx->open(wsdr::kPid8812bu, _rx->settings(), -1, {}, _fd);
    start_stream();
  } catch (const std::exception &e) {
    KP_LOGE("radio: reopen failed: %s", e.what());
    return false;
  }
  _reopens++;
  KP_LOGI("radio: adapter reopened in %lld ms", (long long)(now_ms() - t0));
  return true;
}

void Radio::close() {
  _stop = true;
  _qcv.notify_all();
  if (_rx) {
    std::lock_guard<std::mutex> l(_rxm);
    _rx->stop();
  }
  if (_dsp.joinable()) _dsp.join();
  _dqcv.notify_all();
  if (_decoder.joinable()) _decoder.join();
  {
    std::lock_guard<std::mutex> l(_dqm);
    _dq.clear();
  }
  _fe.reset();
  for (FILE **f : {&_rec, &_rec_b})
    if (*f) std::fclose(*f), *f = nullptr;
  if (_rx) {
    _rx->close();
    _rx.reset();
    KP_LOGI("radio: closed");
  }
  std::lock_guard<std::mutex> l(_m);
  _open = false;
  _mode = Mode::Idle;
  std::lock_guard<std::mutex> q(_qm);
  _q.clear();
}

// Receiver stream thread: copy only.
void Radio::on_bank(const uint8_t *b, size_t n, uint64_t seq, uint32_t gen, double fs, double centre, double shift) {
  thread_local bool boosted = false;
  if (!boosted) {
    boosted = true;
    boost_thread("usb stream", kUsbNice);
  }
  // how long this thread went without a bank (they come every 0.2 ms): the chip's deadline is missed when it is
  // away for longer than the posted transfers last. Counted from 2, 5 and 8 ms; a restart's own gap is not.
  thread_local std::chrono::steady_clock::time_point last;
  thread_local uint32_t last_gen = ~0u;
  const auto t_now = std::chrono::steady_clock::now();
  if (gen == last_gen) {
    const double ms = std::chrono::duration<double, std::milli>(t_now - last).count();
    if (ms >= 2) _usb_gaps[ms >= 8 ? 2 : ms >= 5 ? 1 : 0]++;
  }
  last = t_now, last_gen = gen;
  std::vector<uint8_t> v;
  {
    std::lock_guard<std::mutex> l(_qm);
    if (!_pool.empty()) {
      v = std::move(_pool.back());
      _pool.pop_back();
    }
  }
  v.assign(b, b + n);
  {
    std::lock_guard<std::mutex> l(_qm);
    if (_q.size() >= _qcap) {
      _pool.push_back(std::move(_q.front().data));
      _q.pop_front();
      _dropped++;
    }
    _q.push_back(Bank{std::move(v), seq, gen, fs, centre, shift, t_now});
  }
  _banks++;
  _qcv.notify_one();
}

void Radio::tune(double hz, int rate_sel) {
  wsdr::RxSettings s = _rx->settings();
  s.freq = hz;
  s.rate_sel = rate_sel;
  s.wide = true;
  {
    std::lock_guard<std::mutex> l(_m);
    s.agc = _gain_db < 0;
    if (_gain_db >= 0) s.gain_db = _gain_db;
  }
  _rx->set(s);
  std::lock_guard<std::mutex> l(_m);
  _req_hz = hz;
  _req_rate = rate_sel;
}

void Radio::scan(double prefer_hz) {
  std::lock_guard<std::mutex> l(_m);
  _resume_hz = prefer_hz > 0 ? prefer_hz : _mode == Mode::Watch ? _watch_hz : 0;
  _mode = Mode::Scan;
  _mode_epoch++;
}

void Radio::watch(double hz) {
  std::lock_guard<std::mutex> l(_m);
  _watch_hz = hz;
  _mode = Mode::Watch;
  _mode_epoch++;
}

void Radio::stream_test(int rate_sel, double seconds) {
  std::lock_guard<std::mutex> l(_m);
  _mode = Mode::Test;
  _mode_epoch++;
  _req_rate = rate_sel;
  _test_end_ms = static_cast<int64_t>(seconds * 1000);
}

void Radio::idle() {
  std::lock_guard<std::mutex> l(_m);
  _mode = Mode::Idle;
  _mode_epoch++;
}

void Radio::set_watch_rate(int rate_sel) {
  std::lock_guard<std::mutex> l(_m);
  _watch_rate = rate_sel;
  _fallback = false;
}

void Radio::set_gain(double db) {
  std::lock_guard<std::mutex> l(_m);
  _gain_db = db;
}

void Radio::set_comb(bool on) {
  std::lock_guard<std::mutex> l(_m);
  _comb = on;
}

void Radio::set_antennas(int n) {
  std::lock_guard<std::mutex> l(_m);
  _ants_req = n == 2 ? 2 : 1;
}

void Radio::record(double seconds, const std::string &prefix) {
  std::lock_guard<std::mutex> l(_m);
  _rec_req_s = seconds;
  _rec_req_prefix = prefix;
}

std::vector<Pilot> Radio::pilots() {
  std::lock_guard<std::mutex> l(_m);
  return _pilots;
}

// out_b: path B beside it (the 8812BU's word carries both antennas: wifi-sdr stream_cu.h).
// The fields are wsdr::la_i / la_q / path_b_i / path_b_q's (12 bits each, from bit 0, 12, 24 and 36 of the
// little-endian word), cut from its 32-bit halves, each antenna in a loop of its own: those the NDK's Clang
// vectorises (2.5 x faster than through the 64-bit word; the same numbers).
void Radio::unpack(const Bank &b, std::vector<cf> &out, std::vector<cf> *out_b) {
  const size_t ns = b.data.size() / 8;
  const uint8_t *p = b.data.data();
  const auto s12 = [](uint32_t x, int lsb) { return static_cast<float>(static_cast<int32_t>(x << (20 - lsb)) >> 20); };
  out.resize(ns);
  float *a = reinterpret_cast<float *>(out.data());  // re, im, re, im ...
  for (size_t i = 0; i < ns; i++) {
    uint32_t lo;
    __builtin_memcpy(&lo, p + 8 * i, 4);
    a[2 * i] = s12(lo, 0);
    a[2 * i + 1] = s12(lo, 12);
  }
  if (!out_b) return;
  out_b->resize(ns);
  float *bb = reinterpret_cast<float *>(out_b->data());
  for (size_t i = 0; i < ns; i++) {
    uint32_t lo, hi;
    __builtin_memcpy(&lo, p + 8 * i, 4);
    __builtin_memcpy(&hi, p + 8 * i + 4, 4);
    const uint32_t x = lo >> 24 | hi << 8;  // bits 24 .. 55
    bb[2 * i] = s12(x, 0);
    bb[2 * i + 1] = s12(x, 12);
  }
}

void Radio::dsp_loop() {
  boost_thread("dsp");
  Bank b;
  _load_t0_ms = now_ms();
  double cpu_t0 = thread_cpu_s();
  uint64_t faults = 0, fault_banks = ~0ull, reopen_banks = ~0ull;
  int reopens_in_a_row = 0;
  // every stream fault's reason, as it happens (after a run of failed restarts only the last one is left).
  // True when this fault is a restart that failed: no bank since the fault before.
  const auto note_faults = [&](const wsdr::RxStatus &rs) {
    if (rs.restarts == faults) return false;
    const bool failed = _banks == fault_banks;
    faults = rs.restarts;
    fault_banks = _banks;
    KP_LOGW("radio: stream fault %llu: %s", (unsigned long long)faults, rs.last_fault.c_str());
    return failed;
  };
  while (!_stop) {
    bool idle;
    {
      std::unique_lock<std::mutex> l(_qm);
      _qcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_q.empty() || _stop; });
      idle = _q.empty();
      if (!idle) {
        b = std::move(_q.front());
        _q.pop_front();
      }
    }
    if (idle) {
      if (_stop) break;
      const wsdr::RxStatus rs = _rx->status();
      const bool failed = note_faults(rs);
#ifdef __EMSCRIPTEN__  // a reopen is not tried over WebUSB: as before, only a receiver that gave up ends the loop
      if (rs.running) continue;
      (void)failed, (void)reopen_banks, (void)reopens_in_a_row;
      KP_LOGE("radio: receiver stopped: %s", rs.error.c_str());
      break;
#else
      if (!failed && rs.running) continue;
      // a restart got nothing, or the receiver gave up: the jam above (or the adapter is gone, and reopen fails).
      // A Quest 3S has spells where every reopened stream jams again for minutes: it goes on for as long as the
      // adapter opens, slower after three with no bank (kepyur-hd).
      reopens_in_a_row = _banks == reopen_banks ? reopens_in_a_row + 1 : 1;
      KP_LOGW("radio: stream jammed (%s): reopening the adapter", rs.last_fault.c_str());
      if (reopens_in_a_row > 3) {
        std::unique_lock<std::mutex> l(_qm);
        _qcv.wait_for(l, std::chrono::seconds(std::min(reopens_in_a_row - 3, 5)), [&] { return _stop.load(); });
        if (_stop) break;
      }
      if (!reopen()) {
        KP_LOGE("radio: receiver stopped: %s", rs.last_fault.c_str());
        break;
      }
      faults = 0, fault_banks = ~0ull, reopen_banks = _banks;
      _fe_gen = ~0u;  // the watch takes the new stream as a restart
      continue;
#endif
    }
    const auto t0 = std::chrono::steady_clock::now();
    Mode mode;
    uint64_t epoch;
    {
      std::lock_guard<std::mutex> l(_m);
      mode = _mode;
      epoch = _mode_epoch;
    }
    const bool fresh = epoch != _epoch_seen;
    _epoch_seen = epoch;
    if (fresh) {
      // a mode change: set the radio up for it (a new watch builds a new decoder)
      _fe.reset();
      _combiner.reset();
      _ants = 1;
      _fe_gen = ~0u;
      if (mode == Mode::Watch) {
        double hz;
        {
          std::lock_guard<std::mutex> l(_m);
          hz = _watch_hz;
        }
        // Watch at 40 MS/s with the chip's AGC, or 20 MS/s after a fallback (watch_fault). Both on a 40 MHz
        // channel: at 20 MHz width the OFDM CCA/AGC froze the LA in 120-sample runs (wifi-sdr RxSettings::wide).
        int rate;
        {
          std::lock_guard<std::mutex> l(_m);
          rate = _fallback && _watch_rate == 1 ? 2 : _watch_rate;
          _watch_comb = _comb;  // a decoder rebuilt later in this watch (fallback, shift) keeps it
        }
        KP_LOGI("radio: watch %.3f MHz at %.0f MS/s", hz / 1e6, wsdr::Receiver::rate_of(rate) / 1e6);
        _watch_faults.clear();
        {
          std::lock_guard<std::mutex> l(_m);
          for (auto &v : _lat) v = 0;
        }
        _snr_psd.reset();
        _snr_t_ms = 0;
        {
          std::lock_guard<std::mutex> l(_m);
          _snr_db = -1;
        }
        tune(hz, rate);
      } else if (mode == Mode::Scan) {
        _plan = scan_plan();
        _step = 0;
        _cap.clear();
        _settle = -1;
        KP_LOGI("radio: scan, %zu steps", _plan.size());
        tune(_plan[0], 1);
      } else if (mode == Mode::Test) {
        int rate;
        {
          std::lock_guard<std::mutex> l(_m);
          rate = _req_rate;
          _test_result.clear();
        }
        _test_banks = _test_gaps = 0;
        _test_last_seq = 0;
        _test_t0_ms = 0;
        _test_fs = wsdr::Receiver::rate_of(rate);
        KP_LOGI("radio: stream test at %.1f MS/s", _test_fs / 1e6);
        tune(5769e6, rate);
      }
    }
    switch (mode) {
    case Mode::Watch: handle_watch(b); break;
    case Mode::Scan: handle_scan(b); break;
    case Mode::Test: handle_test(b); break;
    case Mode::Idle: break;
    }
    {
      std::lock_guard<std::mutex> l(_qm);
      if (_pool.size() < _qcap) _pool.push_back(std::move(b.data));
    }
    _busy_s += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const int64_t t = now_ms();
    if (t - _load_t0_ms >= 1000) {
      note_faults(_rx->status());
      const double cpu = thread_cpu_s();
      std::lock_guard<std::mutex> l(_m);
      _load = _busy_s / ((t - _load_t0_ms) / 1000.0);
      _cpu = (cpu - cpu_t0) / ((t - _load_t0_ms) / 1000.0);
      for (int a = 0; a < 2; a++) _ant_snr[a] = _combiner ? _combiner->snr_db(a) : 0;
      cpu_t0 = cpu;
      _busy_s = 0;
      _load_t0_ms = t;
      if (++_status_ticks % 5 == 0 && _mode == Mode::Watch)
        KP_LOGI("status: watch %.1f MHz, antennas %d (a %.0f b %.0f dB), cpu demod %.0f%% decode %.0f%%, dropped usb "
                "%llu decode %llu, restarts %llu, "
                "reopens %llu, %s %s lock %.2f fps %.0f, acq %llu lost %llu rephase %llu, cpu time: demod %.0f%% "
                "decode %.0f%%, usb gaps 2/5/8 ms: %llu/%llu/%llu, latency usb queue %.1f demod %.1f decode queue %.1f "
                "decode %.1f field %.1f display %.1f = %.1f ms", _watch_hz / 1e6, _ants.load(), _ant_snr[0],
                _ant_snr[1], _load * 100, _dload * 100,
                (unsigned long long)_dropped.load(), (unsigned long long)_ddropped.load(),
                (unsigned long long)(_rx ? _rx->status().restarts : 0), (unsigned long long)_reopens.load(),
                _vstats.std_name, _vstats.colour ? "colour" : "grey", _vstats.lock_recent, _fps,
                (unsigned long long)_vstats.acquisitions, (unsigned long long)_vstats.losses,
                (unsigned long long)_vstats.rephases, _cpu * 100, _dcpu * 100,
                (unsigned long long)_usb_gaps[0].load(), (unsigned long long)_usb_gaps[1].load(),
                (unsigned long long)_usb_gaps[2].load(), _lat[0], _lat[1], _lat[2], _lat[3], _lat[4],
                _display_ms.load(), _lat[0] + _lat[1] + _lat[2] + _lat[3] + _lat[4] + _display_ms.load());
    }
  }
}

// A stream restart during a watch. At 40 MS/s, kFallbackFaults of them within kFallbackWindowMs switch the
// watch to 20 MS/s for the rest of the session; true when it did (the bank in hand is from the old stream).
bool Radio::watch_fault(double hz) {
  if (_fe_fs != 40e6) return false;
  const int64_t t = now_ms();
  _watch_faults.push_back(t);
  while (!_watch_faults.empty() && t - _watch_faults.front() > kFallbackWindowMs) _watch_faults.pop_front();
  if (static_cast<int>(_watch_faults.size()) < kFallbackFaults) return false;
  {
    std::lock_guard<std::mutex> l(_m);
    _fallback = true;
  }
  KP_LOGW("radio: 40 MS/s restarted %zu times in %lld s: watching at 20 MS/s from now on", _watch_faults.size(),
          static_cast<long long>(kFallbackWindowMs / 1000));
  _watch_faults.clear();
  _fe.reset();
  _fe_gen = ~0u;
  tune(hz, 2);
  return true;
}

void Radio::measure_snr(const std::vector<cf> &iq, double fs) {
  if (!_snr_psd) {
    if (now_ms() - _snr_t_ms < kSnrEveryMs) return;
    _snr_psd = std::make_unique<Psd>(1024);
    _snr_have = 0;
    _snr_need = static_cast<size_t>(kPsdSpan * fs);
  }
  _snr_psd->add(iq.data(), iq.size());
  _snr_have += iq.size();
  if (_snr_have < _snr_need) return;
  const float snr = carrier_snr(_snr_psd->db(), fs, std::min(kSnrSpan, 0.4 * fs));
  _snr_psd.reset();
  _snr_t_ms = now_ms();
  std::lock_guard<std::mutex> l(_m);
  _snr_db = snr;
}

void Radio::handle_watch(Bank &b) {
  const auto t_in = std::chrono::steady_clock::now();
  double req;
  int req_rate;
  {
    std::lock_guard<std::mutex> l(_m);
    req = _req_hz;
    req_rate = _req_rate;
  }
  // ignore banks from before the retune (or the rate change of a fallback)
  if (std::fabs(b.centre_hz + b.shift_hz - req) > 1e3 || b.fs != wsdr::Receiver::rate_of(req_rate)) return;
  if (!_fe || b.fs != _fe_fs || b.shift_hz != _fe_shift) {
    DecoderOpts o;
    o.comb = _watch_comb;
    _fe = std::make_shared<FrontEnd>(b.fs, b.shift_hz, [this](const Frame &f) { on_frame(f); }, o);
    _fe_fs = b.fs;
    _fe_shift = b.shift_hz;
    bool two, asked;
    {
      std::lock_guard<std::mutex> l(_m);
      asked = _ants_req == 2;
      two = asked && _paths >= 2;
    }
    if (asked && !two) KP_LOGW("radio: one antenna (the adapter has one path)");
    _combiner = two ? std::make_unique<Combiner>(Combiner::skew_for(b.fs)) : nullptr;
    _ants = two ? 2 : 1;
    if (two) KP_LOGI("radio: two antennas");
  } else if (b.gen != _fe_gen) {
    // same settings: keep the decoder; it re-phases onto the restarted stream within a few lines
    std::string why;
    if (_rx) why = _rx->status().last_fault;
    KP_LOGW("radio: stream restarted (gen %u, %s), decoder keeps going", b.gen, why.c_str());
    if (watch_fault(req)) return;
  }
  _fe_gen = b.gen;
  unpack(b, _iq, _combiner ? &_iq_b : nullptr);
  record_bank(b);  // (each antenna as it came)
  if (_combiner) _combiner->process(_iq.data(), _iq_b.data(), _iq.size());
  measure_snr(_iq, b.fs);
  std::vector<float> d;
  {
    std::lock_guard<std::mutex> l(_dqm);
    if (!_dpool.empty()) {
      d = std::move(_dpool.back());
      _dpool.pop_back();
    }
  }
  _fe->demod(_iq.data(), _iq.size(), d);
  {
    std::lock_guard<std::mutex> l(_dqm);
    if (_dq.size() >= 128) {  // ~26 ms behind: drop the oldest (the decoder re-phases)
      _dpool.push_back(std::move(_dq.front().d));
      _dq.pop_front();
      _ddropped++;
    }
    const auto t_done = std::chrono::steady_clock::now();
    _dq.push_back(DBlock{_fe, std::move(d), std::chrono::duration<float, std::milli>(t_in - b.t).count(),
                         std::chrono::duration<float, std::milli>(t_done - t_in).count(), t_done});
  }
  _dqcv.notify_one();
}

// Debug recording: the watched IQ as int16 (LA value << 4, as wsdr_probe writes .cs16), whole banks. With two
// antennas B goes to PREFIX-b.cs16 as it comes off the adapter (not delayed: kp_replay --b lines it up itself).
void Radio::record_bank(const Bank &b) {
  if (!_rec) {
    double secs;
    std::string prefix;
    {
      std::lock_guard<std::mutex> l(_m);
      secs = _rec_req_s;
      prefix = _rec_req_prefix;
      _rec_req_s = 0;
    }
    if (secs <= 0) return;
    _rec = std::fopen((prefix + ".cs16").c_str(), "wb");
    if (!_rec) {
      KP_LOGE("record: cannot open %s.cs16", prefix.c_str());
      return;
    }
    std::setvbuf(_rec, nullptr, _IOFBF, 1 << 20);
    if (_combiner && !(_rec_b = std::fopen((prefix + "-b.cs16").c_str(), "wb"))) {
      KP_LOGE("record: cannot open %s-b.cs16", prefix.c_str());
      std::fclose(_rec);
      _rec = nullptr;
      return;
    }
    if (_rec_b) std::setvbuf(_rec_b, nullptr, _IOFBF, 1 << 20);
    _rec_prefix = prefix;
    _rec_left = static_cast<uint64_t>(secs * b.fs);
    _rec_samples = 0;
    _rec_fs = b.fs;
    _rec_centre = b.centre_hz;
    _rec_shift = b.shift_hz;
    KP_LOGI("record: %.1f s at %.0f MS/s -> %s.cs16", secs, b.fs / 1e6, prefix.c_str());
  }
  const size_t ns = std::min<uint64_t>(_iq.size(), _rec_left);
  std::vector<int16_t> buf(2 * ns);
  const auto write = [&](const std::vector<cf> &iq, FILE *f) {
    for (size_t i = 0; i < ns; i++) {
      buf[2 * i] = static_cast<int16_t>(static_cast<int>(iq[i].real()) * 16);
      buf[2 * i + 1] = static_cast<int16_t>(static_cast<int>(iq[i].imag()) * 16);
    }
    std::fwrite(buf.data(), 4, ns, f);
  };
  write(_iq, _rec);
  if (_rec_b) write(_iq_b, _rec_b);
  _rec_left -= ns;
  _rec_samples += ns;
  if (_rec_left == 0) {
    std::fclose(_rec);
    _rec = nullptr;
    const int ants = _rec_b ? 2 : 1;
    if (_rec_b) std::fclose(_rec_b), _rec_b = nullptr;
    if (FILE *j = std::fopen((_rec_prefix + ".json").c_str(), "w")) {
      std::fprintf(j, "{\"format\":\"cs16\",\"sample_rate\":%.0f,\"centre_hz\":%.0f,\"shift_hz\":%.0f,\"samples\":%llu,"
                   "\"antennas\":%d,\"source\":\"kepyur watch\"}\n", _rec_fs, _rec_centre, _rec_shift,
                   (unsigned long long)_rec_samples, ants);
      std::fclose(j);
    }
    KP_LOGI("record: done, %llu samples -> %s.cs16", (unsigned long long)_rec_samples, _rec_prefix.c_str());
  }
}

void Radio::decode_loop() {
  boost_thread("decode");
  std::shared_ptr<FrontEnd> cur;
  double busy = 0, cpu_t0 = thread_cpu_s();
  int64_t t0 = now_ms();
  while (!_stop) {
    DBlock blk;
    {
      std::unique_lock<std::mutex> l(_dqm);
      _dqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_dq.empty() || _stop; });
      if (_dq.empty()) continue;
      blk = std::move(_dq.front());
      _dq.pop_front();
    }
    const auto ta = std::chrono::steady_clock::now();
    if (blk.fe != cur) {
      cur = blk.fe;
      _frames_at_last = 0;
      _fps_t0_ms = now_ms();
      for (auto &s : _lat_sum) s = 0;
      _lat_n = 0;
    }
    _lat_blk[0] = blk.usb_q_ms, _lat_blk[1] = blk.demod_ms;
    _lat_blk[2] = std::chrono::duration<float, std::milli>(ta - blk.t_done).count();
    _lat_t = ta;
    cur->decode(blk.d.data(), blk.d.size());
    busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
    {
      std::lock_guard<std::mutex> l(_dqm);
      if (_dpool.size() < 256) _dpool.push_back(std::move(blk.d));
    }
    const int64_t t = now_ms();
    if (t - _fps_t0_ms >= 1000) {
      const auto s = cur->stats();
      std::lock_guard<std::mutex> l(_m);
      _vstats = s;
      for (int i = 0; i < 5; i++) _lat[i] = _lat_n ? static_cast<float>(_lat_sum[i] / _lat_n) : 0, _lat_sum[i] = 0;
      _lat_n = 0;
      _fps = static_cast<float>((s.frames - _frames_at_last) * 1000.0 / (t - _fps_t0_ms));
      _frames_at_last = s.frames;
      _fps_t0_ms = t;
    }
    if (t - t0 >= 1000) {
      const double cpu = thread_cpu_s();
      std::lock_guard<std::mutex> l(_m);
      _dload = busy / ((t - t0) / 1000.0);
      _dcpu = (cpu - cpu_t0) / ((t - t0) / 1000.0);
      cpu_t0 = cpu;
      busy = 0;
      t0 = t;
    }
  }
}

// Decode thread, from inside decode(): a frame is complete. The block in hand carried the end of its field.
void Radio::on_frame(const Frame &f) {
  for (int i = 0; i < 3; i++) _lat_sum[i] += _lat_blk[i];
  _lat_sum[3] += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - _lat_t).count();
  // the field went out when the next one's vertical sync began: its lines are from (lines a field - skip) down
  // to (lines a field - skip - active) line periods old then
  _lat_sum[4] += ((f.std == &kPal ? 312.5 : 262.5) - f.std->skip - f.std->active / 2.0) * f.std->T_us / 1e3;
  _lat_n++;
  _frames(f);
}

void Radio::handle_scan(Bank &b) {
  if (_step >= _plan.size()) return;
  const double req = _plan[_step];
  if (std::fabs(b.centre_hz + b.shift_hz - req) > 1e3 || b.fs != kFs) return;
  if (_settle < 0) {
    _settle = kSettleBanks;
    _cap.clear();
    _cap_need = static_cast<size_t>(kPsdSpan * kFs);  // first just enough for the spectrum
    _humps.clear();
  }
  if (_settle > 0) {
    _settle--;
    _cap_last_seq = b.seq;
    return;
  }
  if (!_cap.empty() && b.seq != _cap_last_seq + 1) _cap.clear();  // a gap: start the capture over
  _cap_last_seq = b.seq;
  _cap_centre = b.centre_hz;
  const size_t ns = b.data.size() / 8;
  const uint8_t *p = b.data.data();
  for (size_t i = 0; i < ns && _cap.size() < _cap_need; i++) {
    uint64_t w;
    std::memcpy(&w, p + 8 * i, 8);
    _cap.emplace_back(static_cast<int16_t>(wsdr::la_i(w)), static_cast<int16_t>(wsdr::la_q(w)));
  }
  if (_cap.size() < _cap_need) return;
  if (_cap_need < static_cast<size_t>(kCapture * kFs)) {
    // spectrum first: a step with no candidate is done now; otherwise keep capturing for the sync check
    std::vector<cf> x(_cap.size());
    for (size_t i = 0; i < _cap.size(); i++) x[i] = cf(_cap[i].real(), _cap[i].imag());
    Psd psd(1024);
    psd.add(x.data(), x.size());
    _humps = find_humps(psd.db(), kFs, kEdge);
    if (!_humps.empty()) {
      _cap_need = static_cast<size_t>(kCapture * kFs);
      return;
    }
  }
  scan_step_done();
}

void Radio::scan_step_done() {
  const double centre = _cap_centre;  // the samples are centred on the hardware centre, not the request
  // start the next retune now; the chip settles while this step is analysed
  _step++;
  if (_step < _plan.size()) {
    tune(_plan[_step], 1);
    _settle = -1;
  }
  std::vector<cf> x(_humps.empty() ? 0 : _cap.size());
  for (size_t i = 0; i < x.size(); i++) x[i] = cf(_cap[i].real(), _cap[i].imag());
  const auto humps = _humps;
  std::vector<Pilot> found;
  for (const auto &h : humps) {
    const auto vc = check_video(x.data(), x.size(), kFs, h.offset_hz);
    const double mhz = (centre + h.offset_hz) / 1e6;
    KP_LOGI("scan: %.1f MHz hump %+.2f MHz (%.1f MHz wide, %.1f dB) -> %s %s lock %.2f", centre / 1e6,
            h.offset_hz / 1e6, h.width_hz / 1e6, h.snr_db, vc.video ? "VIDEO" : "no video", vc.std_name, vc.lock);
    if (!vc.video) continue;
    Pilot pl;
    pl.mhz = mhz;
    const auto *ch = nearest_channel(mhz);
    pl.name = ch ? ch->name : "";
    pl.std_name = vc.std_name;
    pl.snr_db = h.snr_db;
    pl.lock = vc.lock;
    pl.seen_ms = now_ms();
    found.push_back(pl);
  }
  bool done = _step >= _plan.size();
  double next_watch = 0;
  {
    std::lock_guard<std::mutex> l(_m);
    for (const auto &f : found) {
      auto it = std::find_if(_pilots.begin(), _pilots.end(), [&](const Pilot &p) { return std::fabs(p.mhz - f.mhz) < 4; });
      if (it == _pilots.end()) _pilots.push_back(f);
      else if (f.snr_db >= it->snr_db - 3) *it = f;  // prefer the newer sighting unless much weaker
      else it->seen_ms = f.seen_ms;
    }
    std::sort(_pilots.begin(), _pilots.end(), [](const Pilot &a, const Pilot &b) { return a.snr_db > b.snr_db; });
    if (done) {
      // after a scan: the pilot watched before, if still there, else the strongest seen in this scan
      const int64_t scan_start = now_ms() - 60000;
      for (const auto &p : _pilots)
        if (_resume_hz > 0 && std::fabs(p.mhz * 1e6 - _resume_hz) < 4e6) next_watch = p.mhz * 1e6;
      if (next_watch == 0)
        for (const auto &p : _pilots)
          if (p.seen_ms >= scan_start) {
            next_watch = p.mhz * 1e6;
            break;
          }
      if (next_watch == 0 && _resume_hz > 0) next_watch = _resume_hz;
      KP_LOGI("scan: done, %zu pilot(s)%s", _pilots.size(), next_watch > 0 ? ", watching" : "");
      if (next_watch > 0) {
        _watch_hz = next_watch;
        _mode = Mode::Watch;
      } else {
        _mode = Mode::Idle;
      }
      _mode_epoch++;
    }
  }
  _cap.clear();
}

void Radio::handle_test(Bank &b) {
  if (std::fabs(b.fs - _test_fs) > 1) return;
  const int64_t t = now_ms();
  if (_test_t0_ms == 0) {
    _test_t0_ms = t;
    _test_last_seq = b.seq;
    _test_gen = b.gen;
    _test_runs = 1;
    KP_LOGI("test: first bank at %.1f MS/s (gen %u)", b.fs / 1e6, b.gen);
  } else if (b.gen != _test_gen) {
    _test_gen = b.gen;  // a stream restart (seq starts over): counted as a run, not as a gap
    _test_runs++;
    KP_LOGW("test: stream restarted (gen %u): %s", b.gen, _rx->status().last_fault.c_str());
  } else if (b.seq != _test_last_seq + 1) {
    _test_gaps++;
  }
  _test_last_seq = b.seq;
  _test_banks++;
  const double el = (t - _test_t0_ms) / 1000.0;
  const double expect = el * b.fs / wsdr::Stream8822b::kBankSamples;
  std::ostringstream o;
  o << "{\"rate_msps\":" << b.fs / 1e6 << ",\"seconds\":" << el << ",\"banks\":" << _test_banks
    << ",\"expected\":" << static_cast<uint64_t>(expect) << ",\"seq_gaps\":" << _test_gaps
    << ",\"stream_runs\":" << _test_runs
    << ",\"restarts\":" << _rx->status().restarts << ",\"queue_dropped\":" << _dropped.load()
    << ",\"done\":" << (el * 1000 >= _test_end_ms ? "true" : "false") << "}";
  std::lock_guard<std::mutex> l(_m);
  _test_result = o.str();
  if (el * 1000 >= _test_end_ms) {
    KP_LOGI("test: result %s", _test_result.c_str());
    _mode = Mode::Idle;
    _mode_epoch++;
  }
}

static std::string jstr(const std::string &s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    if (static_cast<unsigned char>(c) < 0x20) continue;
    o += c;
  }
  return o + "\"";
}

std::string Radio::status_json() {
  std::ostringstream o;
  wsdr::RxStatus rs;
  if (_rx) rs = _rx->status();
  std::lock_guard<std::mutex> l(_m);
  static const char *modes[] = {"idle", "scan", "watch", "test"};
  o << "{\"open\":" << (_open ? "true" : "false") << ",\"usb3\":" << (_superspeed ? "true" : "false")
    << ",\"chip\":" << jstr(_chip) << ",\"rx_state\":" << jstr(wsdr::rx_state_name(rs.state))
    << ",\"rx_error\":" << jstr(rs.error) << ",\"last_fault\":" << jstr(rs.last_fault)
    << ",\"mode\":\"" << modes[static_cast<int>(_mode)] << "\",\"freq_hz\":" << _req_hz
    << ",\"watch_hz\":" << _watch_hz << ",\"fs\":" << rs.fs << ",\"banks\":" << _banks.load()
    << ",\"dropped\":" << _dropped.load() << ",\"decode_dropped\":" << _ddropped.load()
    << ",\"restarts\":" << rs.restarts << ",\"reopens\":" << _reopens.load() << ",\"dsp_load\":" << _load << ",\"decode_load\":" << _dload
    << ",\"watch_msps\":" << (_mode == Mode::Watch ? wsdr::Receiver::rate_of(_req_rate) / 1e6 : 0)
    << ",\"fallback\":" << (_fallback ? "true" : "false") << ",\"antennas\":" << _ants.load();
  if (_mode == Mode::Watch && _ants == 2) o << ",\"ant_snr_db\":[" << _ant_snr[0] << "," << _ant_snr[1] << "]";
  if (_mode == Mode::Watch && _snr_db >= 0) o << ",\"snr_db\":" << _snr_db;
  if (_mode == Mode::Watch && _lat[4] > 0) {
    const float disp = _display_ms;
    o << ",\"latency\":{\"usb_q\":" << _lat[0] << ",\"demod\":" << _lat[1] << ",\"decode_q\":" << _lat[2]
      << ",\"decode\":" << _lat[3] << ",\"field\":" << _lat[4] << ",\"display\":" << disp
      << ",\"total\":" << _lat[0] + _lat[1] + _lat[2] + _lat[3] + _lat[4] + disp << "}";
  }
  if (_mode == Mode::Scan) o << ",\"scan_step\":" << _step << ",\"scan_steps\":" << _plan.size();
  o << ",\"video\":{\"locked\":" << (!_vstats.acquiring && _vstats.lock_recent > 0.5f ? "true" : "false")
    << ",\"lock\":" << _vstats.lock_recent << ",\"std\":" << jstr(_vstats.std_name) << ",\"fps\":" << _fps
    << ",\"acquisitions\":" << _vstats.acquisitions << ",\"losses\":" << _vstats.losses
    << ",\"rephases\":" << _vstats.rephases << ",\"colour\":" << (_vstats.colour ? "true" : "false") << "}";
  o << ",\"test\":" << (_test_result.empty() ? "null" : _test_result);
  o << ",\"pilots\":[";
  const int64_t t = now_ms();
  for (size_t i = 0; i < _pilots.size(); i++) {
    const auto &p = _pilots[i];
    o << (i ? "," : "") << "{\"mhz\":" << p.mhz << ",\"name\":" << jstr(p.name) << ",\"std\":" << jstr(p.std_name)
      << ",\"snr\":" << p.snr_db << ",\"age_s\":" << (t - p.seen_ms) / 1000 << "}";
  }
  o << "]}";
  return o.str();
}

}  // namespace kp
