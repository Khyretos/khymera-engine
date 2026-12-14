// G240 (KD carry_hands on 322e12fe7): a hand under a freed wall plank lay on its edge, the palm's bone line on the
// plank's under face, so the palm was 30 mm into it and the fingers' first bones 13-35 mm. The carry now moves the
// hand's next target out of the face by what the drawn hand is in (games/template/animation/CarryClear.h); here the
// same loop against a plank as drawn (khy::surfaceDepth), one frame late as in the game.

#include "CarryClear.h"

#include "khy/BodyShape.h"
#include "khy/Equipment.h"

#include <gtest/gtest.h>

#include <algorithm>

namespace {

// A 2 m plank, 3 cm thick, 20 cm wide, its middle at the origin; the palm as KD's log measured it: radius 33 mm, its
// bone line 2.8 mm under the plank's under face (30.2 mm in).
khy::GripSurface plank() {
    khy::GripSurface s;
    khy::GripSurface::Box b;
    b.half = glm::vec3(1.0f, 0.015f, 0.1f);
    s.boxes.push_back(b);
    return s;
}

khy::Capsule palmAt(float down) {
    const float y = -0.015f - 0.0028f - down;
    return { glm::vec3(0.30f, y, -0.04f), glm::vec3(0.30f, y, 0.06f), 0.033f };
}

// Runs the carry's loop for `seconds` at `fps`; returns the worst depth over its last half second (m) and the clearance.
std::pair<float, float> settle(float fps, float seconds, float clear0 = 0.0f) {
    const khy::GripSurface s = plank();
    const float dt = 1.0f / fps;
    float clear = clear0, worstLate = 0.0f;
    const int frames = static_cast<int>(seconds * fps);
    for (int f = 0; f < frames; ++f) {
        const float depth = khy::surfaceDepth(palmAt(clear), s); // drawn with last frame's target
        if (f >= frames - static_cast<int>(0.5f * fps)) worstLate = std::max(worstLate, depth);
        clear = starter::carryClearStep(clear, depth, dt);
    }
    return { worstLate, clear };
}

} // namespace

TEST(CarryClear, TheLogsPalmIsAsDeepAsKdMeasured) {
    EXPECT_NEAR(khy::surfaceDepth(palmAt(0.0f), plank()) * 1000.0f, 30.2f, 0.5f);
}

TEST(CarryClear, AHandInThePlankComesOutAndStaysTouching) {
    for (const float fps : { 60.0f, 30.0f, 15.0f }) {
        const auto [worst, clear] = settle(fps, 3.0f);
        EXPECT_LT(worst * 1000.0f, 3.0f) << fps << " fps"; // the gate: no hand-in-piece line over 20 mm; touching is ~1
        EXPECT_GT(clear, 0.025f) << fps << " fps";
        EXPECT_LT(clear, 0.035f) << fps << " fps"; // no further off than it was in
    }
}

TEST(CarryClear, OutWithinAFewFramesNeverInOneJump) {
    const khy::GripSurface s = plank();
    float clear = 0.0f;
    for (int f = 0; f < 15; ++f) {
        const float before = clear;
        clear = starter::carryClearStep(clear, khy::surfaceDepth(palmAt(clear), s), 1.0f / 60.0f);
        EXPECT_LE(clear - before, 0.6f / 60.0f + 1e-6f); // never faster than the palm fix (0.6 m/s)
    }
    EXPECT_LT(khy::surfaceDepth(palmAt(clear), s) * 1000.0f, 20.0f); // a quarter second at 60 fps
}

TEST(CarryClear, AClearHandEasesBackOntoTheFace) {
    // Kept 6 cm off with nothing in: back toward the face, slowly (no snap), and never into it past touching.
    float clear = 0.06f;
    const float next = starter::carryClearStep(clear, 0.0f, 1.0f / 60.0f);
    EXPECT_LT(next, clear);
    EXPECT_GT(next, clear - 0.001f);
    const auto [worst, end] = settle(60.0f, 10.0f, 0.06f);
    EXPECT_LT(worst * 1000.0f, 3.0f);
    EXPECT_LT(end, 0.035f);
    EXPECT_EQ(starter::carryClearStep(0.5f, 1.0f, 1.0f), 0.1f); // capped
    EXPECT_EQ(starter::carryClearStep(0.0f, 0.0f, 1.0f / 60.0f), 0.0f);
}
