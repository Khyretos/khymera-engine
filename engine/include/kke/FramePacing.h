#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace kke {

// Frame pacing under vsync (task 148d). With FIFO present and a frame queue,
// the time between two of the CPU's frames is not what the screen shows: a
// GPU that finishes each frame in 14 ms runs ahead until it waits for a free
// screen image, so the CPU sees 13.8 then 19.5 ms while the screen still
// gets a new picture at every refresh (13.8 + 19.5 = two refreshes). The p95
// of those intervals then reads 19.5 ms "over budget" for a run that never
// missed a refresh. These two numbers say what the player sees:
// - missed: refreshes that showed the previous picture again. A frame's
//   drift is how far behind a steady one-picture-per-refresh clock it ends
//   (its time since the start minus k refreshes), measured from the
//   earliest drift so far; a queue running ahead swings it by a few ms and
//   back, a miss steps it up a whole refresh for good. Rounded to whole
//   refreshes and never counted twice.
// - shownP95Ms: the p95 of how long each picture stayed on screen (one
//   refresh, plus one for each miss behind it): 16.7 ms at 60 Hz when
//   nothing was missed, whatever the CPU's own intervals did.
// Needs the refresh rate; without it (0) both fall back to the intervals.
// Pure data; tests/test_frame_pacing.cpp.
struct FramePacing {
    int frames = 0;
    int missed = 0;          // refreshes without a new picture
    float shownP95Ms = 0.0f; // p95 of how long each picture was on screen
};

// Works out how even the frames are under vsync.
inline FramePacing framePacing(const std::vector<float>& intervalsMs, float refreshHz) {
    FramePacing r;
    r.frames = static_cast<int>(intervalsMs.size());
    if (intervalsMs.empty()) return r;
    std::vector<float> shown;
    shown.reserve(intervalsMs.size());
    if (refreshHz <= 0.0f) {
        shown = intervalsMs;
    } else {
        const double period = 1000.0 / static_cast<double>(refreshHz);
        double t = 0.0, lowest = 0.0;
        long misses = 0;
        for (size_t k = 0; k < intervalsMs.size(); ++k) {
            t += static_cast<double>(intervalsMs[k]);
            const double drift = t - static_cast<double>(k + 1) * period;
            lowest = std::min(lowest, drift);
            const long behind = std::lround((drift - lowest) / period);
            const long fresh = std::max(0L, behind - misses);
            misses += fresh;
            shown.push_back(static_cast<float>(period * static_cast<double>(1 + fresh)));
        }
        r.missed = static_cast<int>(misses);
    }
    std::sort(shown.begin(), shown.end());
    r.shownP95Ms = shown[std::min(shown.size() - 1, static_cast<size_t>(0.95 * static_cast<double>(shown.size())))];
    return r;
}

} // namespace kke
