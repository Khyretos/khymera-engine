// khy/CameraFadeEase.h (G433c): the camera fade's share per script body, eased in and out, a fade group fading whole.
#include "khy/CameraFadeEase.h"

#include <gtest/gtest.h>

namespace {

struct B {
    uint32_t id = 0;
    uint32_t fadeGroup = 0;
    float fade = 0.0f;
    float fadeWhole = 0.0f;
};

void run(std::vector<B>& bodies, const std::vector<uint32_t>& met, bool metOnly, float dt, float ease, int frames = 1) {
    std::vector<uint32_t> a, g, f;
    for (int i = 0; i < frames; ++i) khy::camera_fade::ease(bodies, met, metOnly, dt, ease, a, g, {}, f);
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
    // a textured wall's own uv (block texture tiled by world position) is never a share (CB n135 phone: solid bands)
    for (const float v : { -0.6f, -0.75f, -1.0f, -1.5f, -2.0f, -25.0f, -300.0f })
        EXPECT_FLOAT_EQ(khy::camera_fade::shareOf(glm::vec2(0.4f, v)), 1.0f) << v;
    for (const float v : { -0.6f, -3.0f, -25.0f, -130.0f, -300.0f })
        EXPECT_FLOAT_EQ(khy::camera_fade::wholeOf(glm::vec2(0.4f, v)), 0.0f) << v; // nor a whole share
}

TEST(CameraFadeEase, AGroupTheGameNamesFadesWholeUnmetAndEasesBackWhenDropped) {
    // the storey above the walker (group 7) and the roof (group 9) fill the top of the view, met by no ray (PC n134)
    std::vector<B> bodies{ { 10, 7, 0.0f }, { 11, 9, 0.0f }, { 12, 8, 0.0f }, { 13, 0, 0.0f } };
    std::vector<uint32_t> a, g, f;
    const std::vector<uint32_t> forced{ 9, 7 };
    for (int i = 0; i < 2; ++i) khy::camera_fade::ease(bodies, {}, true, 0.1f, 0.4f, a, g, forced, f);
    EXPECT_NEAR(bodies[0].fade, 0.5f, 1e-5f);      // eased like a met body: half way after 0.2 of 0.4 s
    EXPECT_NEAR(bodies[0].fadeWhole, 0.5f, 1e-5f); // and all of it, past the walker too
    EXPECT_NEAR(bodies[1].fadeWhole, 0.5f, 1e-5f);
    EXPECT_FLOAT_EQ(bodies[2].fade, 0.0f);         // the storey the walker is on: only what the rays meet
    EXPECT_FLOAT_EQ(bodies[2].fadeWhole, 0.0f);
    EXPECT_FLOAT_EQ(bodies[3].fadeWhole, 0.0f);
    // the walker's own storey met by a ray: the usual fade only, never whole (its floor and far walls stay)
    khy::camera_fade::ease(bodies, { 12 }, true, 0.1f, 0.0f, a, g, forced, f);
    EXPECT_FLOAT_EQ(bodies[2].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[2].fadeWhole, 0.0f);
    for (int i = 0; i < 4; ++i) khy::camera_fade::ease(bodies, {}, true, 0.1f, 0.4f, a, g, {}, f); // from 1 (the step at once)
    EXPECT_NEAR(bodies[0].fadeWhole, 0.0f, 1e-5f); // dropped (the walker went up): back, eased, no pop
    EXPECT_NEAR(bodies[0].fade, 0.0f, 1e-5f);
    // the game fading by layer alone (metOnly false): everything fades the usual way, nothing whole
    khy::camera_fade::ease(bodies, {}, false, 0.1f, 0.0f, a, g, forced, f);
    EXPECT_FLOAT_EQ(bodies[2].fade, 1.0f);
    EXPECT_FLOAT_EQ(bodies[0].fadeWhole, 0.0f);
}

TEST(CameraFadeEase, BothSharesRideInTheUvAndComeBackOut) {
    for (const float share : { 0.0f, 0.3f, 0.5f, 1.0f })
        for (const float whole : { 0.0f, 0.25f, 0.5f, 1.0f }) {
            const glm::vec2 uv = khy::camera_fade::shareUv(share, whole);
            // (at uv.y -1000 a float keeps about 1e-4 of the share: far finer than a fade can show)
            EXPECT_NEAR(khy::camera_fade::shareOf(uv), share, 2.5e-4f) << share << " " << whole;
            EXPECT_NEAR(khy::camera_fade::wholeOf(uv), whole, 0.5f / khy::camera_fade::kWholeSteps) << share << " " << whole;
        }
    EXPECT_FLOAT_EQ(khy::camera_fade::wholeOf(glm::vec2(0.3f, 0.7f)), 0.0f); // a plain uv: none whole
    EXPECT_FLOAT_EQ(khy::camera_fade::wholeOf(khy::camera_fade::shareUv(0.4f, 3.0f)), 1.0f); // clamped
}
