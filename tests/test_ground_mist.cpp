#include "kke/GroundMist.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>

// Ground mist (kke/GroundMist.h): a flat map of mist that parts round
// pushes, flows back, follows the camera and repeats exactly.

namespace {

kke::GroundMistSettings blanket() {
    kke::GroundMistSettings s;
    s.coverage = 1.0f; // mist everywhere, so "less here" always means a push did it
    return s;
}

// A walker crossing the map along +x at 4 m/s for `seconds`.
void walk(kke::GroundMist& mist, float fromX, float seconds) {
    const int frames = static_cast<int>(seconds * 60.0f);
    for (int f = 0; f < frames; ++f) {
        const float x = fromX + 4.0f * static_cast<float>(f) / 60.0f;
        mist.push(glm::vec3(x, 0.9f, 0.0f), 0.6f, glm::vec3(4.0f, 0.0f, 0.0f));
        mist.update(1.0f / 60.0f);
    }
}

} // namespace

TEST(GroundMist, RestsAsItsPattern) {
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    for (int i = 0; i < 120; ++i) mist.update(1.0f / 60.0f);
    EXPECT_EQ(mist.steps(), 120u);
    for (const kke::GroundMist::Cell& c : mist.cells()) {
        EXPECT_GE(c.mist, 0.0f);
        EXPECT_LE(c.mist, 1.0f);
    }
    // Nothing pushed: the mist is its resting pattern (which creeps slowly, hence the tolerance).
    EXPECT_NEAR(mist.mistAt(3.0f, -7.0f), mist.restAt(3.0f, -7.0f), 0.05f);
    EXPECT_GT(mist.mistAt(3.0f, -7.0f), 0.4f);
}

TEST(GroundMist, PartsRoundAWalkerAndClosesAgain) {
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    const float before = mist.mistAt(4.0f, 0.0f);
    walk(mist, -8.0f, 3.0f); // ends at x = 4
    // Where the walker stands there is almost none, a metre and a half to the side clearly less than far away.
    EXPECT_LT(mist.mistAt(4.0f, 0.0f), before * 0.25f);
    EXPECT_LT(mist.mistAt(4.0f, 0.0f), mist.mistAt(4.0f, 1.5f));
    EXPECT_GT(mist.mistAt(4.0f, 12.0f), 0.4f); // 12 m to the side nothing happened
    // The trail behind is still thinner than the mist beside it.
    EXPECT_LT(mist.mistAt(0.0f, 0.0f), mist.mistAt(0.0f, 12.0f));
    // Left alone it grows back.
    const float trail = mist.mistAt(4.0f, 0.0f);
    for (int i = 0; i < 60 * 40; ++i) mist.update(1.0f / 60.0f);
    EXPECT_GT(mist.mistAt(4.0f, 0.0f), trail + 0.3f);
    EXPECT_NEAR(mist.mistAt(4.0f, 0.0f), mist.restAt(4.0f, 0.0f), 0.08f);
}

TEST(GroundMist, ThingsAboveTheMistDoNotPushIt) {
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    const float before = mist.mistAt(0.0f, 0.0f);
    for (int f = 0; f < 60; ++f) {
        mist.push(glm::vec3(0.0f, 6.0f, 0.0f), 0.5f, glm::vec3(3.0f, 0.0f, 0.0f)); // a bird, 6 m up
        mist.update(1.0f / 60.0f);
    }
    EXPECT_NEAR(mist.mistAt(0.0f, 0.0f), before, 0.05f);
}

// pushesLanded(): how many of a frame's pushes touched mist. A game whose pushes are in the wrong
// place (above the mist, as a third-person camera is) reads 0 and can say so.
TEST(GroundMist, CountsThePushesThatReachIt) {
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    mist.update(1.0f / 60.0f);
    EXPECT_EQ(mist.pushesLanded(), 0u); // nothing pushed
    mist.push(glm::vec3(0.0f, 0.9f, 0.0f), 0.6f);    // a walker's hips: in the mist
    mist.push(glm::vec3(3.0f, 4.5f, 6.0f), 0.6f);    // a camera 4.5 m up: over it
    mist.push(glm::vec3(500.0f, 0.9f, 0.0f), 0.6f);  // off the map
    mist.update(1.0f / 60.0f);
    EXPECT_EQ(mist.pushesLanded(), 1u);
    mist.update(1.0f / 60.0f); // pushes last one frame
    EXPECT_EQ(mist.pushesLanded(), 0u);
}

// On a hillside the mist lies on the slope: a walker on the hill parts it, though they are far
// above the mist's flat base height.
TEST(GroundMist, PartsOnAHillside) {
    kke::GroundMist mist(blanket());
    mist.setGround([](float x, float) { return 0.3f * x; }); // a slope: 3 m up at x = 10
    mist.follow(glm::vec3(0.0f));
    const float before = mist.mistAt(10.0f, 0.0f);
    for (int f = 0; f < 90; ++f) {
        mist.push(glm::vec3(10.0f, 3.0f + 0.9f, 0.0f), 0.6f); // hips, 0.9 m over the ground there
        mist.update(1.0f / 60.0f);
    }
    EXPECT_EQ(mist.pushesLanded(), 1u);
    EXPECT_LT(mist.mistAt(10.0f, 0.0f), before * 0.25f);
    // The ground it lies on, as the game gave it (at the middle of the half-metre cell).
    EXPECT_NEAR(mist.groundUnder(10.1f, 0.0f), 0.3f * 10.25f, 1e-4f);
    EXPECT_FLOAT_EQ(mist.groundUnder(900.0f, 0.0f), 0.0f); // off the map: the base height
}

TEST(GroundMist, StaysInTheWorldWhileItFollows) {
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    // A hole at the origin, made by something standing still.
    for (int f = 0; f < 90; ++f) {
        mist.push(glm::vec3(0.0f, 0.5f, 0.0f), 0.8f);
        mist.update(1.0f / 60.0f);
    }
    const float hole = mist.mistAt(0.0f, 0.0f);
    ASSERT_LT(hole, 0.2f);
    // The focus walks 10 m away: the hole is still at the origin, not dragged along.
    mist.follow(glm::vec3(10.0f, 0.0f, 3.0f));
    EXPECT_NEAR(mist.mistAt(0.0f, 0.0f), hole, 1e-4f);
    EXPECT_GT(mist.mistAt(10.0f, 3.0f), 0.4f);
    // Far outside the map there is none to read, and a teleport starts a fresh map.
    EXPECT_FLOAT_EQ(mist.mistAt(500.0f, 0.0f), 0.0f);
    mist.follow(glm::vec3(500.0f, 0.0f, 0.0f));
    EXPECT_GT(mist.mistAt(500.0f, 0.0f), 0.4f);
}

TEST(GroundMist, GroundComesFromTheGame) {
    kke::GroundMist mist;
    mist.setGround([](float x, float) { return x * 0.1f; }); // a slope
    mist.follow(glm::vec3(0.0f));
    const float cell = mist.cellSize();
    const kke::GroundMist::Cell& first = mist.cells().front();
    EXPECT_NEAR(first.ground, (mist.origin().x + cell * 0.5f) * 0.1f, 1e-4f);
    // Cells that come into the map as it moves get their ground too.
    mist.follow(glm::vec3(20.0f, 0.0f, 0.0f));
    const kke::GroundMist::Cell& last = mist.cells()[mist.settings().size - 1];
    EXPECT_NEAR(last.ground, (mist.origin().x + cell * (static_cast<float>(mist.settings().size) - 0.5f)) * 0.1f, 1e-4f);
}

TEST(GroundMist, SamePushesSameMist) {
    // Fixed steps and integer noise: two runs fed the same pushes agree to the bit, whatever the frame times.
    kke::GroundMist a, b;
    a.follow(glm::vec3(0.0f));
    b.follow(glm::vec3(0.0f));
    walk(a, -6.0f, 2.0f);
    for (int f = 0; f < 60; ++f) { // b gets the same pushes in 30 Hz frames
        for (int k = 0; k < 2; ++k) {
            const float x = -6.0f + 4.0f * static_cast<float>(f * 2 + k) / 60.0f;
            b.push(glm::vec3(x, 0.9f, 0.0f), 0.6f, glm::vec3(4.0f, 0.0f, 0.0f));
            b.update(1.0f / 60.0f);
        }
    }
    ASSERT_EQ(a.steps(), b.steps());
    ASSERT_EQ(a.cells().size(), b.cells().size());
    for (size_t i = 0; i < a.cells().size(); ++i) ASSERT_EQ(a.cells()[i].mist, b.cells()[i].mist) << "cell " << i;
}

TEST(GroundMist, AHitchDoesNotStallTheGame) {
    kke::GroundMist mist;
    mist.follow(glm::vec3(0.0f));
    mist.update(5.0f); // a five second hitch
    EXPECT_LE(mist.steps(), 4u);
    mist.update(1.0f / 60.0f);
    EXPECT_LE(mist.steps(), 5u);
}

TEST(GroundMist, CostsFarLessThanAFrame) {
    // Not a benchmark (those are in docs/RENDERING_PRINCIPLES.md "Ground mist"): a guard against a
    // change that makes the step cost a real share of the 16.7 ms frame. Generous for slow CI machines.
    kke::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    const auto start = std::chrono::steady_clock::now();
    walk(mist, -10.0f, 5.0f);
    const double msPerStep = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 300.0;
    EXPECT_LT(msPerStep, 4.0);
}
