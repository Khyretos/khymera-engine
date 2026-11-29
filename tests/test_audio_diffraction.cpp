// ENG-F41: sound bending round edges (khy/AudioDiffraction.h): Maekawa's
// numbers, and the way round a box between the listener and a sound.

#include "khy/AudioDiffraction.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

// Segment against an axis-aligned box: the first point inside it.
bool segmentHitsBox(const glm::vec3& a, const glm::vec3& b, const glm::vec3& lo, const glm::vec3& hi, glm::vec3& hit) {
    const glm::vec3 d = b - a;
    float t0 = 0.0f, t1 = 1.0f;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-9f) {
            if (a[i] < lo[i] || a[i] > hi[i]) return false;
            continue;
        }
        float ta = (lo[i] - a[i]) / d[i], tb = (hi[i] - a[i]) / d[i];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    hit = a + d * t0;
    return true;
}

} // namespace

TEST(AudioDiffraction, MaekawaAtTheShadowLineAndBeyond) {
    EXPECT_NEAR(khy::maekawaLossDb(0.0f, 500.0f), 10.0f * std::log10(3.0f), 1e-4f); // ~4.8 dB right at the edge
    EXPECT_NEAR(khy::maekawaLossDb(0.343f, 500.0f), 10.0f * std::log10(3.0f + 20.0f), 1e-3f); // N = 1
    EXPECT_GT(khy::maekawaLossDb(0.5f, 4000.0f), khy::maekawaLossDb(0.5f, 250.0f)); // highs lose more
    EXPECT_FLOAT_EQ(khy::maekawaLossDb(100.0f, 8000.0f), 24.0f); // capped
    EXPECT_GT(khy::diffractionTransmission(0.05f), khy::diffractionTransmission(1.0f));
}

TEST(AudioDiffraction, ThePillarIsHeardRoundItsNearestSide) {
    // A 1 m wide, 4 m tall pillar between the listener and the sound, a
    // little to the listener's right: the way round its left side is shorter.
    const glm::vec3 lo(-0.3f, 0.0f, -0.5f), hi(0.7f, 4.0f, 0.5f);
    const auto blocked = [&](const glm::vec3& a, const glm::vec3& b, glm::vec3& hit) { return segmentHitsBox(a, b, lo, hi, hit); };
    const glm::vec3 listener(0.0f, 1.6f, -5.0f), source(0.0f, 1.6f, 5.0f);
    const khy::DiffractionPath p = khy::findDiffractionEdge(listener, source, blocked);
    ASSERT_TRUE(p.found);
    EXPECT_LT(p.via.x, lo.x); // round the near (left, -x) side
    EXPECT_GT(p.pathLength, 10.0f);
    EXPECT_LT(p.pathLength, 10.3f);
    EXPECT_GT(p.transmission, 0.1f);
    EXPECT_LT(p.transmission, 0.6f);
    glm::vec3 ignored;
    EXPECT_FALSE(blocked(listener, p.via, ignored));
    EXPECT_FALSE(blocked(p.via, source, ignored));
}

TEST(AudioDiffraction, NothingInTheWayNothingToBend) {
    const auto clear = [](const glm::vec3&, const glm::vec3&, glm::vec3&) { return false; };
    EXPECT_FALSE(khy::findDiffractionEdge(glm::vec3(0.0f), glm::vec3(0, 0, 10), clear).found);
}

TEST(AudioDiffraction, AWideWallHasNoWayRoundNearby) {
    // 40 m wide and 10 m tall: nothing within 4 m of the hit gets round.
    const glm::vec3 lo(-20.0f, 0.0f, -0.2f), hi(20.0f, 10.0f, 0.2f);
    const auto blocked = [&](const glm::vec3& a, const glm::vec3& b, glm::vec3& hit) { return segmentHitsBox(a, b, lo, hi, hit); };
    EXPECT_FALSE(khy::findDiffractionEdge(glm::vec3(0, 1.6f, -5), glm::vec3(0, 1.6f, 5), blocked).found);
}

TEST(AudioDiffraction, ALowWallIsHeardOverTheTop) {
    // Wide, but only 1 m tall, the ears and the sound at 1.6 m: over it.
    const glm::vec3 lo(-20.0f, 0.0f, -0.2f), hi(20.0f, 1.0f, 0.2f);
    const auto blocked = [&](const glm::vec3& a, const glm::vec3& b, glm::vec3& hit) { return segmentHitsBox(a, b, lo, hi, hit); };
    const khy::DiffractionPath p = khy::findDiffractionEdge(glm::vec3(0, 0.8f, -3), glm::vec3(0, 0.8f, 3), blocked);
    ASSERT_TRUE(p.found);
    EXPECT_GT(p.via.y, hi.y);
}
