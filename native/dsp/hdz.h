// kepyur-hd native decoder: 40 MS/s IQ of an HDZero VTX -> 960 x 720 frames.
#pragma once
#include <cstddef>

namespace hdz {

constexpr int W = 960, H = 720;
constexpr int ROWS = 90, UNITS = 60, UNIT = 62;              // picture rows of 8 lines, units per row, cells per unit
constexpr size_t STREAM = size_t(89 * UNITS + 50) * UNIT;    // cells of picture in a 426-symbol frame

}  // namespace hdz
