#include "fft.h"

#include <cmath>
#include <utility>

namespace hdz {

namespace {

constexpr int N = 1024;

struct Twiddles {
  std::complex<float> w[N / 2];
  short rev[N];
  Twiddles() {
    for (int k = 0; k < N / 2; k++) w[k] = std::polar(1.0, -2 * M_PI * k / N);
    for (int i = 0; i < N; i++) {
      int r = 0;
      for (int b = 0; b < 10; b++) r |= (i >> b & 1) << (9 - b);
      rev[i] = short(r);
    }
  }
};
const Twiddles TW;

}  // namespace

// Radix-2, decimation in time, as kepyur's fft_inplace but with exact twiddles from a table.
void fft1024(std::complex<float> *x) {
  for (int i = 0; i < N; i++)
    if (i < TW.rev[i]) std::swap(x[i], x[TW.rev[i]]);
  for (int len = 2, stride = N / 2; len <= N; len <<= 1, stride >>= 1)
    for (int i = 0; i < N; i += len)
      for (int k = 0; k < len / 2; k++) {
        const std::complex<float> u = x[i + k], v = x[i + k + len / 2] * TW.w[k * stride];
        x[i + k] = u + v;
        x[i + k + len / 2] = u - v;
      }
}

}  // namespace hdz
