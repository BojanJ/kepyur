#include "rules.h"

#include <algorithm>
#include <cmath>

namespace kp {

double finish_scan(std::vector<Channel> &list, const std::vector<Channel> &found, double resume_hz, int64_t now_ms) {
  for (const auto &f : found) {
    auto it = std::find_if(list.begin(), list.end(), [&](const Channel &c) { return c.name == f.name; });
    if (it == list.end()) list.push_back(f);
    else if (f.evm_db <= it->evm_db + 3) *it = f;  // prefer the newer sighting unless much worse
    else it->seen_ms = f.seen_ms;
  }
  std::stable_sort(list.begin(), list.end(), [](const Channel &a, const Channel &b) { return a.evm_db < b.evm_db; });
  if (resume_hz > 0)
    for (const auto &c : list)
      if (std::fabs(c.hz - resume_hz) < 4e6) return c.hz;
  for (const auto &c : list)
    if (c.seen_ms >= now_ms - 60000) return c.hz;
  return resume_hz > 0 ? resume_hz : 0;
}

void FaultWindow::add(int64_t now_ms) {
  t_.push_back(now_ms);
  while (t_.size() > 3) t_.pop_front();
}

bool FaultWindow::unstable(int64_t now_ms) const {
  return t_.size() >= 3 && now_ms - t_.front() <= 5000;
}

double GainControl::update(double rms) {
  if (skip_) {
    skip_ = false;
    return gain_;
  }
  if (rms >= kLow && rms <= kHigh) return gain_;
  const double want = 20 * std::log10(kTarget / std::max(rms, 1e-3));
  const double g = std::clamp(gain_ + std::round(std::clamp(want, -kDown, kUp)), 0.0, max_);
  skip_ = g != gain_;
  return gain_ = g;
}

int evm_bars(float evm_db) {
  return std::clamp(static_cast<int>(std::floor((-evm_db - 10) / 3)), 1, 4);
}

}  // namespace kp
