// Task 13: the destruction demo's frame-numbered env switches mean the same simulated moment at 30, 60 and 190 frames a second.
#include "SimFrames.h"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

using khy_destruct::SimFrames;

namespace {
struct Played {
    std::vector<double> reachedAt; // the simulated second each reached(n) fired
    int everyHits = 0;
    int last = 0;
};

// Plays `seconds` of simulated time at `fps` and records when frame 120 was reached and how often every(30) fired.
Played play(double fps, double seconds) {
    SimFrames f;
    Played r;
    const double dt = 1.0 / fps;
    double t = 0.0;
    while (t < seconds) {
        f.advance(dt);
        t += dt;
        if (f.reached(120)) r.reachedAt.push_back(t);
        if (f.every(30)) ++r.everyHits;
        r.last = f.frame();
    }
    return r;
}
} // namespace

TEST(SimFrames, AtSixtyAFrameIsTheOldFrameNumber) {
    SimFrames f;
    for (int i = 1; i <= 240; ++i) {
        f.advance(1.0 / 60.0);
        EXPECT_EQ(f.frame(), i) << "one frame is one 60th, as KHY_FIXED_DT=60 always was";
        EXPECT_EQ(f.every(30), i % 30 == 0) << i;
        EXPECT_EQ(f.reached(120), i == 120) << i;
    }
}

TEST(SimFrames, TheBenchTimingFiresTheSameMomentsAsTheVideoTiming) {
    const Played video = play(60.0, 6.0), bench = play(190.0, 6.0), slow = play(30.0, 6.0);
    for (const Played* r : { &video, &bench, &slow }) {
        ASSERT_EQ(r->reachedAt.size(), 1u) << "frame 120 is reached exactly once";
        EXPECT_NEAR(r->reachedAt[0], 2.0, 0.04) << "frame 120 is 2 s into the scene at any frame rate, not 0.6 s at 190 fps";
        EXPECT_EQ(r->everyHits, 12) << "every(30) fires every half second: 12 times in 6 s";
    }
}

TEST(SimFrames, ChargesPlacedBeforeTheDetonationStayBeforeIt) {
    // The demo fires (every 30) and detonates (frame 120): at every frame rate the 4 shots come before the detonation.
    for (double fps : { 30.0, 60.0, 190.0, 240.0 }) {
        SimFrames f;
        int shots = 0, shotsAtBoom = -1;
        for (int tStep = 0; double(tStep) * (1.0 / fps) < 3.0; ++tStep) {
            f.advance(1.0 / fps);
            if (f.every(30)) ++shots;
            if (f.reached(120)) shotsAtBoom = shots;
        }
        EXPECT_GE(shotsAtBoom, 3) << fps << " fps: the charges were on the wall before the detonation";
    }
}
