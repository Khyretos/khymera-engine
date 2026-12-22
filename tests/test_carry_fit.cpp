// khy::carryFit (khy/CarryFit.h): which grip lets a carried thing sit best. The tests are the claims: a plank lying
// flush on both forearms and palms rests on four spots and does not clip; a plank through a forearm clips and
// loses; a plank held at one end hangs over; the hull way and the map way agree.
#include "TimingBudget.h"
#include "khy/CarryFit.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cstdio>
#include <vector>

namespace {

using khy::CarryCapsule;

// KD's wall plank: 2 m long (x), 0.04 thick (y), 0.4 wide (z).
const glm::vec3 kPlankHalf(1.0f, 0.02f, 0.2f);

// Both forearms pointing forward (z) from the elbows at z = 0, level, with a palm at the end of each; their tops at
// height `top`. A plank on them lies with its middle at z = 0.25, clear of the upper arms.
std::vector<CarryCapsule> cradle(float top, float apart = 0.36f) {
    std::vector<CarryCapsule> body;
    for (int side = -1; side <= 1; side += 2) {
        const float x = float(side) * apart * 0.5f;
        const char* s = side < 0 ? "left" : "right";
        body.push_back({{x, top - 0.038f, 0.0f}, {x, top - 0.038f, 0.24f}, 0.038f, true, std::string(s) + " forearm"});
        body.push_back({{x, top - 0.02f, 0.27f}, {x, top - 0.02f, 0.32f}, 0.02f, true, std::string(s) + " palm"});
        body.push_back({{x, top + 0.25f, -0.1f}, {x, top - 0.038f, -0.03f}, 0.048f, false, std::string(s) + " upper arm"});
    }
    return body;
}

glm::mat4 at(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }

TEST(CarryFit, APlankFlushOnForearmsAndPalmsRestsOnFourSpotsAndDoesNotClip) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const auto body = cradle(1.0f);
    const khy::CarryFit fit = khy::fitGrip(plank, at({0.0f, 1.02f, 0.25f}), body); // its underside at 1.0
    EXPECT_LT(fit.deepest, 0.001f);
    EXPECT_EQ(fit.clippedParts, 0u);
    EXPECT_GE(fit.rests.size(), 4u);
    EXPECT_EQ(fit.restParts, 4u) << "both forearms and both palms carry it";
    EXPECT_LT(fit.overhang, 0.001f) << "its weight is between the arms";
    EXPECT_LT(fit.score, 0.5f);
}

TEST(CarryFit, APlankThroughTheForearmsClipsAndScoresWorse) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const auto body = cradle(1.0f);
    const khy::CarryFit flush = khy::fitGrip(plank, at({0.0f, 1.02f, 0.25f}), body);
    const khy::CarryFit sunk = khy::fitGrip(plank, at({0.0f, 0.99f, 0.25f}), body); // 30 mm lower
    EXPECT_NEAR(sunk.deepest, 0.03f, 0.004f) << "30 mm, though no point of a 40 mm plank is deeper than 20";
    EXPECT_EQ(sunk.clippedParts, 4u);
    EXPECT_EQ(sunk.worstPart.find("upper"), std::string::npos);
    EXPECT_TRUE(sunk.rests.empty()) << "arms inside a thing do not carry it";
    EXPECT_GT(sunk.score, flush.score + 30.0f);
}

TEST(CarryFit, APlankHeldAtOneEndHangsOver) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const auto body = cradle(1.0f);
    const khy::CarryFit middle = khy::fitGrip(plank, at({0.0f, 1.02f, 0.25f}), body);
    const khy::CarryFit end = khy::fitGrip(plank, at({0.7f, 1.02f, 0.25f}), body); // its middle 0.7 m to the side
    EXPECT_EQ(end.clippedParts, 0u);
    EXPECT_NEAR(end.overhang, 0.7f - 0.18f, 0.03f) << "from the nearest arm to its middle";
    EXPECT_GT(end.score, middle.score + 5.0f);
}

// The case the old pick got wrong (KD's wall plank): overhead on two palms that cut 6 mm into it was chosen over
// the cradle, because resting spots did not count.
TEST(CarryFit, TheCradleBeatsTwoPalmsThatCutInALittle) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const khy::CarryFit cradled = khy::fitGrip(plank, at({0.0f, 1.02f, 0.25f}), cradle(1.0f));
    std::vector<CarryCapsule> overhead; // arms straight up, a palm under the plank on each side, 6 mm into it
    for (int side = -1; side <= 1; side += 2) {
        const float x = float(side) * 0.2f;
        overhead.push_back({{x, 1.5f, 0.0f}, {x, 1.95f, 0.0f}, 0.038f, false, side < 0 ? "left arm" : "right arm"});
        overhead.push_back({{x, 2.006f - 0.02f, -0.03f}, {x, 2.006f - 0.02f, 0.03f}, 0.02f, true, side < 0 ? "left palm" : "right palm"});
    }
    const khy::CarryFit up = khy::fitGrip(plank, at({0.0f, 2.02f, 0.0f}), overhead);
    EXPECT_NEAR(up.deepest, 0.006f, 0.002f);
    EXPECT_TRUE(up.rests.empty()) << "palms that cut in are not counted as carrying";
    EXPECT_LT(cradled.score, up.score);
    std::printf("[carry fit] plank: cradle score %.1f (clip %.1f mm, %zu spots), overhead 6 mm in score %.1f (clip %.1f mm, %zu spots)\n", double(cradled.score),
                double(cradled.deepest * 1000.0f), cradled.rests.size(), double(up.score), double(up.deepest * 1000.0f), up.rests.size());
    // Overhead with the palms flush under it: two spots, weight between them. Good, but the cradle's four win.
    for (CarryCapsule& c : overhead)
        if (c.mayCarry) { c.a.y -= 0.006f; c.b.y -= 0.006f; }
    const khy::CarryFit flushUp = khy::fitGrip(plank, at({0.0f, 2.02f, 0.0f}), overhead);
    EXPECT_EQ(flushUp.clippedParts, 0u);
    EXPECT_EQ(flushUp.restParts, 2u);
    EXPECT_LT(flushUp.overhang, 0.001f);
    EXPECT_LT(cradled.score, flushUp.score);
    EXPECT_NEAR(flushUp.score, 20.0f, 0.5f) << "two carriers short of four, nothing else wrong";
    EXPECT_LT(flushUp.score, up.score);
}

TEST(CarryFit, AThingNothingIsUnderRestsOnNothing) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const auto body = cradle(1.0f);
    const khy::CarryFit above = khy::fitGrip(plank, at({0.0f, 1.2f, 0.25f}), body); // floats 18 cm above the arms
    EXPECT_TRUE(above.rests.empty());
    EXPECT_GT(above.score, 40.0f);
    // Arms pressing on its top do not carry it either.
    const khy::CarryFit under = khy::fitGrip(plank, at({0.0f, 1.0f - 0.076f - 0.02f, 0.25f}), body);
    EXPECT_TRUE(under.rests.empty());
}

TEST(CarryFit, TheMapWayAgreesWithTheHullWayOnACrate) {
    // A 0.5 m crate: small enough for a map (cells of 9 mm at 64).
    const glm::vec3 half(0.25f);
    std::vector<glm::vec3> points;
    points.reserve(8);
    for (int i = 0; i < 8; ++i) points.push_back({(i & 1) ? half.x : -half.x, (i & 2) ? half.y : -half.y, (i & 4) ? half.z : -half.z});
    const std::vector<uint32_t> indices{0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    const khy::DistanceMap map = khy::DistanceMap::bake(points, indices, 64);
    const std::vector<khy::CarryHull> hull{khy::carryHull(points, indices)};
    ASSERT_EQ(hull[0].faces.size(), 6u);
    const auto body = cradle(1.0f);
    for (float lift : {0.25f, 0.23f, 0.21f}) { // flush, 20 mm in, 40 mm in
        const khy::CarryFit h = khy::fitGrip(hull, at({0.0f, 1.0f + lift, 0.25f}), body);
        const khy::CarryFit m = khy::fitGrip(map, at({0.0f, 1.0f + lift, 0.25f}), body);
        EXPECT_NEAR(m.deepest, h.deepest, 0.004f) << lift;
        EXPECT_EQ(m.clippedParts, h.clippedParts) << lift;
        EXPECT_EQ(m.rests.empty(), h.rests.empty()) << lift;
    }
}

TEST(CarryFit, OneGripCostsLittle) {
    const std::vector<khy::CarryHull> plank{khy::carryBox(kPlankHalf)};
    const auto body = cradle(1.0f);
    const auto t0 = std::chrono::steady_clock::now();
    float sum = 0.0f;
    const int n = 200;
    for (int i = 0; i < n; ++i) sum += khy::fitGrip(plank, at({0.0f, 1.02f + 0.0001f * float(i), 0.25f}), body).score;
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
    std::printf("[carry fit] one grip, 6 capsules, plank: %.1f us (sum %.1f)\n", us, double(sum));
    // The claim is "far below a frame": about 45 us in an optimised build, more room (TimingBudget.h) in an unoptimised one, where
    // GitHub's machine took 2.7 ms (run 50967720503) against the 2 ms this limit was for every build.
    EXPECT_LT(us, khy_test::timingLimitMs(500.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs));
}

} // namespace
