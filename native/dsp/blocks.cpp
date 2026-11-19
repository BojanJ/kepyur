#include "blocks.h"

#include <cstring>

#include "tables.h"

namespace hdz {

namespace {

// Stream of n bits; reads past the end are 0 (thumb pads with zeros where it indexes past the end).
struct Bits {
  const uint8_t *b;
  int n;
  int at(int i) const { return i < n ? b[i] : 0; }
  int num(int a, int w) const {  // w bits from a, first bit most significant
    int v = 0;
    for (int i = 0; i < w; i++) v = v << 1 | at(a + i);
    return v;
  }
};

// thumb._groups for one block: cnt sign bits then cnt magnitudes of width v, value sign * magnitude * step,
// a magnitude cut by the end of the stream is 0, the group is skipped if its signs do not fit. Returns the next p.
int group(const Bits &x, int p, int32_t *out, int first, int cnt, int v, int32_t step) {
  if (v == 0) return p;
  if (p + cnt <= x.n)
    for (int k = 0; k < cnt; k++) {
      int a = p + cnt + k * v;
      out[first + k] = a + v <= x.n ? (x.at(p + k) ? -1 : 1) * x.num(a, v) * step : 0;
    }
  return p + cnt + cnt * v;
}

}  // namespace

void unit_bits(const uint8_t *cells, uint8_t luma[2][88], uint8_t chroma[2][36]) {
  for (int j = 0; j < 2; j++)
    for (int c = 0; c < 22; c++) {
      uint8_t v = cells[22 * j + c];
      luma[j][2 * c] = v & 1, luma[j][2 * c + 1] = v >> 1 & 1;
      luma[j][44 + 2 * c] = v >> 2 & 1, luma[j][45 + 2 * c] = v >> 3 & 1;
    }
  for (int h = 0; h < 2; h++)
    for (int c = 0; c < 9; c++) {
      uint8_t v = cells[44 + 9 * h + c];
      chroma[h][2 * c] = v & 1, chroma[h][2 * c + 1] = v >> 1 & 1;
      chroma[h][18 + 2 * c] = v >> 2 & 1, chroma[h][19 + 2 * c] = v >> 3 & 1;
    }
}

void luma_coefficients(const uint8_t bits[88], int32_t out[64]) {
  const Bits x{bits, 88};
  std::memset(out, 0, 64 * sizeof(int32_t));
  const Lw lw = LUMA_TAB[x.num(0, 6)];
  int p = 99;  // thumb: a code not in the table reads nothing
  if (lw.L >= 0) {
    out[0] = (x.at(21) ? -1 : 1) * x.num(25, lw.L) * DC_STEP * 8;
    for (int k = 0; k < 3; k++) out[1 + k] = (x.at(22 + k) ? -1 : 1) * (2 * x.num(25 + lw.L + k * lw.w, lw.w) + 1) * (STEP1 / 2);
    p = 25 + lw.L + 3 * lw.w;
  }
  p = group(x, p, out, 4, 4, x.num(6, 3), STEPS[4]);
  int nxt = 99;
  const Ab ab = CFIELD[x.num(9, 4)];
  if (ab.a >= 0 && p < 88) {
    const int a = ab.a, b = ab.b;
    nxt = p + (a + b ? 4 + 2 * a + 2 * b : 0);
    const int off[4] = {0, a, 2 * a, 2 * a + b}, wd[4] = {a, a, b, b};
    for (int k = 0; a + b && k < 4; k++) {
      int s = p + 4 + off[k];
      out[8 + k] = s + wd[k] <= 88 ? (x.at(p + k) ? -1 : 1) * x.num(s, wd[k]) * STEPS[8] : 0;
    }
  }
  nxt = group(x, nxt, out, 12, 4, x.num(13, 3), STEPS[12]);
  nxt = group(x, nxt, out, 16, 8, x.num(16, 3), STEPS[16]);
  group(x, nxt, out, 24, 8, x.num(19, 2), STEPS[24]);
}

void chroma_coefficients(const uint8_t bits[36], int32_t out[64]) {
  const Bits x{bits, 36};
  std::memset(out, 0, 64 * sizeof(int32_t));
  const int code = x.num(0, 5);
  const Lw lw = LUMA_TAB[code];  // codes 0..31 are all in the table
  int p = 10;                    // code 0 (no colour) has no sign bits
  if (code != 0) {
    out[0] = (x.at(10) ? -1 : 1) * x.num(14, lw.L) * CDC_STEP * 8;
    for (int k = 0; k < 3; k++)
      if (14 + lw.L + (k + 1) * lw.w <= 36)
        out[1 + k] = (x.at(11 + k) ? -1 : 1) * (2 * x.num(14 + lw.L + k * lw.w, lw.w) + 1) * (CSTEP1 / 2);
    p = 14 + lw.L + 3 * lw.w;
  }
  p = group(x, p, out, 4, 4, x.num(5, 3), CSTEP2);
  group(x, p, out, 8, 8, x.num(8, 2), CSTEP2);
}

}  // namespace hdz
