#include "blocks.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#include "hdz.h"
#include "frontend.h"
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

// thumb._idct as a sum of basis images: s = sum over zigzag k of coef[k] x B_k, B_k[i][j] = DCT[v][i] DCT[u][j]
// with (v, u) = ZIGZAG[k] and DCT thumb's orthonormal 8-point basis. Blocks carry about 12 (luma) and 5 (chroma)
// nonzero coefficients of 64, so this beats the dense transform.
struct Basis {
  float b[64][64];
  Basis() {
    double d[8][8];
    for (int k = 0; k < 8; k++)
      for (int n = 0; n < 8; n++) d[k][n] = std::sqrt(2.0 / 8) * std::cos(M_PI * (n + 0.5) * k / 8) / (k ? 1 : std::sqrt(2.0));
    for (int k = 0; k < 64; k++)
      for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++) b[k][8 * i + j] = float(d[ZIGZAG[k].v][i] * d[ZIGZAG[k].u][j]);
  }
};

const Basis B;

void idct(const int32_t coef[64], int sent, float scale, float s[8][8]) {  // sent: coefficients a block can carry
  float *o = &s[0][0];
  for (int n = 0; n < 64; n++) o[n] = 0;
  for (int k = 0; k < sent; k++)
    if (coef[k]) {
      const float a = float(coef[k]) * scale, *bk = B.b[k];
      for (int n = 0; n < 64; n++) o[n] += a * bk[n];
    }
}

uint8_t clip(float v) { return uint8_t(std::clamp(v, 0.0f, 255.0f)); }  // then truncated, like astype(uint8)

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

void decode_frame(const uint8_t *cells, size_t n_cells, uint8_t *rgbx, Profile *prof) {
  n_cells = std::min(n_cells, STREAM);
  uint8_t pad[UNIT], luma[2][88], chroma[2][36];
  int32_t coef[64];
  float y[2][8][8], c[2][8][8];
  float Y[8][W], Cb[8][W], Cr[8][W];  // one picture row of 8 lines; the colour at the luma's width (each value twice)
  const auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  for (int r = 0; r < ROWS; r++) {
    const double t0 = prof ? now() : 0;
    for (int u = 0; u < UNITS; u++) {
      const size_t at = (size_t(r) * UNITS + u) * UNIT;
      const uint8_t *unit = cells + at;
      if (at + UNIT > n_cells) {  // the stream ends inside or before this unit
        std::memset(pad, 0, UNIT);
        if (at < n_cells) std::memcpy(pad, cells + at, n_cells - at);
        unit = pad;
      }
      unit_bits(unit, luma, chroma);
      for (int j = 0; j < 2; j++) {
        luma_coefficients(luma[j], coef);
        idct(coef, 32, 128.0f / 24576, y[j]);
        chroma_coefficients(chroma[j], coef);
        idct(coef, 16, 127.0f / 1920, c[j]);
      }
      for (int i = 0; i < 8; i++)
        for (int x = 0; x < 8; x++) {
          Y[i][u * 16 + x] = y[0][i][x], Y[i][u * 16 + 8 + x] = y[1][i][x];
          Cb[i][u * 16 + 2 * x] = Cb[i][u * 16 + 2 * x + 1] = c[0][i][x], Cr[i][u * 16 + 2 * x] = Cr[i][u * 16 + 2 * x + 1] = c[1][i][x];
        }
    }
    const double t1 = prof ? now() : 0;
    for (int i = 0; i < 8; i++) {
      uint8_t *p = rgbx + (size_t(r) * 8 + i) * W * 4;
      for (int x = 0; x < W; x++) {
        const float L = 128 + Y[i][x], cb = Cb[i][x], cr = Cr[i][x];  // three straight arrays: the loop vectorises
        const uint32_t px = uint32_t(clip(L + 1.402f * cr)) | uint32_t(clip(L - 0.344f * cb - 0.714f * cr)) << 8 |
                            uint32_t(clip(L + 1.772f * cb)) << 16 | 0xffu << 24;
        std::memcpy(p + 4 * x, &px, 4);  // R, G, B, 255 in memory order (little-endian)
      }
    }
    if (prof) prof->blocks += t1 - t0, prof->colour += now() - t1;
  }
}

}  // namespace hdz
