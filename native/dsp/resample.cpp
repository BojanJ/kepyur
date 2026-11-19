#include "resample.h"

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
    : h_(size_t(UP) * TAPS), line_(2 * TAPS), cycles_per_sample_(-offset_hz / 40e6) {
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
  step_ = std::polar(1.0, 2 * M_PI * cycles_per_sample_);
  rot_ = 1;
}

size_t Resampler::process(const int16_t *iq, size_t pairs, std::complex<float> *out) {
  size_t n_out = 0;
  for (size_t i = 0; i < pairs; i++, n_++) {
    if ((n_ & 4095) == 0) rot_ = std::polar(1.0, 2 * M_PI * std::fmod(cycles_per_sample_ * double(n_), 1.0));  // no drift
    const std::complex<float> x = std::complex<float>(std::complex<double>(iq[2 * i], iq[2 * i + 1]) * rot_);
    rot_ *= step_;
    line_[pos_] = line_[pos_ + TAPS] = x;
    pos_ = pos_ + 1 == TAPS ? 0 : pos_ + 1;
    // output n sits at input n * DOWN / UP: it is due when its position falls on the newest input
    if (frac_ < UP) {
      const float *h = &h_[size_t(frac_) * TAPS];
      const std::complex<float> *l = &line_[pos_];  // oldest first
      float re = 0, im = 0;
      for (int k = 0; k < TAPS; k++) re += h[k] * l[k].real(), im += h[k] * l[k].imag();
      out[n_out++] = {re, im};
      frac_ += DOWN;
    }
    frac_ -= UP;
  }
  return n_out;
}

}  // namespace hdz
