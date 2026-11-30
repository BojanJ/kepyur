#include "radio.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <sstream>
#include <stdexcept>

#include "blocks.h"
#include "cores.h"
#include "log.h"
#include "receiver.h"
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
double thread_cpu_s() {  // cpu time this thread has had: against the wall clock it tells a slow path from not running
  timespec ts;
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return ts.tv_sec + ts.tv_nsec * 1e-9;
}
constexpr double kFs = 40e6;
constexpr int kRate = 1;              // rate_sel: 40 MS/s (HDZero occupies 23.4 MHz)
constexpr double kScanCapture = 0.03; // s of IQ per scan step: the decoder's lock-on reads ~10 ms, then tracks
constexpr int kSettleBanks = 40;      // ~8 ms after a retune
constexpr int kGainBanks = 488;       // the gain controller's stretch: 100 ms

// Raise this thread's priority (the USB stream thread must never miss a chip deadline; the DSP thread
// must keep up). Best effort: logs what the OS allowed.
// The USB stream thread goes above the others (kUsbNice): the chip gives up on a bank the host has not taken within
// ~10 ms (256 transfers posted), while every queue after it holds 50 ms. With two antennas on a Quest the threads
// here wait a fifth of their time for a core, and at equal priority the stream restarted 3-4 times a minute.
constexpr int kUsbNice = -19;
void boost_thread(const char *what, int nice = -10) {
  const int tid = static_cast<int>(gettid());
  const int rc = setpriority(PRIO_PROCESS, tid, nice);
  KP_LOGI("radio: %s thread %d nice %d: %s", what, tid, nice, rc == 0 ? "ok" : "refused");
}

// One bank of LA words -> int16 I, Q as wsdr_probe writes .cs16 (the LA value x 16): what the decoder was checked on.
void unpack(const std::vector<uint8_t> &data, std::vector<int16_t> &out) {
  const size_t ns = data.size() / 8;
  out.resize(2 * ns);
  const uint8_t *p = data.data();
  for (size_t i = 0; i < ns; i++) {
    uint64_t w;
    std::memcpy(&w, p + 8 * i, 8);
    out[2 * i] = static_cast<int16_t>(wsdr::la_i(w) * 16);
    out[2 * i + 1] = static_cast<int16_t>(wsdr::la_q(w) * 16);
  }
}

// The same with path B beside it: the 8812BU's word carries both antennas (wifi-sdr stream_cu.h).
void unpack2(const std::vector<uint8_t> &data, std::vector<int16_t> &a, std::vector<int16_t> &b) {
  const size_t ns = data.size() / 8;
  a.resize(2 * ns), b.resize(2 * ns);
  const uint8_t *p = data.data();
  for (size_t i = 0; i < ns; i++) {
    uint64_t w;
    std::memcpy(&w, p + 8 * i, 8);
    a[2 * i] = static_cast<int16_t>(wsdr::la_i(w) * 16);
    a[2 * i + 1] = static_cast<int16_t>(wsdr::la_q(w) * 16);
    b[2 * i] = static_cast<int16_t>(wsdr::path_b_i(w, false) * 16);
    b[2 * i + 1] = static_cast<int16_t>(wsdr::path_b_q(w, false) * 16);
  }
}
}  // namespace

Radio::Radio(FrameSink frames)
    : _frames(std::move(frames)), _on_cells([this](const uint8_t *c, size_t n) { on_cells(c, n); }) {}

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
  s.freq = kRaceband[0].second;
  s.rate_sel = kRate;
  s.wide = true;
  // 31 ms of queued USB reads at 40 MS/s: on a loaded Quest 3S the stream thread is away > 8 ms a few times a
  // minute and the default 256 (10 ms) then missed the chip's deadline (2026-11-24)
  s.depth = 768;
  {
    std::lock_guard<std::mutex> l(_m);
    s.agc = _gain_db < 0;
    s.gain_db = _gain_db >= kGainAuto ? kGainStart : std::max(_gain_db, 0.0);
  }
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
    _gain_max = caps.gain_max;
    _paths = caps.paths;
    _chip = caps.chip;
    _open = true;
    _mode = Mode::Idle;
    _mode_epoch++;
    _req_hz = s.freq;
  }
  _fd = fd;
  _reopens = 0;
  _banks = 0;
  _dropped = 0;
  _ddropped = 0;
  _fdropped = 0;
  _edropped = 0;
  _stop = false;
  _rx = std::move(rx);
  _b_quit = false;
  _dsp_b = std::thread([this] { resample_b_loop(); });
  _dsp = std::thread([this] { dsp_loop(); });
  _frontend = std::thread([this] { frontend_loop(); });
  _equalizer = std::thread([this] { equalize_loop(); });
  _decoder = std::thread([this] { decode_loop(); });
  start_stream();
}

void Radio::start_stream() {
  _rx->start([this](const uint8_t *b, size_t n, const wsdr::BankMeta &m) {
    on_bank(b, n, m.seq, m.gen, m.fs, m.centre_hz, m.shift_hz);
  });
}

// On some USB 3 hosts (a Quest 3S; wifi-sdr FINDINGS, the C2H wedge) the chip's send path jams and no stream
// restart gets a packet out of it again: only a fresh bring-up does (about 1.6 s on the Quest).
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
  _bcv.notify_all();
  if (_rx) {
    std::lock_guard<std::mutex> l(_rxm);
    _rx->stop();
  }
  if (_dsp.joinable()) _dsp.join();
  {
    std::lock_guard<std::mutex> l(_bm);
    _b_quit = true;
  }
  _bcv.notify_all();
  if (_dsp_b.joinable()) _dsp_b.join();
  _fqcv.notify_all();
  if (_frontend.joinable()) _frontend.join();
  {
    std::lock_guard<std::mutex> l(_fqm);
    _fq.clear();
  }
  _eqcv.notify_all();
  if (_equalizer.joinable()) _equalizer.join();
  {
    std::lock_guard<std::mutex> l(_eqm);
    _eq.clear();
  }
  _dqcv.notify_all();
  if (_decoder.joinable()) _decoder.join();
  {
    std::lock_guard<std::mutex> l(_dqm);
    _dq.clear();
  }
  _rs.reset();
  {
    std::lock_guard<std::mutex> l(_bm);
    _bq.clear();
  }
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
  // away for longer than the posted transfers last (~10 ms). Counted from 2, 5 and 8 ms; a restart's own gap is not.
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
    _q.push_back(Bank{std::move(v), seq, gen, fs, centre, shift});
  }
  _banks++;
  _qcv.notify_one();
}

void Radio::tune(double hz) {
  wsdr::RxSettings s = _rx->settings();
  s.freq = hz;
  s.rate_sel = kRate;
  s.wide = true;
  {
    std::lock_guard<std::mutex> l(_m);
    s.agc = _gain_db < 0;
    s.gain_db = _gain_db >= kGainAuto ? _agc.gain() : std::max(_gain_db, 0.0);
    _gain_now = s.agc ? -1 : s.gain_db;
  }
  _rx->set(s);
  std::lock_guard<std::mutex> l(_m);
  _req_hz = hz;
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

void Radio::idle() {
  std::lock_guard<std::mutex> l(_m);
  _mode = Mode::Idle;
  _mode_epoch++;
}

void Radio::set_gain(double db) {
  std::lock_guard<std::mutex> l(_m);
  _gain_db = db;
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

std::vector<Channel> Radio::channels() {
  std::lock_guard<std::mutex> l(_m);
  return _channels;
}

void Radio::dsp_loop() {
  boost_thread("dsp");
  Bank b;
  _load_t0_ms = now_ms();
  double cpu_t0 = thread_cpu_s(), cpu_b_t0 = 0;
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
      if (!note_faults(rs) && rs.running) continue;
      // a restart got nothing, or the receiver gave up: the jam above (or the adapter is gone, and reopen fails).
      // A Quest 3S has spells where every reopened stream jams again for minutes: stopping there left a dead
      // receiver until a replug, so it goes on for as long as the adapter opens, slower after three with no bank.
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
      _rs_gen = ~0u;  // the watch takes the new stream as a restart
      continue;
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
      // a mode change: set the radio up for it (a new watch builds a new resampler and front end)
      _rs.reset();
      _rs_gen = ~0u;
      _agc = GainControl(kGainStart, _gain_max);
      _lv_power = _lv_power_b = 0;
      _lv_banks = 0;
      {
        std::scoped_lock l(_bm, _fqm);
        for (auto &f : _bq) _bpool.push_back(std::move(f.iq_b)), recycle(f);
        _bq.clear();
        for (auto &f : _fq) recycle(f);
        _fq.clear();
      }
      {
        std::lock_guard<std::mutex> l(_eqm);
        for (auto &e : _eq) _epool.push_back(std::move(e.syms));
        _eq.clear();
      }
      {
        std::lock_guard<std::mutex> l(_dqm);
        for (auto &c : _dq) _dpool.push_back(std::move(c));
        _dq.clear();
      }
      if (mode == Mode::Watch) {
        double hz;
        {
          std::lock_guard<std::mutex> l(_m);
          hz = _watch_hz;
          _faults.clear();
          _vstat = {};
          _osd = {}, _osd_gen++;
        }
        KP_LOGI("radio: watch %.3f MHz", hz / 1e6);
        tune(hz);
      } else if (mode == Mode::Scan) {
        _step = 0;
        _cap.clear();
        _found.clear();
        _settle = -1;
        KP_LOGI("radio: scan, %zu channels", kRaceband.size());
        tune(kRaceband[0].second);
      }
    }
    switch (mode) {
    case Mode::Watch: handle_watch(b); break;
    case Mode::Scan: handle_scan(b); break;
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
      double busy_b, cpu_b;
      {
        std::lock_guard<std::mutex> l(_bm);
        busy_b = _b_busy_s, cpu_b = _b_cpu_s;
        _b_busy_s = 0;
      }
      const double cpu = thread_cpu_s();
      std::lock_guard<std::mutex> l(_m);
      _load = _busy_s / ((t - _load_t0_ms) / 1000.0);
      _load_b = busy_b / ((t - _load_t0_ms) / 1000.0);
      _cpu = (cpu - cpu_t0) / ((t - _load_t0_ms) / 1000.0), _cpu_b = (cpu_b - cpu_b_t0) / ((t - _load_t0_ms) / 1000.0);
      cpu_t0 = cpu, cpu_b_t0 = cpu_b;
      _busy_s = 0;
      _load_t0_ms = t;
      if (++_status_ticks % 5 == 0 && _mode == Mode::Watch)
        KP_LOGI("status: watch %.1f MHz, antennas %d, cpu resample %.0f%% resample b %.0f%% front end %.0f%% equalize %.0f%% decode %.0f%%, dropped "
                "usb %llu front end %llu equalize %llu decode %llu, restarts %llu, reopens %llu, re-pins %llu, %s carrier %.0f Hz "
                "clock %.1f ppm evm %.1f dB, frames %llu dropped %llu, fps %.0f, gain %.0f dB level %.0f (a %.0f b %.0f), cpu time: "
                "resample %.0f%% b %.0f%% front end %.0f%% equalize %.0f%% decode %.0f%%, usb gaps 2/5/8 ms: %llu/%llu/%llu",
                _watch_hz / 1e6, _ants.load(), _load * 100, _load_b * 100, _fload * 100, _eload * 100, _dload * 100,
                (unsigned long long)_dropped.load(), (unsigned long long)_fdropped.load(),
                (unsigned long long)_edropped.load(), (unsigned long long)_ddropped.load(),
                (unsigned long long)(_rx ? _rx->status().restarts : 0), (unsigned long long)_reopens.load(),
                (unsigned long long)_repins.load(),
                _vstat.locked ? "locked" : "searching", _vstat.carrier_hz, _vstat.clock_ppm, _vstat.evm_db,
                (unsigned long long)_vstat.frames, (unsigned long long)_vstat.dropped, _fps, _gain_now, _level_rms, _level_a, _level_b,
                _cpu * 100, _cpu_b * 100, _fcpu * 100, _ecpu * 100, _dcpu * 100, (unsigned long long)_usb_gaps[0].load(),
                (unsigned long long)_usb_gaps[1].load(), (unsigned long long)_usb_gaps[2].load());
    }
  }
}

void Radio::handle_watch(Bank &b) {
  double req;
  {
    std::lock_guard<std::mutex> l(_m);
    req = _req_hz;
  }
  // ignore banks from before the retune
  if (std::fabs(b.centre_hz + b.shift_hz - req) > 1e3 || b.fs != kFs) return;
  if (!_rs || b.shift_hz != _rs_shift) {
    // the carrier sits at shift_hz (requested - hardware centre) in the samples
    _rs = std::make_unique<hdz::Resampler>(b.shift_hz);
    _rs_shift = b.shift_hz;
    _watch_id++;
    bool two, asked;
    {
      std::lock_guard<std::mutex> l(_m);
      asked = _ants_req == 2;
      two = asked && _paths >= 2;
    }
    if (asked && !two) KP_LOGW("radio: one antenna (the adapter has one path)");
    if (two) _rs->remove_dc();  // the offset of both antennas is taken out (resample.h); B's side: resample_b_loop
    _two = two;
    _ants = two ? 2 : 1;
    _lv_power = _lv_power_b = 0;
    _lv_banks = 0;
    KP_LOGI("radio: watching, carrier at %+.3f MHz of the centre %.1f MHz, %s", b.shift_hz / 1e6, b.centre_hz / 1e6,
            two ? "two antennas" : "one antenna");
  } else if (b.gen != _rs_gen) {
    // same settings: keep the front end; it re-locks onto the restarted stream within a frame
    std::string why;
    if (_rx) why = _rx->status().last_fault;
    KP_LOGW("radio: stream restarted (gen %u, %s), front end keeps going", b.gen, why.c_str());
    std::lock_guard<std::mutex> l(_m);
    _faults.add(now_ms());
  }
  _rs_gen = b.gen;
  if (_two) unpack2(b.data, _iq, _iq_b);
  else unpack(b.data, _iq);
  record_bank(b);
  gain_bank();
  std::vector<std::complex<float>> y;
  {
    std::lock_guard<std::mutex> l(_fqm);
    if (!_fpool.empty()) {
      y = std::move(_fpool.back());
      _fpool.pop_back();
    }
  }
  const size_t pairs = _iq.size() / 2;
  y.resize(pairs * hdz::Resampler::UP / hdz::Resampler::DOWN + 2);
  y.resize(_rs->process(_iq.data(), pairs, y.data()));
  FBlock blk{std::move(y), {}, {}, _watch_id, _rs_shift};
  if (_two) {  // on to antenna B's resampler (resample_b_loop), which queues it for the front end
    {
      std::unique_lock<std::mutex> l(_bm);
      _bcv.wait(l, [&] { return _bq.size() < kBQueue || _stop; });
      blk.iq_b = std::move(_iq_b);
      if (!_bpool.empty()) {
        _iq_b = std::move(_bpool.back());
        _bpool.pop_back();
      }
      _bq.push_back(std::move(blk));
    }
    _bcv.notify_all();
    return;
  }
  queue_block(blk);
}

void Radio::queue_block(FBlock &blk) {
  {
    std::lock_guard<std::mutex> l(_fqm);
    if (_fq.size() >= kFrontEndQueue) {  // the front end is behind: drop the oldest block (it re-locks), never wait
      recycle(_fq.front());
      _fq.pop_front();
      _fdropped++;
    }
    _fq.push_back(std::move(blk));
  }
  _fqcv.notify_one();
}

void Radio::recycle(FBlock &f) {
  if (_fpool.size() >= 2 * kFrontEndQueue) return;
  _fpool.push_back(std::move(f.y));
  if (f.y_b.capacity()) _fpool.push_back(std::move(f.y_b));
}

// Antenna B's half of handle_watch: each block's bank of B through the delay and B's resampler, then the block to
// the front end's queue. A's resampler and this one are built for the same watch and see the same banks, so the two
// halves of a block come out the same length.
void Radio::resample_b_loop() {
  boost_thread("dsp b");
  std::unique_ptr<hdz::Resampler> rs;
  hdz::AntennaPrep prep;
  uint64_t watch = 0;
  std::unique_lock<std::mutex> l(_bm);
  for (;;) {
    _bcv.wait(l, [&] { return !_bq.empty() || _b_quit; });
    if (_bq.empty()) return;
    FBlock blk = std::move(_bq.front());
    _bq.pop_front();
    l.unlock();
    _bcv.notify_all();  // room for the DSP thread
    const auto t0 = std::chrono::steady_clock::now();
    if (!rs || blk.watch != watch) {
      rs = std::make_unique<hdz::Resampler>(blk.shift);
      rs->remove_dc();
      prep = {};
      watch = blk.watch;
    }
    {
      std::lock_guard<std::mutex> f(_fqm);
      if (!_fpool.empty()) {
        blk.y_b = std::move(_fpool.back());
        _fpool.pop_back();
      }
    }
    const size_t pairs = blk.iq_b.size() / 2;
    prep.process(blk.iq_b.data(), pairs);
    blk.y_b.resize(pairs * hdz::Resampler::UP / hdz::Resampler::DOWN + 2);
    rs->process(blk.iq_b.data(), pairs, blk.y_b.data());
    blk.y_b.resize(blk.y.size());  // (the same count by construction; the front end reads this many of both)
    std::vector<int16_t> iq_b = std::move(blk.iq_b);
    queue_block(blk);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double cpu = thread_cpu_s();
    l.lock();
    _bpool.push_back(std::move(iq_b));
    _b_busy_s += s, _b_cpu_s = cpu;
  }
}

void Radio::gain_bank() {
  // shortcut: every 16th sample and no DC removal (the chip's DC is ~2.4 of 2048, far under kLow)
  for (size_t i = 0; i + 1 < _iq.size(); i += 32) {
    const double a = _iq[i] / 16.0, q = _iq[i + 1] / 16.0;
    _lv_power += a * a + q * q;
  }
  if (_two)
    for (size_t i = 0; i + 1 < _iq_b.size(); i += 32) {
      const double a = _iq_b[i] / 16.0, q = _iq_b[i + 1] / 16.0;
      _lv_power_b += a * a + q * q;
    }
  if (++_lv_banks < kGainBanks) return;
  // two antennas share the gain: it follows the stronger one, or that one would be pushed into overload
  const double n = kGainBanks * (_iq.size() / 32), rms_a = std::sqrt(_lv_power / n), rms_b = std::sqrt(_lv_power_b / n);
  const double rms = std::max(rms_a, rms_b);
  _lv_power = _lv_power_b = 0;
  _lv_banks = 0;
  bool follow;
  {
    std::lock_guard<std::mutex> l(_m);
    _level_rms = rms, _level_a = rms_a, _level_b = rms_b;
    follow = _gain_db >= kGainAuto && _gain_max > 0;
  }
  if (!follow) return;
  const double before = _agc.gain(), g = _agc.update(rms);
  if (g == before) return;
  // the gain alone: the stream applies it while it runs (wifi-sdr FINDINGS "Gain changes while streaming")
  wsdr::RxSettings s = _rx->settings();
  s.gain_db = g;
  _rx->set(s);
  KP_LOGD("gain: level %.0f, %.0f -> %.0f dB", rms, before, g);
  std::lock_guard<std::mutex> l(_m);
  _gain_now = g;
}

void Radio::frontend_loop() {
  boost_thread("front end");
  // One core faster than the rest (a phone's X925, the only one with margin for the front end: native/README.md):
  // the front end stays on it. Cores alike (a Quest 3S): the scheduler's choice. Pinned to one of four there, the
  // thread stood still for milliseconds whenever that core was given to something else.
  bool alone = false;
  const int fastest = fastest_core(&alone);
  int core = -2;  // where it is kept: -1 nowhere, -2 not decided yet
  std::shared_ptr<hdz::FrontEnd> fe;  // shared with the batches the equalizer thread still holds
  uint64_t watch = 0;
  double busy = 0;
  int64_t t0 = now_ms(), t_pin = t0;
  auto t_prev = std::chrono::steady_clock::now();  // the block before: when it was taken, the cpu time then
  double cpu_prev = thread_cpu_s(), cpu_t0 = cpu_prev;
  bool deep = false;  // the queue is half full and that was logged
  while (!_stop) {
    FBlock blk;
    bool have = false;
    size_t depth = 0;
    {
      std::unique_lock<std::mutex> l(_fqm);
      _fqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_fq.empty() || _stop; });
      if (!_fq.empty()) {
        blk = std::move(_fq.front());
        _fq.pop_front();
        have = true;
        depth = _fq.size();
      }
    }
    if (!have && fe) {  // 200 ms without samples: not watching (or the stream stalled): drop the old status
      fe.reset();
      std::lock_guard<std::mutex> l(_m);
      _vstat = {};
    }
    if (have) {
      const auto ta = std::chrono::steady_clock::now();
      // A stall, for reading after a flight: a block 20 ms after the one before (they come every 0.2 ms), or the queue
      // half full. Long with the cpu = a slow path here; long without = this thread did not run (queue deep) or no
      // samples came (queue empty); deep without a long block = every block slow (see the load).
      const double gap = std::chrono::duration<double>(ta - t_prev).count(), cpu = thread_cpu_s();
      const bool was_deep = deep;
      deep = depth >= (deep ? kFrontEndQueue / 8 : kFrontEndQueue / 2);
      if (fe && blk.watch == watch && (gap >= 0.020 || (deep && !was_deep)))
        KP_LOGW("stall: front end: %.1f ms since the block before, %.1f ms of it on the cpu, queue %zu of %zu, busy "
                "%.0f of the last %lld ms, dropped front end %llu",
                gap * 1e3, (cpu - cpu_prev) * 1e3, depth, kFrontEndQueue, busy * 1e3, (long long)(now_ms() - t0),
                (unsigned long long)_fdropped.load());
      t_prev = ta;
      cpu_prev = cpu;
      if (!fe || blk.watch != watch) {
        fe = std::make_shared<hdz::FrontEnd>(blk.shift, 8, blk.y_b.empty() ? 1 : 2);
        watch = blk.watch;
      }
      std::vector<hdz::EqIn> syms;
      {
        std::lock_guard<std::mutex> l(_eqm);
        if (!_epool.empty()) {
          syms = std::move(_epool.back());
          _epool.pop_back();
        }
      }
      syms.clear();
      fe->push_sync(blk.y.data(), blk.y.size(), syms, blk.y_b.empty() ? nullptr : blk.y_b.data());
      busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
      {
        std::lock_guard<std::mutex> l(_eqm);
        if (syms.empty()) {
          _epool.push_back(std::move(syms));
        } else {
          if (_eq.size() >= kEqQueue) {  // the equalizer is behind: drop the oldest batch, never wait
            _epool.push_back(std::move(_eq.front().syms));
            _eq.pop_front();
            _edropped++;
            _eq.front().gap = true;  // the batch after the drop
          }
          _eq.push_back(EBatch{fe, std::move(syms), false});
        }
      }
      _eqcv.notify_one();
      std::lock_guard<std::mutex> l(_fqm);
      recycle(blk);
    }
    const int64_t t = now_ms();
    if (t - t_pin >= 100) {  // Android resets the affinity as often as every second (vivo X200 Pro): check often
      t_pin = t;
      const int mode = _pin, want = mode > 0 || (mode < 0 && alone) ? fastest : -1;
      if (want != core) {
        core = want;
        if (core < 0) any_core(), KP_LOGI("radio: front end thread not pinned");
        else KP_LOGI("radio: front end thread pinned to cpu%d: %s", core, keep_on_core(core) ? "ok" : "not pinned");
      } else if (keep_on_core(core) && _repins++ == 0) {
        KP_LOGW("radio: front end thread moved off cpu%d by Android: re-pinned (counted in status)", core);
      }
    }
    if (t - t0 >= 1000) {
      std::lock_guard<std::mutex> l(_m);
      if (fe) _vstat = fe->status();
      _fload = busy / ((t - t0) / 1000.0);
      _fcpu = (cpu_prev - cpu_t0) / ((t - t0) / 1000.0);
      cpu_t0 = cpu_prev;
      busy = 0;
      t0 = t;
    }
  }
}

void Radio::equalize_loop() {
  boost_thread("equalizer");
  double busy = 0;
  uint64_t link_packets = 0;  // of the front end whose data link _osd holds
  const void *link_fe = nullptr;
  std::vector<std::vector<hdz::EqIn>> done;  // batches the front end's equalizer side gave back
  int64_t t0 = now_ms();
  double cpu_t0 = thread_cpu_s();
  while (!_stop) {
    EBatch b;
    {
      std::unique_lock<std::mutex> l(_eqm);
      _eqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_eq.empty() || _stop; });
      if (!_eq.empty()) {
        b = std::move(_eq.front());
        _eq.pop_front();
      }
    }
    if (b.fe) {
      const auto ta = std::chrono::steady_clock::now();
      if (b.gap) b.fe->equalize_gap();  // symbols are missing: as an unlock, the frame in progress is dropped and the next start awaited
      done.clear();
      b.fe->equalize(std::move(b.syms), _on_cells, done);  // (it keeps the batch a few rounds: hdz::EqIn)
      if (const hdz::Osd &o = b.fe->osd(); o.packets != link_packets || b.fe.get() != link_fe) {
        std::lock_guard<std::mutex> l(_m);
        if (o.serial != _osd.serial || b.fe.get() != link_fe) _osd_gen++;
        _osd = o, link_packets = o.packets, link_fe = b.fe.get();
      }
      busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
      b.fe.reset();
      std::lock_guard<std::mutex> l(_eqm);
      for (auto &v : done)
        if (_epool.size() < kEqQueue) _epool.push_back(std::move(v));
    }
    const int64_t t = now_ms();
    if (t - t0 >= 1000) {
      std::lock_guard<std::mutex> l(_m);
      const double cpu = thread_cpu_s();
      _eload = busy / ((t - t0) / 1000.0);
      _ecpu = (cpu - cpu_t0) / ((t - t0) / 1000.0);
      cpu_t0 = cpu;
      busy = 0;
      t0 = t;
    }
  }
}

void Radio::on_cells(const uint8_t *cells, size_t n) {
  std::vector<uint8_t> v;
  {
    std::lock_guard<std::mutex> l(_dqm);
    if (!_dpool.empty()) {
      v = std::move(_dpool.back());
      _dpool.pop_back();
    }
  }
  v.assign(cells, cells + n);
  {
    std::lock_guard<std::mutex> l(_dqm);
    if (_dq.size() >= kDecodeQueue) {  // the decoder is behind: drop the oldest frame, never wait
      _dpool.push_back(std::move(_dq.front()));
      _dq.pop_front();
      _ddropped++;
    }
    _dq.push_back(std::move(v));
  }
  _dqcv.notify_one();
}

void Radio::decode_loop() {
  boost_thread("decode");
  std::vector<uint8_t> rgbx(size_t(hdz::W) * hdz::H * 4);
  // Two threads decode each frame: this one and a helper each take the next picture row not yet taken, so the
  // split follows whichever core is faster at the moment and a helper that wakes late costs nothing (whole frames
  // kept one Quest 3S core at 1.65 GHz 82-88 % busy).
  std::mutex hm;
  std::condition_variable hcv;
  const std::vector<uint8_t> *job = nullptr;  // under hm: a frame the helper has not joined yet
  bool helping = false, quit = false;         // under hm
  std::atomic<int> next_row{0};
  const auto rows = [&](const std::vector<uint8_t> &cells) {
    for (int r; (r = next_row.fetch_add(1)) < hdz::ROWS;) hdz::decode_rows(cells.data(), cells.size(), rgbx.data(), r, r + 1);
  };
  std::thread helper([&] {
    boost_thread("decode helper");
    std::unique_lock<std::mutex> l(hm);
    for (;;) {
      hcv.wait(l, [&] { return job || quit; });
      if (!job) return;
      const std::vector<uint8_t> *cells = job;
      job = nullptr, helping = true;
      l.unlock();
      rows(*cells);
      l.lock();
      helping = false;
      hcv.notify_all();
    }
  });
  double busy = 0, cpu_t0 = thread_cpu_s();
  int64_t t0 = now_ms();
  _fps_t0_ms = t0;
  _decoded_at_last = _decoded;
  while (!_stop) {
    std::vector<uint8_t> cells;
    {
      std::unique_lock<std::mutex> l(_dqm);
      _dqcv.wait_for(l, std::chrono::milliseconds(200), [&] { return !_dq.empty() || _stop; });
      if (!_dq.empty()) {
        cells = std::move(_dq.front());
        _dq.pop_front();
      }
    }
    if (!cells.empty()) {
      const auto ta = std::chrono::steady_clock::now();
      next_row = 0;
      {
        std::lock_guard<std::mutex> l(hm);
        job = &cells;
      }
      hcv.notify_all();
      rows(cells);
      {
        std::unique_lock<std::mutex> l(hm);
        job = nullptr;  // if the helper never woke, this thread did every row
        hcv.wait(l, [&] { return !helping; });
      }
      _frames(rgbx.data());
      _decoded++;
      busy += std::chrono::duration<double>(std::chrono::steady_clock::now() - ta).count();
      std::lock_guard<std::mutex> l(_dqm);
      if (_dpool.size() < 2 * kDecodeQueue) _dpool.push_back(std::move(cells));
    }
    const int64_t t = now_ms();
    if (t - t0 >= 1000) {
      const uint64_t d = _decoded;
      std::lock_guard<std::mutex> l(_m);
      _fps = static_cast<float>((d - _decoded_at_last) * 1000.0 / (t - t0));
      _decoded_at_last = d;
      const double cpu = thread_cpu_s();
      _dload = busy / ((t - t0) / 1000.0);
      _dcpu = (cpu - cpu_t0) / ((t - t0) / 1000.0);
      cpu_t0 = cpu;
      busy = 0;
      t0 = t;
    }
  }
  {
    std::lock_guard<std::mutex> l(hm);
    quit = true;
  }
  hcv.notify_all();
  helper.join();
}

// Debug recording: the watched IQ as .cs16 (int16 I, Q = LA value x 16), whole banks. With two antennas B goes to
// PREFIX-b.cs16 as it comes off the adapter (hdz_replay REC.cs16 --b REC-b.cs16 lines it up itself).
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
    if (_two && !(_rec_b = std::fopen((prefix + "-b.cs16").c_str(), "wb"))) {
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
  const size_t ns = std::min<uint64_t>(_iq.size() / 2, _rec_left);
  std::fwrite(_iq.data(), 4, ns, _rec);
  if (_rec_b) std::fwrite(_iq_b.data(), 4, ns, _rec_b);
  _rec_left -= ns;
  _rec_samples += ns;
  if (_rec_left == 0) {
    std::fclose(_rec);
    _rec = nullptr;
    const int ants = _rec_b ? 2 : 1;
    if (_rec_b) std::fclose(_rec_b), _rec_b = nullptr;
    if (FILE *j = std::fopen((_rec_prefix + ".json").c_str(), "w")) {
      std::fprintf(j, "{\"format\":\"cs16\",\"sample_rate\":%.0f,\"centre_hz\":%.0f,\"shift_hz\":%.0f,\"samples\":%llu,"
                   "\"antennas\":%d,\"source\":\"kepyur-hd watch\"}\n", _rec_fs, _rec_centre, _rec_shift,
                   (unsigned long long)_rec_samples, ants);
      std::fclose(j);
    }
    KP_LOGI("record: done, %llu samples -> %s.cs16", (unsigned long long)_rec_samples, _rec_prefix.c_str());
  }
}

void Radio::handle_scan(Bank &b) {
  if (_step >= kRaceband.size()) return;
  const double req = kRaceband[_step].second;
  if (std::fabs(b.centre_hz + b.shift_hz - req) > 1e3 || b.fs != kFs) return;
  if (_settle < 0) {
    _settle = kSettleBanks;
    _cap.clear();
  }
  if (_settle > 0) {
    _settle--;
    _cap_last_seq = b.seq;
    return;
  }
  if (!_cap.empty() && b.seq != _cap_last_seq + 1) _cap.clear();  // a gap: start the capture over
  _cap_last_seq = b.seq;
  _cap_centre = b.centre_hz;
  _cap_shift = b.shift_hz;
  const size_t need = 2 * static_cast<size_t>(kScanCapture * kFs);
  unpack(b.data, _iq);
  _cap.insert(_cap.end(), _iq.begin(), _iq.begin() + std::min(_iq.size(), need - _cap.size()));
  if (_cap.size() >= need) scan_step_done();
}

void Radio::scan_step_done() {
  const auto &ch = kRaceband[_step];
  // start the next retune now; the chip settles while this step is analysed
  _step++;
  if (_step < kRaceband.size()) {
    tune(kRaceband[_step].second);
    _settle = -1;
  }
  hdz::FrontEnd fe(_cap_shift);
  fe.push(_cap.data(), _cap.size() / 2, [](const uint8_t *, size_t) {});
  const hdz::Status st = fe.status();
  KP_LOGI("scan: %s %.0f MHz centre %.1f -> %s evm %.1f dB", ch.first, ch.second / 1e6, _cap_centre / 1e6,
          st.locked ? "HDZERO" : "no lock", st.evm_db);
  if (st.locked) _found.push_back(Channel{ch.first, ch.second, static_cast<float>(st.evm_db), now_ms()});
  _cap.clear();
  if (_step < kRaceband.size()) return;
  std::lock_guard<std::mutex> l(_m);
  const double next = finish_scan(_channels, _found, _resume_hz, now_ms());
  KP_LOGI("scan: done, %zu found now, %zu listed%s", _found.size(), _channels.size(), next > 0 ? ", watching" : "");
  if (next > 0) {
    _watch_hz = next;
    _mode = Mode::Watch;
  } else {
    _mode = Mode::Idle;
  }
  _mode_epoch++;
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

uint32_t Radio::osd(hdz::Osd &out) {
  std::lock_guard<std::mutex> l(_m);
  out = _osd;
  return _osd_gen;
}

std::string Radio::status_json() {
  std::ostringstream o;
  wsdr::RxStatus rs;
  if (_rx) rs = _rx->status();
  const int64_t t = now_ms();
  std::lock_guard<std::mutex> l(_m);
  static const char *modes[] = {"idle", "scan", "watch"};
  o << "{\"open\":" << (_open ? "true" : "false") << ",\"usb3\":" << (_superspeed ? "true" : "false")
    << ",\"chip\":" << jstr(_chip) << ",\"rx_state\":" << jstr(wsdr::rx_state_name(rs.state))
    << ",\"rx_error\":" << jstr(rs.error) << ",\"last_fault\":" << jstr(rs.last_fault)
    << ",\"mode\":\"" << modes[static_cast<int>(_mode)] << "\",\"freq_hz\":" << _req_hz
    << ",\"watch_hz\":" << _watch_hz << ",\"fs\":" << rs.fs << ",\"banks\":" << _banks.load()
    << ",\"dropped\":" << _dropped.load() << ",\"fe_dropped\":" << _fdropped.load() << ",\"eq_dropped\":" << _edropped.load() << ",\"repins\":" << _repins.load()
    << ",\"decode_dropped\":" << _ddropped.load()
    << ",\"restarts\":" << rs.restarts << ",\"reopens\":" << _reopens.load() << ",\"usb_unstable\":" << (_faults.unstable(t) ? "true" : "false")
    << ",\"antennas\":" << _ants.load() << ",\"resample_b\":" << _load_b << ",\"level_a\":" << _level_a << ",\"level_b\":" << _level_b
    << ",\"dsp_load\":" << _load << ",\"fe_load\":" << _fload << ",\"eq_load\":" << _eload << ",\"decode_load\":" << _dload
    << ",\"gain_db\":" << _gain_now << ",\"gain_auto\":" << (_gain_db >= kGainAuto ? "true" : "false")
    << ",\"level\":" << _level_rms;
  if (_mode == Mode::Scan) o << ",\"scan_step\":" << _step << ",\"scan_steps\":" << kRaceband.size();
  o << ",\"video\":{\"locked\":" << (_vstat.locked ? "true" : "false") << ",\"carrier_hz\":" << _vstat.carrier_hz
    << ",\"clock_ppm\":" << _vstat.clock_ppm << ",\"evm_db\":" << _vstat.evm_db << ",\"frames\":" << _vstat.frames
    << ",\"dropped\":" << _vstat.dropped << ",\"fps\":" << _fps << "}";
  std::string fc;  // the flight controller's name as the VTX sends it ("BTFL"; ff ff ff ff without one): bytes off the air
  for (int i = 1; i < 5 && _osd.have_status; i++)
    if (_osd.status[i] > 0x20 && _osd.status[i] < 0x7f) fc += char(_osd.status[i]);
  o << ",\"link\":{\"packets\":" << _osd.packets << ",\"bad\":" << _osd.bad << ",\"fc\":"
    << jstr(fc)
    << ",\"cols\":" << _osd.cols << ",\"rows\":" << _osd.rows << "}";
  o << ",\"channels\":[";
  for (size_t i = 0; i < _channels.size(); i++) {
    const auto &c = _channels[i];
    o << (i ? "," : "") << "{\"name\":" << jstr(c.name) << ",\"mhz\":" << c.hz / 1e6 << ",\"evm\":" << c.evm_db
      << ",\"age_s\":" << (t - c.seen_ms) / 1000 << "}";
  }
  o << "]}";
  return o.str();
}

}  // namespace kp
