// Mixer and resampler: 40 MS/s int16 I, Q -> 27 MS/s complex with the HDZero carrier at 0 Hz.
#pragma once
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hdz {

class Resampler {
 public:
  // offset_hz: where the carrier sits in the input; the output has it at 0 Hz.
  explicit Resampler(double offset_hz);
  // Shift by -offset_hz, scale by 1 / 32768, resample by 27 / 40. `out` must hold pairs * 27 / 40 + 2 values.
  // State carries across calls: any chunking gives the same output. Returns the number of values written.
  size_t process(const int16_t *iq, size_t pairs, std::complex<float> *out);

  static constexpr int UP = 27, DOWN = 40, TAPS = 48;  // taps per polyphase branch

 private:
  void resync();
  void mix1(const int16_t *iq);
  void mix8(const int16_t *iq);
  static constexpr int BLOCK = 4096;         // inputs mixed at a time; the mixer re-syncs at multiples of it
  std::vector<float> h_;                     // UP x TAPS, branch-major, oldest input first
  std::vector<float> re_, im_;               // mixed input: TAPS - 1 of history, then up to BLOCK new
  int fill_ = TAPS - 1;                      // valid samples in re_ / im_
  int64_t t_ = int64_t(UP) * (TAPS - 1);     // next output: UP x (index of its newest input) + its phase
  float rr_[8], ri_[8], sr_, si_;            // mixer: one rotator per input n mod 8, each stepping 8 samples
  double cycles_per_sample_;
  uint64_t n_ = 0;                           // input samples so far
};

}  // namespace hdz
