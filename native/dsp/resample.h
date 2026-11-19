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
  std::vector<float> h_;                     // UP x TAPS, branch-major, each branch newest-input first reversed
  std::vector<std::complex<float>> line_;   // delay line, 2 x TAPS (each sample written twice: contiguous reads)
  int pos_ = 0;                              // next write in line_
  int frac_ = 0;                             // next output's position after the newest input, in 1 / UP input samples
  std::complex<double> rot_, step_;          // mixer
  double cycles_per_sample_;
  uint64_t n_ = 0;                           // input samples so far
};

}  // namespace hdz
