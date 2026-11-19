// hdz_unit: C++ unit tests, plain asserts; exit code 0 = pass.
#include <cassert>
#include <cstdio>

#include "hdz.h"

int main() {
  static_assert(hdz::STREAM == 334180);
  assert(hdz::W == 960 && hdz::H == 720 && hdz::ROWS * 8 == hdz::H && hdz::UNITS * 16 == hdz::W);
  std::puts("unit ok");
  return 0;
}
