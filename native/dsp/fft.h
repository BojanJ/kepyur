#pragma once
#include <complex>

namespace hdz {

// 1024-point forward FFT, in place, X[k] = sum x[n] exp(-2 pi i k n / 1024), natural order in and out.
void fft1024(std::complex<float> *x);

}  // namespace hdz
