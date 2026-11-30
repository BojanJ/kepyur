// From kestrel-gnd (platform/quest), by its author; licensed GPL-2.0 here as part of Kepyur.
// The Quest's open gesture (quest/menu_gesture.hpp): the left hand's
// pinch from the joints, its palm toward the eyes.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "quest/menu_gesture.hpp"

using namespace quest::pointer;

static Q axis_angle(V3 a, float rad) {
    const float s = std::sin(rad / 2);
    return {a.x * s, a.y * s, a.z * s, std::cos(rad / 2)};
}
static const Q kIdentity{0, 0, 0, 1};
static const float kPi = 3.14159265f;

// The open gesture alone (MenuGesture): the left hand, its palm toward the eye.
static GestureHand facing(float gap) {
    GestureHand h;
    h.valid = true;
    h.thumb_tip = {0, 0, -0.3f};
    h.index_tip = {gap, 0, -0.3f};
    // The palm's -Y toward the eye: its +Y points away, down the -Z axis.
    h.palm = {axis_angle({1, 0, 0}, -kPi / 2), {0, 0, -0.3f}};
    return h;
}
static int fires(MenuGesture& g, const GestureHand& h, int frames = 1) {
    int n = 0;
    for (int i = 0; i < frames; ++i) n += g.update(h, {0, 0, 0});
    return n;
}

static void gesture_once_per_pinch() {
    MenuGesture g;
    assert(fires(g, facing(0.05f)) == 0);
    assert(fires(g, facing(0.01f), 10) == 1);
    puts("ok gesture_once_per_pinch");
}

static void gesture_hysteresis() {
    MenuGesture g;
    fires(g, facing(0.05f));
    assert(fires(g, facing(0.01f)) == 1);
    assert(fires(g, facing(0.02f)) == 0 && fires(g, facing(0.01f)) == 0);   // never let go
    assert(fires(g, facing(0.031f)) == 0 && fires(g, facing(0.01f)) == 1);
    puts("ok gesture_hysteresis");
}

static void gesture_palm_away() {
    MenuGesture g;
    GestureHand open = facing(0.05f), pinch = facing(0.01f);
    open.palm = pinch.palm = {kIdentity, {0, 0, -0.3f}};
    assert(fires(g, open) == 0 && fires(g, pinch, 10) == 0);
    puts("ok gesture_palm_away");
}

// The hand's data starts (or comes back) already pinched: the pinch that
// opened the window is not a second request.
static void gesture_needs_release_after_return() {
    MenuGesture g;
    assert(fires(g, facing(0.01f), 10) == 0);
    assert(fires(g, facing(0.05f)) == 0 && fires(g, facing(0.01f), 10) == 1);
    puts("ok gesture_needs_release_after_return");
}

// Back (or first seen) half open: between the two thresholds it is still the
// old pinch, not a hand seen open.
static void gesture_half_open_return_is_not_open() {
    MenuGesture g;
    assert(fires(g, facing(0.016f)) == 0 && fires(g, facing(0.014f), 10) == 0);
    fires(g, facing(0.05f));
    assert(fires(g, facing(0.01f)) == 1);
    fires(g, GestureHand{}, 3);
    assert(fires(g, facing(0.02f)) == 0 && fires(g, facing(0.012f), 10) == 0);
    assert(fires(g, facing(0.031f)) == 0 && fires(g, facing(0.01f)) == 1);
    puts("ok gesture_half_open_return_is_not_open");
}

static void gesture_lost_hand_rearms() {
    MenuGesture g;
    fires(g, facing(0.05f));
    assert(fires(g, facing(0.01f)) == 1);
    assert(fires(g, GestureHand{}, 3) == 0);
    assert(fires(g, facing(0.01f)) == 0);
    assert(fires(g, facing(0.05f)) == 0 && fires(g, facing(0.01f)) == 1);
    puts("ok gesture_lost_hand_rearms");
}

int main() {
    gesture_once_per_pinch();
    gesture_hysteresis();
    gesture_palm_away();
    gesture_needs_release_after_return();
    gesture_lost_hand_rearms();
    gesture_half_open_return_is_not_open();
    return 0;
}
