// G240 (KD carry_hands on 322e12fe7): a hand under a freed wall plank lay on its edge, the palm's bone line on the
// plank's under face, so the palm was 30 mm into it and the fingers' first bones 13-35 mm. The carry now moves the
// hand's next target out of the face by what the drawn hand is in (games/template/animation/CarryClear.h); here the
// same loop against a plank as drawn (khy::surfaceDepth), one frame late as in the game.

#include "CarryClear.h"

#include "khy/BodyShape.h"
#include "khy/Equipment.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <utility>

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
        // the gate: no hand-in-piece line over 20 mm; touching is ~1 (in the game poseCarry's look ahead also catches the
        // ease back in the same frame, so this loop without it is the worse case)
        EXPECT_LT(worst * 1000.0f, fps >= 60.0f ? 3.0f : 5.0f) << fps << " fps";
        EXPECT_GT(clear, 0.025f) << fps << " fps";
        EXPECT_LT(clear, 0.035f) << fps << " fps"; // no further off than it was in
    }
}

TEST(CarryClear, OutByTheWholeDepthTheNextFrame) {
    // G240 r2 (BUILD g38: eased over a few frames, the plank pinned up onto the hands had them 52 mm in on the second
    // frame): the next frame's target is out by all of it.
    const khy::GripSurface s = plank();
    const float clear = starter::carryClearStep(0.0f, khy::surfaceDepth(palmAt(0.0f), s), 1.0f / 60.0f);
    EXPECT_LT(khy::surfaceDepth(palmAt(clear), s) * 1000.0f, 1.0f);
    EXPECT_LE(starter::kCarryClearFirst, starter::kCarryClearMost);
    EXPECT_GT(khy::surfaceDepth(palmAt(starter::kCarryClearFirst - 0.033f), s), 0.0f); // (a first frame's 35 mm clears this palm)
    EXPECT_EQ(khy::surfaceDepth(palmAt(starter::kCarryClearFirst), s), 0.0f);
}

TEST(CarryClear, AClearHandEasesBackOntoTheFace) {
    // Kept 6 cm off with nothing in: back toward the face, slowly (no snap), and never into it past touching.
    float clear = 0.06f;
    const float next = starter::carryClearStep(clear, 0.0f, 1.0f / 60.0f);
    EXPECT_LT(next, clear);
    EXPECT_GT(next, clear - 0.0025f); // 2 mm a 60 fps frame
    const auto [worst, end] = settle(60.0f, 10.0f, 0.06f);
    EXPECT_LT(worst * 1000.0f, 3.0f);
    EXPECT_LT(end, 0.035f);
    EXPECT_EQ(starter::carryClearStep(0.5f, 1.0f, 1.0f), starter::kCarryClearMost); // capped
    EXPECT_EQ(starter::carryClearStep(0.0f, 0.0f, 1.0f / 60.0f), 0.0f);
}
