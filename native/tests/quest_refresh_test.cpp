// From kestrel-gnd (platform/quest), by its author; licensed GPL-2.0 here as part of Kepyur.
// The Quest's refresh for the video's rate (quest/refresh_rate.hpp).
#include <cassert>
#include <cstdio>
#include "quest/refresh_rate.hpp"

int main() {
    using quest::refresh_for;
    const std::vector<float> meta{72.00001f, 80, 90, 120.00001f};   // what Meta's runtime usually offers
    const std::vector<float> panel{90, 120.00001f, 100, 96.00001f, 80, 72.00001f};   // the 3S's panel modes
    assert(refresh_for(meta, 60) == 120.00001f);    // two refreshes a picture
    assert(refresh_for(meta, 30) == 120.00001f);    // the highest multiple, not 90
    assert(refresh_for(meta, 90) == 90);            // not 120: 90 is the multiple
    assert(refresh_for(meta, 120) == 120.00001f);
    assert(refresh_for(meta, 100) == 120.00001f);   // no multiple: the highest
    assert(refresh_for(meta, 144) == 120.00001f);
    assert(refresh_for(panel, 100) == 100);
    assert(refresh_for(panel, 50) == 100);
    assert(refresh_for(panel, 48) == 96.00001f);
    assert(refresh_for(meta, 0) == 0);              // no rate known yet
    assert(refresh_for({}, 60) == 0);               // nothing offered
    puts("quest_refresh_test: ok");
}
