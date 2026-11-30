// The radio's rules, kept apart from the hardware so they can be tested: which channels a scan visits, how a
// scan's sightings merge into the list and what is watched next (kepyur's scan_step_done), when stream restarts
// count as an unstable USB link, signal bars from the decoder's EVM, and the gain that follows the signal level.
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

// The gain during a watch, from the level of the samples (rms in 12-bit ADC units). Too little gain leaves a
// weak signal under the ADC's own noise, too much overloads the receiver (native/README.md "Gain"). Outside
// kLow..kHigh the gain moves towards kTarget in whole dB, at most kUp up and kDown down per stretch, and the
// stretch after a change is skipped (it holds samples of both gains). MEASURED: clean at rms 411, overloaded at
// 810; an overloaded receiver limits at rms ~1250, so the level it shows is never above the true one and a
// large step down cannot overshoot (kDown is what 1250 asks for).
class GainControl {
 public:
  static constexpr double kTarget = 150, kLow = 85, kHigh = 260;  // rms
  static constexpr double kUp = 6, kDown = 18;                    // dB per change
  explicit GainControl(double gain_db = 12, double max_db = 0) : gain_(gain_db), max_(max_db) {}
  double update(double rms);  // one stretch of samples; returns the gain to use from now on
  double gain() const { return gain_; }

 private:
  double gain_, max_;
  bool skip_ = false;
};

}  // namespace kp
