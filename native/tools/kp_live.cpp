// kp_live: kepyur's radio (scan / watch / stream test) on the desktop with the adapter plugged in; kp_sim is the
// same program against a recording played back as a tunable adapter (tools/sim_receiver.cpp).
//   kp_live --scan [analog|hdz|both]        scan for those systems (default both), then watch the best pilot
//   kp_live --watch 5769 [--kind analog|hdz]  watch one frequency (MHz) as that system (default analog), whether
//                                           or not anything is there
//   kp_live --test 1 60                     stream test: rate_sel (1 = 40 MS/s, 2 = 20 MS/s), seconds
//   ... --antennas 2|best                   both of the adapter's antennas: combined, or the better one at a
//                                           time (default 1: antenna A)
//   ... --stop-after S                      end the scan after S seconds (watch what it found, else idle)
//   ... --retune S MHZ                      after S seconds, watch MHZ instead (the same kind)
//   ... --gain DB|auto                      fixed gain, or each system's own way (the default)
//   ... --record SECONDS PREFIX             save the first SECONDS of the watch as PREFIX.cs16 + .json (two
//                                           antennas: + PREFIX-b.cs16), then stop
//   ... --frames | ffplay -f rawvideo -pixel_format rgb0 -video_size 720x480 -framerate 60 -fflags nobuffer -i -
//                                           (HDZero: 960x720)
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
  std::string mode = "scan";
  double mhz = 5769, secs = 60, rec_secs = 0, stop_after = -1, retune_s = -1, retune_mhz = 0, gain = Radio::kGainAuto;
  int systems = kBoth;
  Kind kind = Kind::Analog;
  const auto is_hdz = [](const std::string &v) { return v == "hdz" || v == "hdzero"; };
  std::string rec_prefix;
  int rate = 1;
  Diversity diversity = Diversity::One;
  bool frames = false;
  for (int i = 1; i < argc; i++) {
    const std::string k = argv[i];
    if (k == "--scan") {
      mode = "scan";
      const std::string v = i + 1 < argc ? argv[i + 1] : "";
      if (v == "analog" || v == "both" || is_hdz(v)) systems = v == "analog" ? kAnalog : v == "both" ? kBoth : kHdz, i++;
    }
    else if (k == "--kind" && i + 1 < argc) kind = is_hdz(argv[++i]) ? Kind::Hdz : Kind::Analog;
    else if (k == "--gain" && i + 1 < argc) gain = std::string(argv[++i]) == "auto" ? Radio::kGainAuto : std::atof(argv[i]);
    else if (k == "--watch" && i + 1 < argc) { mode = "watch"; mhz = std::atof(argv[++i]); }
    else if (k == "--test" && i + 2 < argc) { mode = "test"; rate = std::atoi(argv[++i]); secs = std::atof(argv[++i]); }
    else if (k == "--stop-after" && i + 1 < argc) stop_after = std::atof(argv[++i]);
    else if (k == "--retune" && i + 2 < argc) { retune_s = std::atof(argv[++i]); retune_mhz = std::atof(argv[++i]); }
    else if (k == "--frames") frames = true;
    else if (k == "--antennas" && i + 1 < argc) {
      const std::string v = argv[++i];
      diversity = v == "best" ? Diversity::Best : v == "2" ? Diversity::Combine : Diversity::One;
    }
    else if (k == "--record" && i + 2 < argc) { rec_secs = std::atof(argv[++i]); rec_prefix = argv[++i]; }
    else if (k == "-v") set_log_debug(true);
    else {
      std::fprintf(stderr, "usage: kp_live [--scan [analog|hdz|both] [--stop-after SECONDS] | --watch MHZ [--kind analog|hdz] [--retune SECONDS MHZ] | --test RATE_SEL "
                           "SECONDS] [--antennas 1|2|best] [--gain DB|auto] [--record SECONDS PREFIX] [--frames] [-v]\n");
      return 2;
    }
  }
  std::signal(SIGINT, [](int) { g_stop = true; });
  std::signal(SIGTERM, [](int) { g_stop = true; });
  std::signal(SIGPIPE, [](int) { g_stop = true; });
  Radio radio([&](const Frame &f) {
    if (frames && !g_stop) {
      std::fwrite(f.data, 1, static_cast<size_t>(f.width) * f.height * 4, stdout);
      std::fflush(stdout);
    }
  });
  try {
    radio.open(-1);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "open failed: %s\n", e.what());
    return 1;
  }
  radio.set_diversity(diversity);
  radio.set_gain(gain);
  if (rec_secs > 0) radio.record(rec_secs, rec_prefix);
  if (mode == "scan") radio.scan(systems);
  else if (mode == "watch") radio.watch(mhz * 1e6, kind);
  else radio.stream_test(rate, secs);
  const auto t0 = std::chrono::steady_clock::now();
  for (int tick = 1; !g_stop; tick++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (stop_after >= 0 && std::chrono::steady_clock::now() - t0 > std::chrono::duration<double>(stop_after)) {
      radio.stop_scan();
      stop_after = -1;
    }
    if (retune_s >= 0 && std::chrono::steady_clock::now() - t0 > std::chrono::duration<double>(retune_s)) {
      radio.watch(retune_mhz * 1e6, kind);
      retune_s = -1;
    }
    if (tick % 10) continue;
    const std::string st = radio.status_json();
    std::fprintf(stderr, "%s\n", st.c_str());
    if (mode == "test" && st.find("\"done\":true") != std::string::npos) break;
    // a recording: stop once its .json is there (written last)
    if (rec_secs > 0)
      if (FILE *j = std::fopen((rec_prefix + ".json").c_str(), "r")) {
        std::fclose(j);
        break;
      }
    if (mode == "test" && std::chrono::steady_clock::now() - t0 > std::chrono::duration<double>(secs + 30)) break;
  }
  radio.close();
  return 0;
}
