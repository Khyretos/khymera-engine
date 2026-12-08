// khy/CameraFadeEase.h (G433c): the camera fade's share per script body, eased in and out, a fade group fading whole.
#include "khy/CameraFadeEase.h"

#include <gtest/gtest.h>

namespace {

struct B {
    uint32_t id = 0;
    uint32_t fadeGroup = 0;
    float fade = 0.0f;
};

void run(std::vector<B>& bodies, const std::vector<uint32_t>& met, bool metOnly, float dt, float ease, int frames = 1) {
    std::vector<uint32_t> a, g;
    for (int i = 0; i < frames; ++i) khy::camera_fade::ease(bodies, met, metOnly, dt, ease, a, g);
}

} // namespace

TEST(CameraFadeEase, StepMovesTowardMetOrSolidOverTheEase) {
    EXPECT_FLOAT_EQ(khy::camera_fade::step(0.0f, true, 0.1f, 0.4f), 0.25f);
    EXPECT_FLOAT_EQ(khy::camera_fade::step(1.0f, false, 0.1f, 0.4f), 0.75f);
    EXPECT_FLOAT_EQ(khy::camera_fade::step(0.9f, true, 0.1f, 0.4f), 1.0f);   // capped at 1
    EXPECT_FLOAT_EQ(khy::camera_fade::step(0.1f, false, 0.1f, 0.4f), 0.0f);  // and at 0
    EXPECT_FLOAT_EQ(khy::camera_fade::step(0.0f, true, 0.016f, 0.0f), 1.0f); // no ease: at once, as before
    EXPECT_FLOAT_EQ(khy::camera_fade::step(1.0f, false, 0.016f, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(khy::camera_fade::step(0.5f, true, -1.0f, 0.4f), 0.5f);  // a negative step changes nothing
}

TEST(CameraFadeEase, AMetBodyFadesInSmoothlyAndOutAgain) {
    std::vector<B> bodies{ { 1, 0, 0.0f }, { 2, 0, 0.0f } };
    run(bodies, { 1 }, true, 1.0f / 30.0f, 0.5f, 5);
    EXPECT_NEAR(bodies[0].fade, 5.0f / 15.0f, 1e-5f); // a third of the way after 5 of 15 frames: no pop
    EXPECT_FLOAT_EQ(bodies[1].fade, 0.0f);           // not met: stays solid
    run(bodies, { 1 }, true, 1.0f / 30.0f, 0.5f, 20);
    EXPECT_FLOAT_EQ(bodies[0].fade, 1.0f);
    run(bodies, {}, true, 1.0f / 30.0f, 0.5f, 3);   // a frame or three the rays miss it: it eases, never jumps back
    EXPECT_NEAR(bodies[0].fade, 0.8f, 1e-5f);
    run(bodies, {}, true, 1.0f / 30.0f, 0.5f, 30);
    EXPECT_FLOAT_EQ(bodies[0].fade, 0.0f);
}

TEST(CameraFadeEase, OneBodyMetFadesItsWholeGroupAndNoOther) {
    // a storey above you: wall 10 met, its other wall 11 and the bed 12 fade with it; the next home's storey (group 8) not
    std::vector<B> bodies{ { 10, 7, 0.0f }, { 11, 7, 0.0f }, { 12, 7, 0.0f }, { 20, 8, 0.0f }, { 30, 0, 0.0f } };
    run(bodies, { 10 }, true, 0.1f, 0.0f);
    EXPECT_FLOAT_EQ(bodies[0].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[1].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[2].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[3].fade, 0.0f);
    EXPECT_FLOAT_EQ(bodies[4].fade, 0.0f);
    run(bodies, { 30 }, true, 0.1f, 0.0f);          // a body without a group: only itself
    EXPECT_FLOAT_EQ(bodies[1].fade, 0.0f);
    EXPECT_FLOAT_EQ(bodies[4].fade, 1.0f);
}

TEST(CameraFadeEase, FadingByLayerAloneCountsEveryBodyAsMet) {
    std::vector<B> bodies{ { 1, 0, 0.0f }, { 2, 3, 0.0f } };
    run(bodies, {}, false, 0.1f, 0.0f);
    EXPECT_FLOAT_EQ(bodies[0].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[1].fade, 1.0f);
}

TEST(CameraFadeEase, TheShareRidesInTheUvAndComesBackOut) {
    for (const float f : { 0.0f, 0.25f, 0.5f, 1.0f }) EXPECT_FLOAT_EQ(khy::camera_fade::shareOf(khy::camera_fade::shareUv(f)), f);
    EXPECT_FLOAT_EQ(khy::camera_fade::shareOf(khy::camera_fade::shareUv(2.0f)), 1.0f); // clamped
    EXPECT_FLOAT_EQ(khy::camera_fade::shareOf(glm::vec2(0.3f, 0.7f)), 1.0f);         // a plain uv: the whole fade
    EXPECT_FLOAT_EQ(khy::camera_fade::shareOf(glm::vec2(0.0f, 0.0f)), 1.0f);
}
