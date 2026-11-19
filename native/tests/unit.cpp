// hdz_unit: C++ unit tests, plain asserts; exit code 0 = pass. Built under ASan + UBSan (HDZ_SANITIZE).
#include <cassert>
#include <cstdio>
#include <random>

#include "blocks.h"
#include "hdz.h"
#include "tables.h"

namespace {

// Review Focus 3: any bits, including all ones, parse without reading out of bounds.
void blocks_garbage() {
  std::mt19937 rng(1);
  uint8_t l[88], c[36];
  int32_t out[64];
  for (int n = 0; n < 100000; n++) {
    for (auto &b : l) b = rng() & 1;
    for (auto &b : c) b = rng() & 1;
    hdz::luma_coefficients(l, out);
    hdz::chroma_coefficients(c, out);
  }
  for (auto &b : l) b = 1;
  for (auto &b : c) b = 1;
  hdz::luma_coefficients(l, out);
  assert(out[0] == -63 * hdz::DC_STEP * 8);  // code 63 = (6, 8): brightness 6 ones, negative
  hdz::chroma_coefficients(c, out);
}

}  // namespace

int main() {
  static_assert(hdz::STREAM == 334180);
  assert(hdz::W == 960 && hdz::H == 720 && hdz::ROWS * 8 == hdz::H && hdz::UNITS * 16 == hdz::W);
  blocks_garbage();
  std::puts("unit ok");
  return 0;
}
