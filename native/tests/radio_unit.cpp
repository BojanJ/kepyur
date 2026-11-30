// Radio rules (scan list, next watch, USB faults, signal bars): plain asserts, exit code.
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>

#include "cores.h"
#include "rules.h"

#include <sched.h>

using namespace kp;

static const Channel *find(const std::vector<Channel> &l, const char *name) {
  for (const auto &c : l)
    if (c.name == name) return &c;
  return nullptr;
}

static void test_scan_nothing_ever() {
  std::vector<Channel> list;
  assert(finish_scan(list, {}, 0, 1000000) == 0);
  assert(list.empty());
}

static void test_scan_nothing_keeps_watched_channel() {
  const int64_t now = 1000000;
  std::vector<Channel> list{{"R1", 5658e6, -20, now - 120000}};
  assert(finish_scan(list, {}, 5658e6, now) == 5658e6);
  assert(list.size() == 1 && find(list, "R1"));
}

static void test_scan_best_first() {
  const int64_t now = 1000000;
  std::vector<Channel> list;
  const std::vector<Channel> found{{"R1", 5658e6, -15, now}, {"R4", 5769e6, -20, now}};
  assert(finish_scan(list, found, 0, now) == 5769e6);
  assert(list.size() == 2 && list[0].name == "R4" && list[1].name == "R1");
}

static void test_scan_merge_rule() {
  std::vector<Channel> list{{"R1", 5658e6, -20, 1000}};
  finish_scan(list, {{"R1", 5658e6, -16, 2000}}, 0, 2000);  // much worse: keep the old reading, update when seen
  assert(list.size() == 1 && list[0].evm_db == -20 && list[0].seen_ms == 2000);
  finish_scan(list, {{"R1", 5658e6, -18, 3000}}, 0, 3000);  // within 3 dB: the newer reading wins
  assert(list.size() == 1 && list[0].evm_db == -18 && list[0].seen_ms == 3000);
}

static void test_scan_prefers_watched_over_best() {
  const int64_t now = 1000000;
  std::vector<Channel> list;
  const std::vector<Channel> found{{"R1", 5658e6, -22, now}, {"R4", 5769e6, -15, now}};
  assert(finish_scan(list, found, 5769e6, now) == 5769e6);
}

static void test_scan_old_channels_not_auto_watched() {
  // nothing watched before, only a channel last seen 2 minutes ago: go idle (kepyur: seen in the last 60 s)
  const int64_t now = 1000000;
  std::vector<Channel> list{{"R3", 5732e6, -20, now - 120000}};
  assert(finish_scan(list, {}, 0, now) == 0);
  assert(list.size() == 1);
}

static void test_fault_window() {
  FaultWindow f;
  f.add(0);
  f.add(1000);
  assert(!f.unstable(1000));
  f.add(2000);
  assert(f.unstable(2000));
  assert(!f.unstable(7001));
  f.clear();
  assert(!f.unstable(2000));
}

static void test_evm_bars() {
  assert(evm_bars(-13) == 1);
  assert(evm_bars(-16) == 2);
  assert(evm_bars(-19) == 3);
  assert(evm_bars(-22) == 4);
  assert(evm_bars(-40) == 4);
  assert(evm_bars(-5) == 1);
}

static void test_raceband() {
  assert(kRaceband.size() == 8);
  assert(std::string(kRaceband[0].first) == "R1" && kRaceband[0].second == 5658e6);
  assert(std::string(kRaceband[7].first) == "R8" && kRaceband[7].second == 5917e6);
}

// Android resets a thread's affinity when it moves the app between cpusets: keep_on_core puts it back.
static void test_keep_on_core() {
  const int c = fastest_core();
  assert(c >= 0);
  assert(keep_on_core(c));    // was on all cores: pinned now
  assert(!keep_on_core(c));   // already there: nothing to do
  assert(sched_getcpu() == c);
  cpu_set_t all;
  CPU_ZERO(&all);
  for (int i = 0; i < CPU_SETSIZE; i++) CPU_SET(i, &all);
  assert(sched_setaffinity(0, sizeof all, &all) == 0);  // what Android did to the front-end thread
  assert(keep_on_core(c));
  cpu_set_t now;
  assert(sched_getaffinity(0, sizeof now, &now) == 0);
  assert(CPU_COUNT(&now) == 1 && CPU_ISSET(c, &now));
  assert(sched_setaffinity(0, sizeof all, &all) == 0);
}

static void test_gain_control() {
  GainControl g(12, 49.4);
  assert(g.update(150) == 12 && g.update(86) == 12 && g.update(259) == 12);  // in range: nothing
  assert(g.update(75) == 18);    // 6 dB low
  assert(g.update(1) == 18);     // the stretch after a change is skipped
  assert(g.update(150) == 18);
  assert(g.update(2) == 24);     // far too low: at most 6 dB up at a time
  g.update(150);
  assert(g.update(300) == 18);   // 6 dB high
  g.update(150);
  assert(g.update(1250) == 0);   // overloaded: 18 dB down, stopped by the bottom
  assert(g.update(150) == 0 && g.update(2000) == 0);  // no skip without a change
  GainControl hot(49.4, 49.4);   // the VTX comes on while the gain sits at the top
  assert(std::fabs(hot.update(1250) - 31.4) < 1e-9);
  hot.update(1250);
  assert(std::fabs(hot.update(900) - 15.4) < 1e-9);
  GainControl top(48, 49.4);
  assert(top.update(1) == 49.4 && top.update(1) == 49.4 && top.update(1) == 49.4);
  GainControl none(12, 0);       // a receiver without a gain range (the simulator)
  assert(none.update(1e4) == 0);
}

int main() {
  test_gain_control();
  test_scan_nothing_ever();
  test_scan_nothing_keeps_watched_channel();
  test_scan_best_first();
  test_scan_merge_rule();
  test_scan_prefers_watched_over_best();
  test_scan_old_channels_not_auto_watched();
  test_fault_window();
  test_evm_bars();
  test_raceband();
  test_keep_on_core();
  std::puts("radio_unit: ok");
  return 0;
}
