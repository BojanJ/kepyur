// hdz_unit: C++ unit tests, plain asserts; exit code 0 = pass. Built under ASan + UBSan (HDZ_SANITIZE).
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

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

// Review Focus 3: a random stream, an empty one and a short one decode without reading out of bounds.
void decode_garbage() {
  std::mt19937 rng(2);
  std::vector<uint8_t> cells(hdz::STREAM), rgbx(size_t(hdz::W) * hdz::H * 4);
  for (auto &c : cells) c = rng() & 15;
  hdz::decode_frame(cells.data(), cells.size(), rgbx.data());
  std::vector<uint8_t> few(cells.begin(), cells.begin() + 1000);  // exactly 1000 bytes: ASan sees a read past it
  hdz::decode_frame(few.data(), few.size(), rgbx.data());
  hdz::decode_frame(nullptr, 0, rgbx.data());
  // zero bits = luma code 0, whose three level-1 values are +512 (thumb gives grey 127..129, not flat 128)
  size_t grey = 0;
  for (size_t i = 0; i < rgbx.size(); i += 4)
    grey += rgbx[i] == rgbx[i + 1] && rgbx[i] == rgbx[i + 2] && rgbx[i] >= 127 && rgbx[i] <= 129 && rgbx[i + 3] == 255;
  assert(grey == size_t(hdz::W) * hdz::H);
}

}  // namespace

int main() {
  static_assert(hdz::STREAM == 334180);
  assert(hdz::W == 960 && hdz::H == 720 && hdz::ROWS * 8 == hdz::H && hdz::UNITS * 16 == hdz::W);
  blocks_garbage();
  decode_garbage();
  std::puts("unit ok");
  return 0;
}
