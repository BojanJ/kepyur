#include "fft.h"

#include <cmath>

namespace hdz {

namespace {

using cf = std::complex<float>;
constexpr int N = 1024;

// Twiddles of every radix-4 pass: pass with length n (1024, 256, 64, 16, 4) needs w^p, w^2p, w^3p for
// p < n / 4, w = exp(-2 pi i / n); stored one after the other.
struct Twiddles {
  cf w[3 * (256 + 64 + 16 + 4 + 1)];
  Twiddles() {
    int at = 0;
    for (int n = N; n >= 4; n /= 4)
      for (int p = 0; p < n / 4; p++, at += 3)
        for (int k = 1; k <= 3; k++) w[at + k - 1] = std::polar(1.0, -2 * M_PI * k * p / n);
  }
};
const Twiddles TW;

// One radix-4 Stockham pass (decimation in frequency, self-sorting): n points at stride s, x -> y.
inline void pass(int n, int s, const cf *x, cf *y, const cf *w) {
  const int m = n / 4;
  for (int p = 0; p < m; p++) {
    const cf w1 = w[3 * p], w2 = w[3 * p + 1], w3 = w[3 * p + 2];
    for (int q = 0; q < s; q++) {
      const cf a = x[q + s * p], b = x[q + s * (p + m)], c = x[q + s * (p + 2 * m)], d = x[q + s * (p + 3 * m)];
      const cf apc = a + c, amc = a - c, bpd = b + d, bmd = b - d, jbmd(-bmd.imag(), bmd.real());
      y[q + s * (4 * p)] = apc + bpd;
      y[q + s * (4 * p + 1)] = w1 * (amc - jbmd);
      y[q + s * (4 * p + 2)] = w2 * (apc - bpd);
      y[q + s * (4 * p + 3)] = w3 * (amc + jbmd);
    }
  }
}

}  // namespace

// 1024 = 4^5: five radix-4 passes, alternating between x and a scratch buffer; the last lands in the scratch.
void fft1024(std::complex<float> *x) {
  alignas(16) cf tmp[N];
  const cf *w = TW.w;
  pass(1024, 1, x, tmp, w), w += 3 * 256;
  pass(256, 4, tmp, x, w), w += 3 * 64;
  pass(64, 16, x, tmp, w), w += 3 * 16;
  pass(16, 64, tmp, x, w), w += 3 * 4;
  pass(4, 256, x, tmp, w);
  for (int i = 0; i < N; i++) x[i] = tmp[i];
}

}  // namespace hdz
