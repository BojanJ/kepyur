// hdz_replay: run the native HDZero decoder over files on a PC.
//
//   hdz_replay --coef-from-bits CELLS_FILE FRAME OUT_PREFIX   coefficients of one frame of a picture-stream dump
//   hdz_replay --from-bits CELLS_FILE [--frame N]             RGBX frames (960 x 720 x 4) of a dump to stdout
//   hdz_replay REC.cs16 [--offset HZ] [--start S] [--seconds S] [--avg N] --bits OUT
//       run the front end over a 40 MS/s recording; every frame's picture stream (STREAM bytes) to OUT
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

#include "blocks.h"
#include "frontend.h"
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

int from_bits(const char *cells_file, long only) {
  FILE *f = std::fopen(cells_file, "rb");
  if (!f) die("cannot open ", cells_file);
  std::vector<uint8_t> cells(hdz::STREAM), rgbx(size_t(hdz::W) * hdz::H * 4);
  if (only >= 0 && std::fseek(f, long(only * hdz::STREAM), SEEK_SET) != 0) die("no such frame in ", cells_file);
  long n = 0;
  while (std::fread(cells.data(), 1, hdz::STREAM, f) == hdz::STREAM) {
    hdz::decode_frame(cells.data(), cells.size(), rgbx.data());
    if (std::fwrite(rgbx.data(), 1, rgbx.size(), stdout) != rgbx.size()) die("cannot write frames");
    n++;
    if (only >= 0) break;
  }
  std::fclose(f);
  if (n == 0) die("no such frame in ", cells_file);
  return 0;
}

struct Args {
  const char *rec = nullptr, *bits = nullptr;
  double offset = -1.98e6, start = 0, seconds = 1e30;
  int avg = 8;
};

void print_status(const hdz::Status &s, FILE *to) {
  std::fprintf(to, "frames %llu locked %d carrier %.0f Hz clock %.1f ppm evm %.1f dB\n", (unsigned long long)s.frames, int(s.locked),
               s.carrier_hz, s.clock_ppm, s.evm_db);
}

int replay(const Args &a) {
  FILE *in = std::fopen(a.rec, "rb");
  if (!in) die("cannot open ", a.rec);
  if (std::fseek(in, long(a.start * 40e6) * 4, SEEK_SET) != 0) die("cannot seek in ", a.rec);
  FILE *bits = a.bits ? std::fopen(a.bits, "wb") : nullptr;
  if (a.bits && !bits) die("cannot write ", a.bits);
  hdz::FrontEnd fe(a.offset, a.avg);
  std::vector<int16_t> buf(2 * 65536);
  std::vector<uint8_t> padded(hdz::STREAM);
  uint64_t left = uint64_t(std::min(a.seconds * 40e6, 1e18));
  const auto on_frame = [&](const uint8_t *cells, size_t n) {
    std::memcpy(padded.data(), cells, n);
    std::memset(padded.data() + n, 0, hdz::STREAM - n);
    if (bits && std::fwrite(padded.data(), 1, padded.size(), bits) != padded.size()) die("cannot write ", a.bits);
  };
  size_t got;
  while (left && (got = std::fread(buf.data(), 4, std::min<uint64_t>(left, 65536), in)) > 0) {
    fe.push(buf.data(), got, on_frame);
    left -= got;
  }
  std::fclose(in);
  if (bits && std::fclose(bits) != 0) die("cannot write ", a.bits);
  print_status(fe.status(), stdout);
  return 0;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc == 5 && !std::strcmp(argv[1], "--coef-from-bits")) return coef_from_bits(argv[2], std::atol(argv[3]), argv[4]);
  if ((argc == 3 || (argc == 5 && !std::strcmp(argv[3], "--frame"))) && !std::strcmp(argv[1], "--from-bits"))
    return from_bits(argv[2], argc == 5 ? std::atol(argv[4]) : -1);
  if (argc >= 2 && argv[1][0] != '-') {
    Args a;
    a.rec = argv[1];
    for (int i = 2; i < argc; i++) {
      const bool more = i + 1 < argc;
      if (more && !std::strcmp(argv[i], "--offset")) a.offset = std::atof(argv[++i]);
      else if (more && !std::strcmp(argv[i], "--start")) a.start = std::atof(argv[++i]);
      else if (more && !std::strcmp(argv[i], "--seconds")) a.seconds = std::atof(argv[++i]);
      else if (more && !std::strcmp(argv[i], "--avg")) a.avg = std::atoi(argv[++i]);
      else if (more && !std::strcmp(argv[i], "--bits")) a.bits = argv[++i];
      else die("unknown argument ", argv[i]);
    }
    return replay(a);
  }
  die("usage: hdz_replay --coef-from-bits CELLS_FILE FRAME OUT_PREFIX | --from-bits CELLS_FILE [--frame N] | REC.cs16 [--offset HZ] [--start S] [--seconds S] [--avg N] [--bits OUT]");
}
