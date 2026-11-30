// The Quest's two head-locked layers sized from Settings › Quest view (quest/view_size.hpp).
#include <cassert>
#include <cmath>
#include <cstdio>
#include "quest/view_size.hpp"

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
    const quest::Quads m = quest::quads(60, 1.0f);
    assert(near(m.pic_w, 1.1547f) && near(m.pic_h, 0.8660f));   // 4:3, 60 degrees wide at 1 m
    assert(near(m.ov_w, 1.5396f) && near(m.ov_h, 0.8660f));     // the overlay: 16:9, as tall as the picture
    assert(near(quest::quads(75, 2.0f).pic_w, 3.0693f));
    puts("quest_view_test: ok");
}
