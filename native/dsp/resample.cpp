#include "resample.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace hdz {

namespace {

double bessel_i0(double x) {
  double s = 1, t = 1;
  for (int k = 1; k < 40; k++) t *= (x / (2 * k)) * (x / (2 * k)), s += t;
  return s;
}

// (xr, xi)[i] = iq[i] (I, Q pairs) * (cr, ci)[i]: a plain loop, it vectorises
void mix(const int16_t *__restrict iq, const float *__restrict cr, const float *__restrict ci, float *__restrict xr, float *__restrict xi, int n) {
  for (int i = 0; i < n; i++) {
    const float a = iq[2 * i], b = iq[2 * i + 1];
    xr[i] = a * cr[i] - b * ci[i], xi[i] = a * ci[i] + b * cr[i];
  }
}

}  // namespace

void ramp(float *__restrict cr, float *__restrict ci, int n, double a, double b) {
  const std::complex<double> w = std::polar(1.0, b), w2 = w * w, w4 = w2 * w2, w8 = w4 * w4, w16 = w8 * w8;
  std::complex<double> r = std::polar(1.0, a);
  for (int l = 0; l < 8; l++, r *= w) cr[l] = float(r.real()), ci[l] = float(r.imag());
  const auto extend = [&](int from, int to, int d, std::complex<double> s) {  // each value: the one d before, times s
    const float sr = float(s.real()), si = float(s.imag());
    for (int i = from; i < to; i++) cr[i] = cr[i - d] * sr - ci[i - d] * si, ci[i] = cr[i - d] * si + ci[i - d] * sr;
  };
  extend(8, 16, 8, w8), extend(16, 32, 16, w16), extend(32, n, 32, w16 * w16);
}

// Kaiser-windowed sinc at UP x 40 MS/s: passband to 11.7 MHz (the outermost carrier), cutoff 13.3 MHz, 55 dB
// stopband from about 15 MHz, so nothing aliases onto the occupied band (27 - 11.7 = 15.3 MHz).
Resampler::Resampler(double offset_hz)
    : h_(size_t(UP) * TAPS), re_(TAPS - 1 + BLOCK), im_(TAPS - 1 + BLOCK), osc_r_(BLOCK), osc_i_(BLOCK), cycles_per_sample_(-offset_hz / 40e6) {
  const int len = UP * TAPS;
  const double fs = 40e6 * UP, fc = 13.3e6 / fs, beta = 5.1, mid = (len - 1) / 2.0;
  std::vector<double> p(len);
  double sum = 0;
  for (int j = 0; j < len; j++) {
    const double t = j - mid, r = t / mid;
    p[j] = (t == 0 ? 2 * fc : std::sin(2 * M_PI * fc * t) / (M_PI * t)) * bessel_i0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / bessel_i0(beta);
    sum += p[j];
  }
  // branch ph, tap k = prototype[ph + UP * k]; stored so tap k multiplies the input k samples before the newest,
  // reversed to line up with the delay line's oldest-first order; gain UP / 32768 (zero stuffing, int16 scale)
  for (int ph = 0; ph < UP; ph++)
    for (int k = 0; k < TAPS; k++) h_[size_t(ph) * TAPS + (TAPS - 1 - k)] = float(p[ph + UP * k] * UP / sum / 32768);
}

size_t Resampler::process(const int16_t *iq, size_t pairs, std::complex<float> *out) {
  size_t n_out = 0;
  while (pairs) {
    // mix up to the next multiple of BLOCK (absolute), so any chunking of the input gives the same numbers
    const size_t at = n_ % BLOCK, m = std::min({pairs, size_t(BLOCK - at), size_t(TAPS - 1 + BLOCK - fill_)});
    if (at == 0)  // the oscillator for the next BLOCK inputs, from the exact phase: it does not drift
      ramp(osc_r_.data(), osc_i_.data(), BLOCK, 2 * M_PI * std::fmod(cycles_per_sample_ * double(n_), 1.0), 2 * M_PI * cycles_per_sample_);
    mix(iq, &osc_r_[at], &osc_i_[at], &re_[fill_], &im_[fill_], int(m));
    fill_ += int(m), n_ += m, iq += 2 * m, pairs -= m;
    // every output whose newest input has arrived: TAPS inputs ending there, through its polyphase branch
    for (; t_ / UP < fill_; t_ += DOWN) {
      const int b = int(t_ / UP), ph = int(t_ % UP);
      const float *h = &h_[size_t(ph) * TAPS], *xr = &re_[b - (TAPS - 1)], *xi = &im_[b - (TAPS - 1)];
      float re = 0, im = 0;
      for (int k = 0; k < TAPS; k++) re += h[k] * xr[k], im += h[k] * xi[k];
      out[n_out++] = {re, im};
    }
    if (fill_ == TAPS - 1 + BLOCK) {  // keep the last TAPS - 1 as history
      std::copy(re_.end() - (TAPS - 1), re_.end(), re_.begin());
      std::copy(im_.end() - (TAPS - 1), im_.end(), im_.begin());
      t_ -= int64_t(UP) * (fill_ - (TAPS - 1));
      fill_ = TAPS - 1;
    }
  }
  return n_out;
}

}  // namespace hdz
