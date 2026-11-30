// From kestrel-gnd (platform/quest), by its author; licensed GPL-2.0 here as part of Kepyur.
#pragma once
// The left hand's open gesture on the Quest: a pinch (measured from the joints;
// the runtime's aim state leaves its pinch bits at 0 on Horizon, 2026-11-16)
// with the palm toward the eyes. Pure maths: no OpenXR types, host-tested
// (native/tests/quest_gesture_test.cpp). Metres, one space for everything.

namespace quest::pointer {

struct V3 { float x = 0, y = 0, z = 0; };
struct Q { float x = 0, y = 0, z = 0, w = 1; };
struct Pose { Q q; V3 p; };

V3 rotate(Q q, V3 v);

// The open gesture: the left hand pinched with its palm toward the eyes.
struct GestureHand {
    bool valid = false;
    V3 thumb_tip, index_tip;
    Pose palm;
};

class MenuGesture {
  public:
    static constexpr float kPinchIn = 0.015f, kPinchOut = 0.03f;   // thumb tip to index tip, m
    static constexpr float kFacingCos = 0.6f;                      // the palm's -Y toward the eye
    // True once, on the frame a pinch closes with the palm toward `eye`. A hand
    // whose data starts or comes back already pinched must open first: Horizon
    // hands the hand back still in the pinch that opened the window (2026-11-16).
    bool update(const GestureHand& left, V3 eye);

  private:
    bool pinched_ = true, seen_open_ = false;   // pinched until seen past kPinchOut
};

}  // namespace quest::pointer
