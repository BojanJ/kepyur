// Constants of the HDZero picture format, generated from spike/thumb.py and spike/ofdm.py (spike/gen_tables.py).
#pragma once
#include <array>
#include <cstdint>

namespace hdz {

struct Lw { int8_t L, w; };  // bits of the brightness / mean number and of each level-1 value; {-1, -1} = not in the table
struct Ab { int8_t a, b; };  // field C: widths of group C's first two and last two magnitudes; {-1, -1} = unread
struct VU { uint8_t v, u; }; // zigzag index -> (row, column) frequency

extern const std::array<Lw, 64> LUMA_TAB;
extern const std::array<Ab, 16> CFIELD;
extern const std::array<int32_t, 32> STEPS;
extern const std::array<VU, 64> ZIGZAG;

constexpr int32_t DC_STEP = 128, STEP1 = 1024, CDC_STEP = 32, CSTEP1 = 160, CSTEP2 = 320;

}  // namespace hdz
