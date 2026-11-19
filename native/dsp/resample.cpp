#include "resample.h"

#include <algorithm>
#include <cmath>

namespace hdz {

namespace {

double bessel_i0(double x) {
  double s = 1, t = 1;
  for (int k = 1; k < 40; k++) t *= (x / (2 * k)) * (x / (2 * k)), s += t;
  return s;
}

}  // namespace

// Kaiser-windowed sinc at UP x 40 MS/s: passband to 11.7 MHz (the outermost carrier), cutoff 13.3 MHz, 60 dB
// stopband from about 14.9 MHz, so nothing aliases onto the occupied band (27 - 11.7 = 15.3 MHz).
Resampler::Resampler(double offset_hz)
    : h_(size_t(UP) * TAPS), re_(TAPS - 1 + BLOCK), im_(TAPS - 1 + BLOCK), cycles_per_sample_(-offset_hz / 40e6) {
  const int len = UP * TAPS;
  const double fs = 40e6 * UP, fc = 13.3e6 / fs, beta = 5.65, mid = (len - 1) / 2.0;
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
  const std::complex<double> s8 = std::polar(1.0, 2 * M_PI * std::fmod(8 * cycles_per_sample_, 1.0));
  sr_ = float(s8.real()), si_ = float(s8.imag());
}

void Resampler::resync() {  // exact phases at a multiple of BLOCK: the rotators do not drift
  for (int k = 0; k < 8; k++) {
    const std::complex<double> r = std::polar(1.0, 2 * M_PI * std::fmod(cycles_per_sample_ * double(n_ + k), 1.0));
    rr_[k] = float(r.real()), ri_[k] = float(r.imag());
  }
}

void Resampler::mix1(const int16_t *iq) {
  const int l = int(n_ & 7);
  const float a = iq[0], b = iq[1];
  re_[fill_] = a * rr_[l] - b * ri_[l], im_[fill_] = a * ri_[l] + b * rr_[l];
  const float r = rr_[l] * sr_ - ri_[l] * si_;
  ri_[l] = rr_[l] * si_ + ri_[l] * sr_, rr_[l] = r;
  fill_++;
}

void Resampler::mix8(const int16_t *iq) {
  float *xr = &re_[fill_], *xi = &im_[fill_], a[8], b[8];
  for (int k = 0; k < 8; k++) a[k] = iq[2 * k], b[k] = iq[2 * k + 1];
  for (int k = 0; k < 8; k++) {
    xr[k] = a[k] * rr_[k] - b[k] * ri_[k], xi[k] = a[k] * ri_[k] + b[k] * rr_[k];
    const float r = rr_[k] * sr_ - ri_[k] * si_;
    ri_[k] = rr_[k] * si_ + ri_[k] * sr_, rr_[k] = r;
  }
  fill_ += 8;
}

size_t Resampler::process(const int16_t *iq, size_t pairs, std::complex<float> *out) {
  size_t n_out = 0;
  while (pairs) {
    // mix up to the next multiple of BLOCK (absolute), so any chunking of the input gives the same numbers
    const size_t m = std::min({pairs, size_t(BLOCK - n_ % BLOCK), size_t(TAPS - 1 + BLOCK - fill_)});
    if (n_ % BLOCK == 0) resync();
    size_t i = 0;
    for (; i < m && (n_ & 7); i++, n_++) mix1(iq + 2 * i);
    for (; i + 8 <= m; i += 8, n_ += 8) mix8(iq + 2 * i);  // n_ is a multiple of 8 here
    for (; i < m; i++, n_++) mix1(iq + 2 * i);
    iq += 2 * m, pairs -= m;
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
