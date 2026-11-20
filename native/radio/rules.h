// The radio's rules, kept apart from the hardware so they can be tested: which channels a scan visits, how a
// scan's sightings merge into the list and what is watched next (kepyur's scan_step_done), when stream restarts
// count as an unstable USB link, and signal bars from the decoder's EVM.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace kp {

struct Channel {
  std::string name;  // R1 .. R8
  double hz;         // carrier
  float evm_db;      // the decoder's constellation error: more negative is better
  int64_t seen_ms;   // steady-clock ms of the last scan that found it
};

// Raceband carriers.
inline constexpr std::array<std::pair<const char *, double>, 8> kRaceband{{
    {"R1", 5658e6}, {"R2", 5695e6}, {"R3", 5732e6}, {"R4", 5769e6},
    {"R5", 5806e6}, {"R6", 5843e6}, {"R7", 5880e6}, {"R8", 5917e6},
}};

// Merge this scan's sightings into `list` (same name: replaced if f.evm_db <= old + 3, else only seen_ms
// updated), sort best EVM first, and return the frequency to watch next, 0 = go idle: resume_hz if a listed
// channel is within 4 MHz of it; else the best channel seen in the last 60 s; else resume_hz if > 0; else 0.
double finish_scan(std::vector<Channel> &list, const std::vector<Channel> &found, double resume_hz, int64_t now_ms);

// Stream restarts during a watch: unstable at 3 or more within the last 5 s.
class FaultWindow {
 public:
  void add(int64_t now_ms);
  bool unstable(int64_t now_ms) const;
  void clear() { t_.clear(); }

 private:
  std::deque<int64_t> t_;
};

// 1..4 bars: -13 dB -> 1, -16 -> 2, -19 -> 3, -22 -> 4.
int evm_bars(float evm_db);

}  // namespace kp
