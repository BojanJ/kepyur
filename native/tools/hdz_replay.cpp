// hdz_replay: run the native HDZero decoder over files on a PC.
//
//   hdz_replay --coef-from-bits CELLS_FILE FRAME OUT_PREFIX   coefficients of one frame of a picture-stream dump
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "blocks.h"
#include "hdz.h"

namespace {

[[noreturn]] void die(const char *msg, const char *arg = "") {
  std::fprintf(stderr, "hdz_replay: %s%s\n", msg, arg);
  std::exit(2);
}

// Frame `frame` of a picture-stream dump (STREAM bytes per frame), padded with 0 to the whole grid.
std::vector<uint8_t> read_cells(const char *path, long frame) {
  FILE *f = std::fopen(path, "rb");
  if (!f) die("cannot open ", path);
  std::vector<uint8_t> cells(size_t(hdz::ROWS) * hdz::UNITS * hdz::UNIT, 0);
  if (std::fseek(f, long(frame * hdz::STREAM), SEEK_SET) != 0 || std::fread(cells.data(), 1, hdz::STREAM, f) != hdz::STREAM)
    die("no such frame in ", path);
  std::fclose(f);
  return cells;
}

void write(const std::string &path, const std::vector<int32_t> &v) {
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f || std::fwrite(v.data(), sizeof(int32_t), v.size(), f) != v.size() || std::fclose(f) != 0) die("cannot write ", path.c_str());
}

int coef_from_bits(const char *cells_file, long frame, const std::string &prefix) {
  const auto cells = read_cells(cells_file, frame);
  std::vector<int32_t> lcoef(size_t(hdz::ROWS) * 2 * hdz::UNITS * 64), ccoef(lcoef.size());
  uint8_t luma[2][88], chroma[2][36];
  for (size_t u = 0; u < size_t(hdz::ROWS) * hdz::UNITS; u++) {  // units row by row; 2 luma blocks, Cb, Cr each
    hdz::unit_bits(&cells[u * hdz::UNIT], luma, chroma);
    for (int j = 0; j < 2; j++) {
      hdz::luma_coefficients(luma[j], &lcoef[(2 * u + j) * 64]);
      hdz::chroma_coefficients(chroma[j], &ccoef[(2 * u + j) * 64]);
    }
  }
  write(prefix + ".lcoef", lcoef);
  write(prefix + ".ccoef", ccoef);
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc == 5 && !std::strcmp(argv[1], "--coef-from-bits")) return coef_from_bits(argv[2], std::atol(argv[3]), argv[4]);
  die("usage: hdz_replay --coef-from-bits CELLS_FILE FRAME OUT_PREFIX");
}
