// Front end: 40 MS/s IQ samples -> the picture stream of each video frame. Streaming port of spike/ofdm.py and
// thumb.picture_symbols / stream_bits.
#pragma once
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "resample.h"

namespace hdz {

struct Status {
  bool locked;
  double carrier_hz;  // relative to the tuned centre
  double clock_ppm;   // the VTX's sample clock against ours
  double evm_db;      // constellation error, as ofdm.py prints it
  uint64_t frames, dropped;
};

// Seconds spent per stage (hdz_replay --bench).
struct Profile {
  double resample = 0, sync_fft = 0, equalize = 0, blocks = 0, colour = 0;
};

class FrontEnd {
 public:
  using FrameFn = std::function<void(const uint8_t *cells, size_t n_cells)>;
  // offset_hz: where the carrier sits in the input; avg_cycles: scattered-pilot cycles (4 symbols each) the
  // channel estimate averages, centred on the symbol it equalizes.
  explicit FrontEnd(double offset_hz = -1.98e6, int avg_cycles = 8);
  // on_frame gets one byte per cell (thumb.stream_bits, XOR pattern applied), only for frames whose preamble and
  // whole picture were received while locked.
  void push(const int16_t *iq, size_t pairs, const FrameFn &on_frame);
  // The same after the resampler: 27 MS/s samples with the carrier at 0 Hz, as Resampler::process writes them (so
  // the resampler can run on another thread). A front end fed only this way never uses its own resampler.
  void push_resampled(const std::complex<float> *y, size_t n, const FrameFn &on_frame);
  Status status() const;
  const Profile &profile() const { return prof_; }

 private:
  using cf = std::complex<float>;
  void run(const FrameFn &on_frame);
  bool acquire();
  void track(const FrameFn &on_frame);
  void fft_symbol(double start, cf *z);  // the symbol whose cyclic prefix starts at `start` -> bins in ofdm.K order
  void equalize_out(const FrameFn &on_frame);
  bool equalize_symbol();  // true when it completed a frame
  void unlock();
  cf at(uint64_t a) const { return ring_[a & (RING - 1)]; }

  static constexpr uint64_t RING = 1 << 19;  // 27 MS/s samples kept: 19 ms, more than the 200 symbols acquire reads
  static constexpr int BACK = 8;             // the FFT window starts this many samples inside the prefix
  static constexpr uint64_t NO_FRAME = 12800;  // symbols (0.5 s, 30 frames) locked without a picture: unlock

  const double offset_hz_;
  const int avg_;                // symbols in the channel window (4 x avg_cycles)
  Resampler rs_;
  std::vector<cf> rs_out_, ring_;
  uint64_t ny_ = 0;              // 27 MS/s samples received
  uint64_t acq_from_ = 0;        // where the next acquisition attempt reads from

  // tracking
  bool locked_ = false;
  double sym_t_ = 0;             // cyclic-prefix start of the next symbol, in samples
  double drift_ = 0;             // symbol period - T, samples per symbol
  double cfo_ = 0;               // Hz, removed after the resampler
  double nco_phase_ = 0;         // radians at sample nco_at_
  double nco_at_ = 0;
  double last_c_ = 0, last_w_ = 0;
  bool have_ref_ = false;
  std::vector<cf> pref_;         // continual pilots' reference (24)
  int bad_ = 0;                  // symbols in a row with incoherent pilots
  uint64_t sym_in_ = 0;          // symbols taken in since lock

  // channel window: E of the last avg_ symbols after phase and slope correction, and the sums of E^2 over the
  // scattered pilots in it
  std::vector<cf> win_;          // avg_ x N
  std::vector<uint8_t> win_ph_;  // pilot phase per symbol
  float ph_votes_[4] = {};       // votes for the pilot cycle's offset
  std::vector<std::complex<double>> h2_sum_;
  std::vector<int> h2_cnt_;
  std::vector<cf> fft_buf_, eq_;
  std::vector<double> pow_bins_;
  std::vector<float> amp_;
  std::vector<float> g_re_, g_im_;  // per carrier: what equalizing multiplies it by
  std::vector<std::complex<float>> rot_;  // per comb carrier: exp(i a / 2), a the unwrapped angle of the channel squared
  double pow_avg_ = 0;           // mean data power after the channel, running

  // frames
  int special_run_ = 0;
  uint64_t sym_out_ = 0;         // index of the next symbol equalize_out handles
  uint64_t last_frame_sym_ = 0;  // symbol that completed the last frame (or 0 at lock)
  bool in_frame_ = false;
  uint64_t frame_start_ = 0;
  uint64_t last_start_ = 0;
  bool seen_start_ = false;
  std::vector<uint8_t> cells_;
  size_t n_cells_ = 0;

  // status
  Profile prof_;
  uint64_t frames_ = 0, dropped_ = 0;
  double evm_acc_ = 0;
  bool have_evm_ = false;
};

}  // namespace hdz
