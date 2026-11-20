#include "fft.h"

#include <cmath>

namespace hdz {

namespace {

constexpr int N = 1024;

// Twiddles of the radix-4 passes of length n = 1024, 256, 64, 16 (the last, n = 4, has none): w^p, w^2p, w^3p for
// p < n / 4, w = exp(-2 pi i / n), one pass after the other; real and imaginary parts apart, as the data.
struct Twiddles {
  float r[3][256 + 64 + 16 + 4], i[3][256 + 64 + 16 + 4];
  Twiddles() {
    int at = 0;
    for (int n = N; n >= 16; n /= 4)
      for (int p = 0; p < n / 4; p++, at++)
        for (int k = 0; k < 3; k++) r[k][at] = float(std::cos(-2 * M_PI * (k + 1) * p / n)), i[k][at] = float(std::sin(-2 * M_PI * (k + 1) * p / n));
  }
};
const Twiddles TW;

// One radix-4 Stockham pass (decimation in frequency, self-sorting): n points at stride s, x -> y; tw: where the
// pass's twiddles start. Plain float loops on split arrays: with s = 1 the loop over p vectorises (its four
// outputs interleave), otherwise the loop over q.
template <int n, int s>
inline void pass(const float *__restrict xr, const float *__restrict xi, float *__restrict yr, float *__restrict yi, int tw) {
  constexpr int m = n / 4;
  for (int p = 0; p < m; p++) {
    const float w1r = TW.r[0][tw + p], w1i = TW.i[0][tw + p], w2r = TW.r[1][tw + p], w2i = TW.i[1][tw + p];
    const float w3r = TW.r[2][tw + p], w3i = TW.i[2][tw + p];
    for (int q = 0; q < s; q++) {
      const int i = q + s * p, o = q + 4 * s * p;
      const float ar = xr[i], ai = xi[i], br = xr[i + s * m], bi = xi[i + s * m];
      const float cr = xr[i + 2 * s * m], ci = xi[i + 2 * s * m], dr = xr[i + 3 * s * m], di = xi[i + 3 * s * m];
      const float apcr = ar + cr, apci = ai + ci, amcr = ar - cr, amci = ai - ci;
      const float bpdr = br + dr, bpdi = bi + di, bmdr = br - dr, bmdi = bi - di;
      // a + c + b + d;  w1 (a - c - i (b - d));  w2 (a + c - b - d);  w3 (a - c + i (b - d))
      const float t1r = amcr + bmdi, t1i = amci - bmdr, t2r = apcr - bpdr, t2i = apci - bpdi, t3r = amcr - bmdi, t3i = amci + bmdr;
      yr[o] = apcr + bpdr, yi[o] = apci + bpdi;
      if (n == 4) {  // the last pass: every twiddle is 1
        yr[o + s] = t1r, yi[o + s] = t1i, yr[o + 2 * s] = t2r, yi[o + 2 * s] = t2i, yr[o + 3 * s] = t3r, yi[o + 3 * s] = t3i;
      } else {
        yr[o + s] = w1r * t1r - w1i * t1i, yi[o + s] = w1r * t1i + w1i * t1r;
        yr[o + 2 * s] = w2r * t2r - w2i * t2i, yi[o + 2 * s] = w2r * t2i + w2i * t2r;
        yr[o + 3 * s] = w3r * t3r - w3i * t3i, yi[o + 3 * s] = w3r * t3i + w3i * t3r;
      }
    }
  }
}

}  // namespace

// 1024 = 4^5: five radix-4 passes, alternating between the two pairs of arrays; the fifth lands in (tr, ti).
void fft1024(float *re, float *im, float *tr, float *ti) {
  pass<1024, 1>(re, im, tr, ti, 0);
  pass<256, 4>(tr, ti, re, im, 256);
  pass<64, 16>(re, im, tr, ti, 256 + 64);
  pass<16, 64>(tr, ti, re, im, 256 + 64 + 16);
  pass<4, 256>(re, im, tr, ti, 0);
}

void fft1024(std::complex<float> *x) {
  float re[N], im[N], tr[N], ti[N];
  for (int i = 0; i < N; i++) re[i] = x[i].real(), im[i] = x[i].imag();
  fft1024(re, im, tr, ti);
  for (int i = 0; i < N; i++) x[i] = {tr[i], ti[i]};
}

}  // namespace hdz
