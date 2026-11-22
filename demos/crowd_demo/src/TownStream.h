#pragma once

#include <algorithm>

namespace kke_crowd {

// How much of the next frame the town may take while it goes up behind the
// menu (task 217b). A fixed 6 ms share made the town take 4-8 s where it
// takes 0.3 s at once: at 21-24 fps a fixed share is a small part of a long
// frame. This one takes what a 60 fps frame has left after everything else
// the last frame did (its time minus the town's own share), so a fast frame
// builds more and a slow one less, and the frame stays at 60 fps where the
// rest of it allows. Pure (tests/test_town_stream.cpp).
struct TownShare {
    double targetMs = 15.0; // a 60 fps frame, with a little room for the rest
    double minMs = 1.5;     // always some progress, even on a slow machine
    double maxMs = 12.0;    // never a frame that looks like a hitch
};

inline double townShareMs(double lastFrameMs, double lastShareMs, const TownShare& s = {}) {
    if (lastFrameMs <= 0.0) return s.minMs; // the first frame: nothing measured yet
    const double rest = std::max(0.0, lastFrameMs - lastShareMs);
    return std::clamp(s.targetMs - rest, s.minMs, s.maxMs);
}

} // namespace kke_crowd
