// From kestrel-gnd (platform/quest), by its author; licensed GPL-2.0 here as part of Kepyur.
#pragma once
// The Quest's refresh for the video's rate (the goggles' Screen Mode Auto).
#include <algorithm>
#include <cmath>
#include <vector>

namespace quest {

// The rate to ask of the headset for a camera of `fps` pictures a second,
// out of those it offers: the highest that is a whole multiple of it (each
// picture up for the same number of refreshes; the highest, as the
// compositor's lead is counted in frames). No multiple offered: the highest.
// 0: nothing to ask (no rate known, none offered).
inline float refresh_for(const std::vector<float>& offered, int fps) {
    if (fps <= 0) return 0;
    float multiple = 0, top = 0;
    for (const float r : offered) {
        top = std::max(top, r);
        const float k = r / float(fps);   // offered rates are 72.00001, 120.00001...
        if (std::round(k) >= 1 && std::fabs(k - std::round(k)) < 0.01f) multiple = std::max(multiple, r);
    }
    return multiple > 0 ? multiple : top;
}

}  // namespace quest
