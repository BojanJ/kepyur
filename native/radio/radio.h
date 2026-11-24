// kepyur-hd radio: one RTL8812BU (wifi-sdr Receiver) + a DSP thread + decode threads. Copied from kepyur's radio,
// trimmed to HDZero. Modes:
//   scan   - tune R1..R8 in turn, keep the channels where the decoder locks (rules.h: list and next watch)
//   watch  - decode one channel on five threads (six with two antennas: the second antenna's resampler is a
//            stage of its own after the DSP thread): the DSP thread resamples (40 -> 27 MS/s), the front-end thread
//            (pinned to the fastest core) finds and corrects each symbol, the equalizer thread turns the symbols
//            into each frame's picture stream, the decode thread and its helper share the rows of the block
//            decoder (picture stream -> RGBX frame, to the FrameSink). No single core keeps up with the whole
//            decoder, and a Quest 3S core held at 1.65 GHz not with the front end and equalizer together
//            (native/README.md).
// The Receiver's sink only copies banks into a queue (wifi-sdr rule); everything else runs on the DSP thread.
// Always 40 MS/s. The gain follows the signal level during a watch (rules.h GainControl) unless set_gain fixes it.
#pragma once
#include <atomic>
#include <complex>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "hdz.h"
#include "resample.h"
#include "rules.h"

namespace wsdr {
class Receiver;
}

namespace kp {

using FrameSink = std::function<void(const uint8_t *rgbx)>;  // hdz::W x hdz::H x 4, valid during the call

class Radio {
public:
  explicit Radio(FrameSink frames);
  ~Radio();
  Radio(const Radio &) = delete;
  Radio &operator=(const Radio &) = delete;

  // fd >= 0: the adapter behind this usbfs fd (Android); fd < 0: the first 8812BU on the bus (desktop).
  // Blocking (~5 s chip bring-up). Throws std::exception with a user-presentable message.
  void open(int fd);
  void close();
  bool is_open() const;
  bool superspeed() const;

  // Scan R1..R8, then watch: the channel watched before (or prefer_hz) if listed, else the best seen now; a scan
  // that finds nothing goes back to the channel being watched, or idles if there was none.
  void scan(double prefer_hz = 0);
  void watch(double hz);  // a carrier, e.g. 5658e6
  void idle();
  // Gain from the next tune on: >= kGainAuto (the default) follows the signal level during a watch, starting
  // from kGainStart; 0 .. 49 = fixed, dB; < 0 = the chip's AGC (debug only: its steps upset the equaliser).
  static constexpr double kGainAuto = 999, kGainStart = 12;
  void set_gain(double db);
  // 1 (the default): antenna A. 2: both of the adapter's antennas, combined carrier by carrier (an adapter with
  // one path runs 1 and says so in the log). From the next watch on.
  void set_antennas(int n);
  // Debug: the front-end thread on the fastest core: 1 always, 0 never, -1 (the default) when one core is faster
  // than all the others. Takes effect within 0.1 s.
  void set_pin(int mode) { _pin = mode; }
  // Debug: save the next `seconds` of watched IQ as PREFIX.cs16 + PREFIX.json (hdz_replay reads them).
  void record(double seconds, const std::string &prefix);

  std::string status_json();  // for the UI (polled)
  // The watched VTX's data link (its status, the OSD screen). Returns a number that changes whenever the screen does
  // (also when the watch changes: the screen is then empty).
  uint32_t osd(hdz::Osd &out);
  std::vector<Channel> channels();

private:
  enum class Mode { Idle, Scan, Watch };
  struct Bank {
    std::vector<uint8_t> data;
    uint64_t seq;
    uint32_t gen;
    double fs, centre_hz, shift_hz;
  };
  void dsp_loop();
  void decode_loop();
  void on_bank(const uint8_t *b, size_t n, uint64_t seq, uint32_t gen, double fs, double centre, double shift);
  void tune(double hz);
  void handle_watch(Bank &b);
  void record_bank(const Bank &b);
  void resample_b_loop();
  void gain_bank();  // DSP thread: the level of the bank in _iq, and the gain that follows it
  void handle_scan(Bank &b);
  void scan_step_done();
  void frontend_loop();
  void equalize_loop();
  void start_stream();
  bool reopen();  // DSP thread: a fresh bring-up of the adapter, same settings. False if it could not.
  void on_cells(const uint8_t *cells, size_t n);  // equalizer thread: one frame's picture stream -> decode queue

  FrameSink _frames;
  std::unique_ptr<wsdr::Receiver> _rx;
  int _fd = -1;                        // what open() was given, for reopen()
  std::mutex _rxm;                     // reopen() against close(): the receiver is not theirs at once
  std::atomic<uint64_t> _reopens{0};
  mutable std::mutex _m;  // mode, channels, status fields below
  Mode _mode = Mode::Idle;
  uint64_t _mode_epoch = 0;  // bumped on every mode change; the DSP thread restarts its state
  double _watch_hz = 0, _req_hz = 0;
  double _gain_db = kGainAuto;
  double _gain_now = kGainStart, _level_rms = 0;  // status: the gain in use, the level of the last stretch
  double _level_a = 0, _level_b = 0;              // each antenna's (two antennas; _level_rms is the larger)
  int _ants_req = 1, _paths = 1;                  // set_antennas; what the adapter has
  std::atomic<int> _ants{1};                      // what the watch runs (DSP thread writes)
  // recording (DSP thread writes; the request is under _m)
  double _rec_req_s = 0;
  std::string _rec_req_prefix;
  FILE *_rec = nullptr, *_rec_b = nullptr;  // _rec_b: antenna B, beside it as PREFIX-b.cs16
  std::string _rec_prefix;
  uint64_t _rec_left = 0, _rec_samples = 0;
  double _rec_fs = 0, _rec_centre = 0, _rec_shift = 0;
  std::vector<Channel> _channels;
  bool _superspeed = false, _open = false;
  std::string _chip;
  FaultWindow _faults;  // stream restarts in this watch (under _m)

  // bank queue
  std::mutex _qm;
  std::condition_variable _qcv;
  std::deque<Bank> _q;
  std::vector<std::vector<uint8_t>> _pool;
  size_t _qcap = 512;  // 100 ms at 40 MS/s
  std::atomic<uint64_t> _banks{0}, _dropped{0};
  std::atomic<uint64_t> _usb_gaps[3] = {};  // times the USB thread went 2-5, 5-8, over 8 ms without a bank

  std::thread _dsp;
  std::atomic<bool> _stop{false};

  // front-end thread: 27 MS/s blocks from the DSP thread's resampler, one per bank
  struct FBlock {
    std::vector<std::complex<float>> y, y_b;  // y_b: antenna B, the same length (empty with one antenna)
    std::vector<int16_t> iq_b;                // antenna B's bank, on its way to its resampler (_bq only)
    uint64_t watch;  // which watch it belongs to (a new one builds a new front end)
    double shift;    // where the carrier was before the resampler moved it to 0 Hz (the front end's offset)
  };
  static constexpr size_t kFrontEndQueue = 256;  // ~50 ms
  std::thread _frontend;
  std::mutex _fqm;
  std::condition_variable _fqcv;
  std::deque<FBlock> _fq;
  std::vector<std::vector<std::complex<float>>> _fpool;
  void recycle(FBlock &f);  // its buffers back to _fpool (under _fqm)
  void queue_block(FBlock &blk);  // to the front end (drops the oldest when its queue is full)
  std::atomic<int> _pin{-1};  // set_pin
  std::atomic<uint64_t> _fdropped{0}, _repins{0};  // _repins: times Android moved the front end off its core
  double _fload = 0;  // under _m

  // equalizer thread: the front end's symbols, one batch per block, with the front end that made them
  struct EBatch {
    std::shared_ptr<hdz::FrontEnd> fe;
    std::vector<hdz::EqIn> syms;
    bool gap;  // batches before this one were dropped: the frame in progress is lost
  };
  static constexpr size_t kEqQueue = 256;  // ~50 ms, about 5 symbols (43 kB) each
  std::thread _equalizer;
  std::mutex _eqm;
  std::condition_variable _eqcv;
  std::deque<EBatch> _eq;
  std::vector<std::vector<hdz::EqIn>> _epool;
  std::atomic<uint64_t> _edropped{0};
  double _eload = 0;  // under _m

  // decode thread (and the helper it starts): picture streams from the front end, one per frame
  static constexpr size_t kDecodeQueue = 4;
  std::thread _decoder;
  std::mutex _dqm;
  std::condition_variable _dqcv;
  std::deque<std::vector<uint8_t>> _dq;
  std::vector<std::vector<uint8_t>> _dpool;
  std::atomic<uint64_t> _ddropped{0}, _decoded{0};
  double _dload = 0;  // under _m: the decode thread's share of time on frames (the helper is busy about as long)

  // DSP-thread state
  uint64_t _epoch_seen = ~0ull;
  std::unique_ptr<hdz::Resampler> _rs;
  bool _two = false;  // this watch runs both antennas
  hdz::FrontEnd::FrameFn _on_cells;  // used by the equalizer thread
  uint64_t _watch_id = 0;
  uint32_t _rs_gen = ~0u;
  double _rs_shift = 0;
  std::vector<int16_t> _iq;  // the bank as int16 I, Q (LA value x 16, as .cs16 recordings)
  std::vector<int16_t> _iq_b;  // antenna B's
  // antenna B's resampler: a thread between the DSP thread and the front end's queue. Blocks come with antenna A
  // done and B's bank beside it. The DSP thread waits when this queue is full, it never drops: the two resamplers
  // must see the same banks to stay in step (what is lost then is lost before both, in the bank queue).
  static constexpr size_t kBQueue = 16;  // ~3 ms
  std::thread _dsp_b;
  std::mutex _bm;
  std::condition_variable _bcv;
  std::deque<FBlock> _bq;
  std::vector<std::vector<int16_t>> _bpool;
  bool _b_quit = false;                // under _bm
  double _b_busy_s = 0, _load_b = 0;   // under _bm; under _m
  double _b_cpu_s = 0;                 // under _bm: the cpu time that thread has had
  GainControl _agc;
  double _gain_max = 0;      // the receiver's range (0: none, the gain stays where it is)
  double _lv_power = 0, _lv_power_b = 0;  // sum of I^2 + Q^2 over the stretch so far, each antenna
  int _lv_banks = 0;
  // scan
  size_t _step = 0;
  int _settle = 0;
  uint64_t _cap_last_seq = 0;
  std::vector<int16_t> _cap;
  double _cap_centre = 0, _cap_shift = 0;
  std::vector<Channel> _found;  // this scan's sightings
  double _resume_hz = 0;        // under _m
  // load and status
  double _busy_s = 0, _load = 0;
  // under _m: each thread's cpu time over the wall clock, beside its load (busy by the wall clock). Load well over
  // this: the thread waited for a core while it had work.
  double _cpu = 0, _cpu_b = 0, _fcpu = 0, _ecpu = 0, _dcpu = 0;
  int64_t _load_t0_ms = 0;
  uint64_t _status_ticks = 0;
  hdz::Status _vstat{};  // under _m
  hdz::Osd _osd{};       // under _m: the watched front end's, copied by the equalizer thread
  uint32_t _osd_gen = 0; // under _m
  float _fps = 0;        // under _m
  uint64_t _decoded_at_last = 0;
  int64_t _fps_t0_ms = 0;
};

int64_t now_ms();

}  // namespace kp
