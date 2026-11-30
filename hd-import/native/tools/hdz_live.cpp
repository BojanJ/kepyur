// hdz_live: kepyur-hd's radio (scan / watch) on the desktop with the adapter plugged in; hdz_sim is the same
// program against a recording played back as a tunable adapter (HDZ_SIM_FILE, HDZ_SIM_CENTRE).
//   hdz_live [--scan | --watch MHZ] [--antennas 1|2] [--frames] [--gain DB|auto] [--record SECONDS PREFIX] [-v]
// --antennas 2: both of the adapter's antennas, combined (a recording then also writes PREFIX-b.cs16; hdz_sim plays
// HDZ_SIM_FILE's -b.cs16 twin as the second antenna when there is one).
//   ... --frames | ffplay -f rawvideo -pixel_format rgb0 -video_size 960x720 -framerate 60 -fflags nobuffer -i -
// Status JSON goes to stderr once a second.
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "log.h"
#include "radio.h"

using namespace kp;
static std::atomic<bool> g_stop{false};

int main(int argc, char **argv) {
  std::string mode = "scan", rec_prefix;
  double mhz = 5658, gain = Radio::kGainAuto, rec_s = 0;
  bool frames = false;
  int antennas = 1;
  for (int i = 1; i < argc; i++) {
    const std::string k = argv[i];
    if (k == "--scan") mode = "scan";
    else if (k == "--watch" && i + 1 < argc) { mode = "watch"; mhz = std::atof(argv[++i]); }
    else if (k == "--gain" && i + 1 < argc) gain = std::string(argv[++i]) == "auto" ? Radio::kGainAuto : std::atof(argv[i]);
    else if (k == "--record" && i + 2 < argc) { rec_s = std::atof(argv[++i]); rec_prefix = argv[++i]; }
    else if (k == "--antennas" && i + 1 < argc) antennas = std::atoi(argv[++i]);
    else if (k == "--frames") frames = true;
    else if (k == "-v") set_log_debug(true);
    else {
      std::fprintf(stderr, "usage: hdz_live [--scan | --watch MHZ] [--antennas 1|2] [--frames] [--gain DB|auto] [--record SECONDS PREFIX] [-v]\n");
      return 2;
    }
  }
  std::signal(SIGINT, [](int) { g_stop = true; });
  std::signal(SIGTERM, [](int) { g_stop = true; });
  std::signal(SIGPIPE, [](int) { g_stop = true; });
  Radio radio([&](const uint8_t *rgbx) {
    if (frames && !g_stop) {
      std::fwrite(rgbx, 1, size_t(hdz::W) * hdz::H * 4, stdout);
      std::fflush(stdout);
    }
  });
  radio.set_gain(gain);
  radio.set_antennas(antennas);
  try {
    radio.open(-1);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "open failed: %s\n", e.what());
    return 1;
  }
  if (mode == "scan") radio.scan();
  else radio.watch(mhz * 1e6);
  if (rec_s > 0) radio.record(rec_s, rec_prefix);
  while (!g_stop) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    std::fprintf(stderr, "%s\n", radio.status_json().c_str());
  }
  radio.close();
  return 0;
}
