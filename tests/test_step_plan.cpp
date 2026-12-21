// G694: how a frame's real time becomes simulation ticks (khy/StepPlan.h). Kees 13 Dec: below 30 fps every game ran in
// slow motion (2 catch-up ticks of 1/60 s a frame = half speed at 15 fps).
#include "khy/StepPlan.h"

#include <gtest/gtest.h>

namespace {

using khy::planSteps;
using khy::StepMode;

// Game seconds over `seconds` of frames at `fps`, ticking the way Application's loop does.
double gameSpeed(StepMode mode, float fps, uint32_t catchUp, float maxStep = khy::kDefaultMaxStep, float seconds = 10.0f) {
    const float fixedDt = 1.0f / 60.0f, dt = 1.0f / fps;
    float acc = 0.0f;
    double game = 0.0;
    const int frames = static_cast<int>(seconds * fps);
    for (int f = 0; f < frames; ++f) {
        const khy::StepPlan p = planSteps(mode, acc, dt, fixedDt, catchUp, maxStep);
        if (mode == StepMode::Fixed) {
            acc = p.accumulator;
            while (acc >= fixedDt) { game += double(fixedDt); acc -= fixedDt; }
        } else {
            game += static_cast<double>(p.tickDt) * p.ticks;
        }
    }
    return game / double(seconds);
}

} // namespace

TEST(StepPlan, TheEnginesCatchUpKeepsRealSpeedDownTo15Fps) {
    EXPECT_EQ(khy::kDefaultCatchUpSteps, 4u);
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 60.0f, 4), 1.0, 0.01);
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 30.0f, 4), 1.0, 0.01);
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 15.0f, 4), 1.0, 0.01);
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 10.0f, 4), 0.667, 0.01) << "below 15 fps: 4 ticks a frame, slow motion";
    // The old cap: half speed at 15 fps (what Kees saw).
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 15.0f, 2), 0.5, 0.01);
    EXPECT_NEAR(gameSpeed(StepMode::Fixed, 30.0f, 2), 1.0, 0.01);
}

TEST(StepPlan, FixedTicksAreAlwaysTheSameLengthAndTheRestWaits) {
    const khy::StepPlan p = planSteps(StepMode::Fixed, 0.0f, 0.025f, 1.0f / 60.0f, 4, 0.0f);
    EXPECT_EQ(p.ticks, 1u);
    EXPECT_FLOAT_EQ(p.tickDt, 1.0f / 60.0f);
    EXPECT_NEAR(p.accumulator, 0.025f, 1e-6f); // the loop takes one tick off; 8.3 ms waits for the next frame
    EXPECT_FLOAT_EQ(p.dropped, 0.0f);
    // A 1 s stall: 4 ticks, the rest dropped (no spiral).
    const khy::StepPlan stall = planSteps(StepMode::Fixed, 0.0f, 1.0f, 1.0f / 60.0f, 4, 0.0f);
    EXPECT_EQ(stall.ticks, 4u);
    EXPECT_NEAR(stall.dropped, 1.0f - 4.0f / 60.0f, 1e-5f);
}

TEST(StepPlan, VariableTicksRunTheFramesOwnTime) {
    // 15 fps, max tick 1/30: 2 ticks of 33.3 ms, real speed.
    khy::StepPlan p = planSteps(StepMode::Variable, 0.0f, 1.0f / 15.0f, 1.0f / 60.0f, 4, 1.0f / 30.0f);
    EXPECT_EQ(p.ticks, 2u);
    EXPECT_NEAR(p.tickDt, 1.0f / 30.0f, 1e-6f);
    // 100 fps: one 10 ms tick.
    p = planSteps(StepMode::Variable, 0.0f, 0.01f, 1.0f / 60.0f, 4, 1.0f / 30.0f);
    EXPECT_EQ(p.ticks, 1u);
    EXPECT_NEAR(p.tickDt, 0.01f, 1e-6f);
    EXPECT_NEAR(gameSpeed(StepMode::Variable, 15.0f, 4), 1.0, 0.01);
    EXPECT_NEAR(gameSpeed(StepMode::Variable, 8.0f, 4), 1.0, 0.01) << "4 x 33 ms = down to 7.5 fps";
    EXPECT_NEAR(gameSpeed(StepMode::Variable, 5.0f, 4), 0.667, 0.01) << "below that, slow motion here too";
}
