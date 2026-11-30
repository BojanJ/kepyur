// From kestrel-gnd (platform/quest), by its author; licensed GPL-2.0 here as part of Kepyur.
// The left hand's open gesture on the Quest (pointer.hpp).
#include "quest/menu_gesture.hpp"

#include <cmath>

namespace quest::pointer {

namespace {
V3 add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 scale(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(V3 a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 a) {
    const float l = length(a);
    return l > 1e-6f ? scale(a, 1 / l) : V3{};
}
}  // namespace

V3 rotate(Q q, V3 v) {
    // v + 2 q.xyz x (q.xyz x v + w v)
    const V3 u{q.x, q.y, q.z};
    const V3 t = add(cross(u, v), scale(v, q.w));
    return add(v, scale(cross(u, t), 2));
}

bool MenuGesture::update(const GestureHand& left, V3 eye) {
    if (!left.valid) { pinched_ = true; seen_open_ = false; return false; }
    pinched_ = length(sub(left.thumb_tip, left.index_tip)) < (pinched_ ? kPinchOut : kPinchIn);
    if (!pinched_) { seen_open_ = true; return false; }
    if (!seen_open_) return false;
    seen_open_ = false;   // this pinch is spent, whichever way the palm faced
    return dot(rotate(left.palm.q, {0, -1, 0}), unit(sub(eye, left.palm.p))) > kFacingCos;
}

}  // namespace quest::pointer
