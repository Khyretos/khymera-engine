#include "khy/GroundMist.h"
#include "khy/Steps.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

// Ground mist (khy/GroundMist.h): a flat map of mist that parts round
// pushes, flows back, follows the camera and repeats exactly; round 2
// (task 96b): gusts throw it aside, a run leaves more wake than a walk,
// the wind carries it, and seen from above it shows no rings.

namespace {

khy::GroundMistSettings blanket() {
    khy::GroundMistSettings s;
    s.coverage = 1.0f; // mist everywhere, so "less here" always means a push did it
    return s;
}

// A walker crossing the map along +x at 4 m/s for `seconds`.
void walk(khy::GroundMist& mist, float fromX, float seconds) {
    const int frames = static_cast<int>(seconds * 60.0f);
    for (int f = 0; f < frames; ++f) {
        const float x = fromX + 4.0f * static_cast<float>(f) / 60.0f;
        mist.push(glm::vec3(x, 0.9f, 0.0f), 0.6f, glm::vec3(4.0f, 0.0f, 0.0f));
        mist.update(1.0f / 60.0f);
    }
}

} // namespace

TEST(GroundMist, RestsAsItsPattern) {
    khy::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    for (int i = 0; i < 120; ++i) mist.update(1.0f / 60.0f);
    EXPECT_EQ(mist.steps(), 120u);
    // Nothing pushed: no change anywhere, the mist is exactly its resting pattern (which drifts).
    for (const khy::GroundMist::Cell& c : mist.cells()) EXPECT_EQ(c.change, 0.0f);
    EXPECT_FLOAT_EQ(mist.mistAt(3.0f, -7.0f), mist.restAt(3.0f, -7.0f));
    EXPECT_FLOAT_EQ(mist.disturbance(), 0.0f);
    EXPECT_GT(mist.mistAt(3.0f, -7.0f), 0.4f);
}

TEST(GroundMist, PartsRoundAWalkerAndClosesAgain) {
    khy::GroundMist mist(blanket());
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
    khy::GroundMist mist(blanket());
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
    khy::GroundMist mist(blanket());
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
    khy::GroundMist mist(blanket());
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
    khy::GroundMist mist(blanket());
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
    khy::GroundMist mist;
    mist.setGround([](float x, float) { return x * 0.1f; }); // a slope
    mist.follow(glm::vec3(0.0f));
    const float cell = mist.cellSize();
    const khy::GroundMist::Cell& first = mist.cells().front();
    EXPECT_NEAR(first.ground, (mist.origin().x + cell * 0.5f) * 0.1f, 1e-4f);
    // Cells that come into the map as it moves get their ground too.
    mist.follow(glm::vec3(20.0f, 0.0f, 0.0f));
    const khy::GroundMist::Cell& last = mist.cells()[mist.settings().size - 1];
    EXPECT_NEAR(last.ground, (mist.origin().x + cell * (static_cast<float>(mist.settings().size) - 0.5f)) * 0.1f, 1e-4f);
}

TEST(GroundMist, SamePushesSameMist) {
    // Fixed steps and integer noise: two runs fed the same pushes agree to the bit, whatever the frame times.
    khy::GroundMist a, b;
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
    for (size_t i = 0; i < a.cells().size(); ++i) ASSERT_EQ(a.cells()[i].change, b.cells()[i].change) << "cell " << i;
}

TEST(GroundMist, AHitchDoesNotStallTheGame) {
    khy::GroundMist mist;
    mist.follow(glm::vec3(0.0f));
    mist.update(5.0f); // a five second hitch
    EXPECT_LE(mist.steps(), 4u);
    mist.update(1.0f / 60.0f);
    EXPECT_LE(mist.steps(), 5u);
}

TEST(GroundMist, CostsFarLessThanAFrame) {
    // Not a benchmark (those are in docs/RENDERING_PRINCIPLES.md "Ground mist"): a guard against a
    // change that makes the step cost a real share of the 16.7 ms frame. Generous for slow CI machines.
    khy::GroundMist mist(blanket());
    mist.follow(glm::vec3(0.0f));
    const auto start = std::chrono::steady_clock::now();
    walk(mist, -10.0f, 5.0f);
    const double msPerStep = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 300.0;
    EXPECT_LT(msPerStep, 4.0);
}

// ---- Round 2 (task 96b): the mist reacts. ----

namespace {

khy::GroundMistSettings still() {
    khy::GroundMistSettings s = blanket();
    s.drift = 0.0f;      // no creep and no rolling: only what the test does moves the mist
    s.turbulence = 0.0f;
    return s;
}

void run(khy::GroundMist& mist, float seconds) {
    for (int f = 0; f < static_cast<int>(seconds * 60.0f); ++f) mist.update(1.0f / 60.0f);
}

// A mover crossing along +x at `speed` for `seconds`, starting at x0 on the line z.
void cross(khy::GroundMist& mist, float x0, float z, float speed, float seconds) {
    for (int f = 0; f < static_cast<int>(seconds * 60.0f); ++f) {
        mist.push(glm::vec3(x0 + speed * static_cast<float>(f) / 60.0f, 0.9f, z), 0.45f, glm::vec3(speed, 0.0f, 0.0f));
        mist.update(1.0f / 60.0f);
    }
}

} // namespace

// An axe swing along +z: the mist ahead of it is thrown away from the swing and piles into a bank
// further on; behind the swing nothing happens; left alone it all rolls back.
TEST(GroundMist, AGustThrowsTheMistAsideAndItRollsBack) {
    khy::GroundMist mist(still());
    mist.follow(glm::vec3(0.0f));
    const float rest = mist.restAt(0.0f, 2.0f);
    mist.gust(glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 9.0f, 4.5f, 0.55f);
    // Heavy mist (task 96d, the default) takes a moment to get going: look a second after the swing
    // (round 2's quick mist was cleared as far by half a second).
    run(mist, 1.0f);
    // Ahead, close in: cleared. Further ahead: more than at rest (a bank). Behind: still at rest.
    EXPECT_LT(mist.mistAt(0.0f, 1.5f), rest * 0.65f);
    float bank = 0.0f;
    for (const float z : khy::steps<float>(3.0f, 7.0f, 0.25f)) bank = std::max(bank, mist.mistAt(0.0f, z) - mist.restAt(0.0f, z));
    EXPECT_GT(bank, 0.15f) << "no bank of thrown mist ahead of the swing";
    EXPECT_NEAR(mist.mistAt(0.0f, -3.0f), mist.restAt(0.0f, -3.0f), 0.08f);
    // The air moves the way of the swing.
    EXPECT_GT(mist.stirAt(0.0f, 2.0f).y, 0.5f);
    // A gust from above the mist (a bird's wingbeat 6 m up) moves nothing.
    khy::GroundMist calm(still());
    calm.follow(glm::vec3(0.0f));
    calm.gust(glm::vec3(0.0f, 6.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 9.0f, 4.5f);
    run(calm, 0.5f);
    EXPECT_FLOAT_EQ(calm.disturbance(), 0.0f);
    // It rolls back: after 30 s the mist where the swing cleared it is nearly back at rest.
    const float moved = mist.disturbance();
    run(mist, 30.0f);
    EXPECT_NEAR(mist.mistAt(0.0f, 1.5f), mist.restAt(0.0f, 1.5f), 0.1f);
    EXPECT_LT(mist.disturbance(), moved * 0.1f);
}

// A blast throws the mist out all ways: cleared in the middle, a ring bank round it.
TEST(GroundMist, ABlastClearsAllWaysOut) {
    khy::GroundMist mist(still());
    mist.follow(glm::vec3(0.0f));
    mist.gust(glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.0f), 12.0f, 6.0f);
    run(mist, 0.4f);
    EXPECT_LT(mist.mistAt(0.0f, 0.0f), mist.restAt(0.0f, 0.0f) * 0.5f);
    for (const glm::vec2 d : { glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1) }) {
        const glm::vec2 v = mist.stirAt(d.x * 2.5f, d.y * 2.5f);
        EXPECT_GT(glm::dot(v, d), 0.5f) << "the air at " << d.x << ", " << d.y << " is not moving outwards";
    }
}

// Same time in the mist: a run (5 m/s) moves far more mist than a slow walk (1.4 m/s), and leaves a
// longer wake behind it.
TEST(GroundMist, ARunLeavesMoreWakeThanASlowWalk) {
    khy::GroundMist walker(still()), runner(still());
    walker.follow(glm::vec3(0.0f));
    runner.follow(glm::vec3(0.0f));
    cross(walker, -12.0f, 0.0f, 1.4f, 3.0f);
    cross(runner, -12.0f, 0.0f, 5.0f, 3.0f);
    EXPECT_GT(runner.disturbance(), walker.disturbance() * 2.0f);
    // Two metres behind where each one is now: the runner's wake is still open and stirring.
    const float walkerAt = -12.0f + 1.4f * 3.0f, runnerAt = -12.0f + 5.0f * 3.0f;
    const float walkWake = walker.restAt(walkerAt - 4.0f, 0.0f) - walker.mistAt(walkerAt - 4.0f, 0.0f);
    const float runWake = runner.restAt(runnerAt - 4.0f, 0.0f) - runner.mistAt(runnerAt - 4.0f, 0.0f);
    EXPECT_GT(runWake, walkWake + 0.1f);
    EXPECT_GT(glm::length(runner.stirAt(runnerAt - 3.0f, 0.0f)), glm::length(walker.stirAt(walkerAt - 3.0f, 0.0f)));
    // Wake 0: movers only make room for their own body.
    khy::GroundMistSettings calm = still();
    calm.wake = 0.0f;
    khy::GroundMist quiet(calm);
    quiet.follow(glm::vec3(0.0f));
    cross(quiet, -12.0f, 0.0f, 5.0f, 3.0f);
    EXPECT_LT(quiet.disturbance(), runner.disturbance() * 0.6f);
}

// The wind carries the whole layer: the resting pattern and anything stirred in it move downwind.
TEST(GroundMist, TheWindCarriesIt) {
    khy::GroundMistSettings s = still();
    s.coverage = 0.6f; // patches, so a shift shows
    khy::GroundMist mist(s);
    mist.setWind(glm::vec2(4.0f, 0.0f));
    mist.follow(glm::vec3(0.0f));
    const glm::vec2 v = mist.driftVelocity();
    EXPECT_NEAR(v.x, 4.0f * s.windResponse, 1e-5f);
    float before[9];
    for (int i = 0; i < 9; ++i) before[i] = mist.restAt(static_cast<float>(i) * 2.0f - 8.0f, 5.0f);
    run(mist, 2.0f);
    // The pattern 2 s later is the old one moved 2 * v.x metres along +x.
    const float moved = 2.0f * v.x;
    EXPECT_NEAR(mist.driftOffset().x, moved, 0.02f);
    for (int i = 0; i < 9; ++i) EXPECT_NEAR(mist.restAt(static_cast<float>(i) * 2.0f - 8.0f + moved, 5.0f), before[i], 0.02f);

    // A hole made in a blanket goes with the wind: a second later its deepest point is downwind.
    khy::GroundMist holed(still());
    holed.setWind(glm::vec2(4.0f, 0.0f));
    holed.follow(glm::vec3(0.0f));
    for (int f = 0; f < 30; ++f) {
        holed.push(glm::vec3(0.0f, 0.5f, 0.0f), 0.8f);
        holed.update(1.0f / 60.0f);
    }
    auto deepest = [&] {
        float depth = 0.0f, where = -100.0f;
        for (const float x : khy::steps<float>(-4.0f, 8.0f, 0.1f))
            if (const float d = holed.mistAt(x, 0.0f) - holed.restAt(x, 0.0f); d < depth) {
                depth = d;
                where = x;
            }
        return glm::vec2(where, depth);
    };
    const glm::vec2 start = deepest();
    ASSERT_LT(start.y, -0.3f);
    run(holed, 1.0f);
    const glm::vec2 later = deepest();
    EXPECT_LT(later.y, -0.15f) << "the hole is gone";
    EXPECT_NEAR(later.x - start.x, v.x, 0.6f) << "the hole should have drifted with the wind";

    // With rolling on, the layer changes shape as it drifts (it is never a picture sliding by).
    khy::GroundMistSettings r = blanket();
    r.coverage = 0.6f;
    khy::GroundMist rolling(r);
    rolling.follow(glm::vec3(0.0f));
    const float a = rolling.restAt(3.0f, 3.0f);
    run(rolling, 4.0f);
    EXPECT_GT(std::abs(rolling.restAt(3.0f + rolling.driftOffset().x, 3.0f + rolling.driftOffset().y) - a), 1e-3f);
}

// Seen from above, the ground under the mist must show no rings round the camera. The mist used to
// be drawn in the fog grid, whose depth slices cut the thin layer: how much of it lay in front of the
// ground jumped each time the ground crossed into the next slice. Measured here as the largest error
// against an exact integral (2000 steps) over a top-down view of a flat layer; a copy of the old
// grid lookup shows the measure catches the rings.
TEST(GroundMist, FromAboveTheGroundShowsNoRings) {
    khy::GroundMistSettings s = still();
    s.coverage = 1.0f;
    s.patchSize = 400.0f; // one even blanket: anything that varies over the picture is the drawing's
    khy::GroundMist mist(s);
    mist.follow(glm::vec3(0.0f));
    const glm::vec3 eye(0.0f, 7.7f, 4.2f); // where task 96's from-above shot had it: 7.5 m back, 56 degrees down
    // The old way: 96 exponential slices from 0.5 to 96 m, each holding the layer's exact average over
    // its stretch of the ray (counting under the ground as full), read at the ground's distance with the
    // texture's linear blend between the cumulative values at the slices' far edges.
    auto gridThrough = [&](const glm::vec3& rd, float dist) {
        const float nearD = 0.5f, farD = 96.0f, slices = 96.0f;
        auto edge = [&](float k) { return nearD * std::pow(farD / nearD, k / slices); };
        const float sCont = slices * std::log(dist / nearD) / std::log(farD / nearD);
        double depth = 0.0, before = 0.0;
        const int last = static_cast<int>(std::floor(sCont - 0.5f)) + 1;
        std::vector<double> cumulative;
        for (int k = 0; k <= last + 1; ++k) {
            const float d0 = edge(static_cast<float>(k)), d1 = edge(static_cast<float>(k + 1));
            const glm::vec3 p0 = eye + rd * d0, p1 = eye + rd * d1;
            const glm::vec2 m = mist.drawnAt((p0.x + p1.x) * 0.5f, (p0.z + p1.z) * 0.5f);
            const float top = s.thickness * m.x;
            float h0 = std::min(p0.y, p1.y) - m.y, h1 = std::max(p0.y, p1.y) - m.y;
            const float span = std::max(h1 - h0, 0.1f);
            h0 = (h0 + h1 - span) * 0.5f;
            h1 = h0 + span;
            float sigma = 0.0f;
            if (h0 < top && h1 > -2.0f) {
                const float under = std::max(std::min(h1, 0.0f) - std::max(h0, -2.0f), 0.0f);
                const float sa = 1.0f - std::clamp(h0, 0.0f, top) / top, sb = 1.0f - std::clamp(h1, 0.0f, top) / top;
                const float inside = top * ((sa * sa * sa - 0.5f * sa * sa * sa * sa) - (sb * sb * sb - 0.5f * sb * sb * sb * sb));
                sigma = s.density * m.x * (under + inside) / span;
            }
            depth += static_cast<double>(sigma) * (double(d1 - d0));
            cumulative.push_back(depth);
        }
        // Texel k holds the total to slice k's far edge; the lookup sits at slice coordinate sCont - 1.
        const float u = std::clamp(sCont - 1.0f, 0.0f, static_cast<float>(cumulative.size() - 1));
        const int k0 = static_cast<int>(u);
        const int k1 = std::min(k0 + 1, static_cast<int>(cumulative.size()) - 1);
        before = cumulative[static_cast<size_t>(k0)] + (cumulative[static_cast<size_t>(k1)] - cumulative[static_cast<size_t>(k0)]) * (double(u - static_cast<float>(k0)));
        return static_cast<float>(std::exp(-before));
    };
    float worstNow = 0.0f, worstGrid = 0.0f;
    for (const float gz : khy::steps<float>(-30.0f, 30.0f, 0.37f))
        for (const float gx : khy::steps<float>(-30.0f, 30.0f, 0.37f)) {
            const glm::vec3 ground(gx, 0.0f, gz);
            const glm::vec3 d = ground - eye;
            const float dist = glm::length(d);
            const glm::vec3 rd = d / dist;
            const float exact = mist.seeThrough(eye, rd, dist, 1.0f, 2000);
            worstNow = std::max(worstNow, std::abs(mist.seeThrough(eye, rd, dist) - exact));
            worstGrid = std::max(worstGrid, std::abs(gridThrough(rd, dist) - exact));
        }
    // The old way is off by up to ~2% in rings round the camera (visible on a pale layer); the new
    // one by a few tenths of a percent, smoothly, nowhere in rings.
    EXPECT_LT(worstNow, 0.004f) << "the per-pixel mist is off the exact integral";
    EXPECT_GT(worstGrid, 0.01f) << "the old grid lookup should show its rings here (else the measure would catch nothing)";
    EXPECT_LT(worstNow, worstGrid * 0.35f);
}

// Task 96c: the GPU works the drawn mist out once a frame on a finer grid (ground_mist_bake.comp,
// khy::GroundMist::drawnCell) and each pixel's steps read it. That grid must keep the pattern's
// detail: against the mist itself (mistAt: the pattern worked out exactly, plus the change), the
// drawn mist is off by little anywhere, while it rolls in the wind and after a run and a swing
// (measured 2026-11-14: at most 0.062 where a trail's edge meets the pattern's clamp, 0.0006 on
// average; one drawn cell per map cell would be 0.26 off).
TEST(GroundMist, TheDrawnGridKeepsThePatternsDetail) {
    khy::GroundMist mist; // the engine's own numbers: coverage 0.75, 9 m patches, rolling on
    mist.follow(glm::vec3(0.0f));
    mist.setWind(glm::vec2(3.0f, 1.0f));
    walk(mist, -10.0f, 2.0f);
    mist.gust(glm::vec3(0.0f, 0.9f, 0.0f), glm::vec3(1.0f, 0.0f, 0.3f), 9.0f, 5.0f, 0.5f);
    run(mist, 0.5f);
    ASSERT_GT(mist.disturbance(), 1.0f);
    float worst = 0.0f, sum = 0.0f, worstCoarse = 0.0f;
    int count = 0;
    khy::GroundMistSettings coarse = mist.settings();
    coarse.drawDetail = 1; // one drawn cell per map cell: the measure must see the difference
    khy::GroundMist coarseMist(coarse);
    coarseMist.follow(glm::vec3(0.0f));
    coarseMist.setWind(glm::vec2(3.0f, 1.0f));
    walk(coarseMist, -10.0f, 2.0f);
    coarseMist.gust(glm::vec3(0.0f, 0.9f, 0.0f), glm::vec3(1.0f, 0.0f, 0.3f), 9.0f, 5.0f, 0.5f);
    run(coarseMist, 0.5f);
    for (const float z : khy::steps<float>(-20.0f, 20.0f, 0.173f))
        for (const float x : khy::steps<float>(-20.0f, 20.0f, 0.173f)) {
            const float d = std::abs(mist.drawnAt(x, z).x - mist.mistAt(x, z));
            worst = std::max(worst, d);
            sum += d;
            ++count;
            worstCoarse = std::max(worstCoarse, std::abs(coarseMist.drawnAt(x, z).x - coarseMist.mistAt(x, z)));
        }
    EXPECT_LT(worst, 0.08f) << "the drawn grid loses the pattern's detail";
    EXPECT_LT(sum / static_cast<float>(count), 0.002f);
    EXPECT_GT(worstCoarse, worst * 1.5f) << "a coarser grid should be further off (else the measure would catch nothing)";
    // The ground comes through as the map has it.
    EXPECT_NEAR(mist.drawnAt(3.1f, -2.7f).y, mist.groundUnder(3.1f, -2.7f), 1e-4f);
}

// The drawSteps setting trades detail for GPU time: against a fine exact sum, 8 steps (the default)
// stay close from behind the player and from above, and fewer steps are further off. (Task 96c
// also tried fewer steps for rays that cover little ground; from above that was 10 times further
// off than 8 even steps, because the mist lies in the bottom of the slab, so it was dropped.)
TEST(GroundMist, FewerStepsCostDetail) {
    khy::GroundMist mist;
    mist.follow(glm::vec3(0.0f));
    mist.setWind(glm::vec2(2.0f, 0.0f));
    walk(mist, -10.0f, 2.0f);
    auto worstFor = [&](const glm::vec3& eye, int steps) {
        float worst = 0.0f;
        for (const float gz : khy::steps<float>(-24.0f, 24.0f, 0.61f))
            for (const float gx : khy::steps<float>(-24.0f, 24.0f, 0.61f)) {
                const glm::vec3 d = glm::vec3(gx, 0.0f, gz) - eye;
                const float dist = glm::length(d);
                const glm::vec3 rd = d / dist;
                worst = std::max(worst, std::abs(mist.seeThrough(eye, rd, dist, 1.0f, steps) - mist.seeThrough(eye, rd, dist, 1.0f, 400)));
            }
        return worst;
    };
    for (const glm::vec3& eye : { glm::vec3(0.0f, 2.2f, 4.0f), glm::vec3(0.0f, 14.0f, 1.0f) }) {
        const float four = worstFor(eye, 4), six = worstFor(eye, 6), eight = worstFor(eye, 8);
        // Measured 2026-11-14: behind the player 4 / 6 / 8 steps are off by 0.29 / 0.21 / 0.080 at the
        // worst pixel (the run's trail seen along a long ray), from above 0.043 / 0.015 / 0.0066.
        EXPECT_LT(eight, 0.1f);
        EXPECT_GT(six, eight);
        EXPECT_GT(four, six);
    }
    EXPECT_FLOAT_EQ(mist.seeThrough(glm::vec3(0.0f, 2.2f, 4.0f), glm::normalize(glm::vec3(1.0f, -0.2f, -1.0f)), 9.0f),
                    mist.seeThrough(glm::vec3(0.0f, 2.2f, 4.0f), glm::normalize(glm::vec3(1.0f, -0.2f, -1.0f)), 9.0f, 1.0f, 8));
}

// The drawing numbers are tunable and kept in range (the Lua mist.set fields steps and detail).
TEST(GroundMist, TheDrawingNumbersAreTunable) {
    khy::GroundMistSettings s;
    s.drawSteps = 4;
    s.drawDetail = 1;
    khy::GroundMist mist(s);
    EXPECT_EQ(mist.drawnSize(), 128u);
    s.drawSteps = 99;
    s.drawDetail = 9;
    mist.configure(s);
    EXPECT_EQ(mist.settings().drawSteps, 16);
    EXPECT_EQ(mist.drawnSize(), 512u);
    s.drawSteps = 0;
    mist.configure(s);
    EXPECT_EQ(mist.settings().drawSteps, 1);
}

// ---- Task 96d: heavier, like mist pushed by the wind, not like water. ----

namespace {

// What one axe swing (along +z) does over 12 s, the measure of "heavy" (the same numbers as the demo's
// shot 3 log): how fast the mist ahead moves at most and how long after the swing, how long the bank
// it throws stays up, and whether the air ever runs back the other way (a liquid's slosh).
struct SwingResponse {
    float fastest = 0.0f, fastestAt = 0.0f; // m/s, seconds after the swing
    float bank = 0.0f, bankHalfLife = 0.0f; // most extra mist ahead, seconds from its top until half of it is gone
    float sloshBack = 0.0f;                 // the most the air ran back against the swing / the most it ran along it
    float moved = 0.0f;                     // most mist off its rest
};

SwingResponse swing(float heaviness) {
    khy::GroundMistSettings s = still();
    s.heaviness = heaviness;
    khy::GroundMist mist(s);
    mist.follow(glm::vec3(0.0f));
    mist.gust(glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 9.0f, 4.5f, 0.55f);
    SwingResponse r;
    std::vector<float> bank;
    float along = 0.0f, back = 0.0f;
    for (int f = 1; f <= 60 * 12; ++f) {
        mist.update(1.0f / 60.0f);
        if (const float v = mist.fastestStir(); v > r.fastest) {
            r.fastest = v;
            r.fastestAt = static_cast<float>(f) / 60.0f;
        }
        along = std::max(along, mist.totalStir().y);
        back = std::max(back, -mist.totalStir().y);
        r.moved = std::max(r.moved, mist.disturbance());
        float b = 0.0f;
        for (const float z : khy::steps<float>(2.5f, 8.0f, 0.25f)) b = std::max(b, mist.mistAt(0.0f, z) - mist.restAt(0.0f, z));
        bank.push_back(b);
    }
    size_t top = 0;
    for (size_t i = 0; i < bank.size(); ++i)
        if (bank[i] > bank[top]) top = i;
    r.bank = bank[top];
    for (size_t i = top; i < bank.size(); ++i)
        if (bank[i] < r.bank * 0.5f) {
            r.bankHalfLife = static_cast<float>(i - top) / 60.0f;
            break;
        }
    r.sloshBack = along > 0.0f ? back / along : 0.0f;
    return r;
}

} // namespace

// Kees (2026-11-14): the 96b mist "feels more like water". Heavy mist takes a moment to get going,
// moves slower, holds its bank longer and never sloshes back; it is still clearly thrown by the swing.
TEST(GroundMist, HeavyMistGetsGoingSlowerAndHoldsItsBank) {
    const SwingResponse liquid = swing(0.0f), mist = swing(1.0f), heavier = swing(2.0f);
    std::printf("[ heavy    ] heaviness 0: fastest %.2f m/s after %.2f s, bank %.2f half gone after %.2f s, slosh back %.2f, moved %.0f\n",
                static_cast<double>(liquid.fastest), static_cast<double>(liquid.fastestAt), static_cast<double>(liquid.bank),
                static_cast<double>(liquid.bankHalfLife), static_cast<double>(liquid.sloshBack), static_cast<double>(liquid.moved));
    std::printf("[ heavy    ] heaviness 1: fastest %.2f m/s after %.2f s, bank %.2f half gone after %.2f s, slosh back %.2f, moved %.0f\n",
                static_cast<double>(mist.fastest), static_cast<double>(mist.fastestAt), static_cast<double>(mist.bank),
                static_cast<double>(mist.bankHalfLife), static_cast<double>(mist.sloshBack), static_cast<double>(mist.moved));
    // Slower to get going (round 2 hit its fastest in the swing's first step) and slower at most.
    EXPECT_LE(liquid.fastestAt, 0.05f);
    EXPECT_GT(mist.fastestAt, 0.2f);
    EXPECT_GT(heavier.fastestAt, mist.fastestAt);
    EXPECT_LT(mist.fastest, liquid.fastest * 0.7f);
    EXPECT_LT(heavier.fastest, mist.fastest);
    // The thrown bank stands longer: it creeps back instead of running back.
    EXPECT_GT(mist.bankHalfLife, liquid.bankHalfLife * 1.5f);
    EXPECT_LT(mist.sloshBack, 0.02f);
    // Still clearly thrown: at least two thirds of round 2's mist moved, and a real bank.
    EXPECT_GT(mist.moved, liquid.moved * 0.66f);
    EXPECT_GT(mist.bank, 0.3f);
}

// Heaviness 0 is round 2's mist, exactly: the same swing and walk give the same cells.
TEST(GroundMist, HeavinessZeroIsTheQuickMist) {
    khy::GroundMistSettings s = still();
    s.heaviness = 0.0f;
    khy::GroundMist a(s), b(s);
    a.follow(glm::vec3(0.0f));
    b.follow(glm::vec3(0.0f));
    a.gust(glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 9.0f, 4.5f, 0.55f);
    b.gust(glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 9.0f, 4.5f, 0.55f);
    a.update(1.0f / 60.0f);
    b.update(1.0f / 60.0f);
    // The whole gust lands in the first step: the air is at its fastest at once.
    EXPECT_GT(a.fastestStir(), 6.0f);
    run(a, 1.0f);
    run(b, 1.0f);
    for (size_t i = 0; i < a.cells().size(); ++i) ASSERT_EQ(a.cells()[i].change, b.cells()[i].change);
}

// A change of wind is felt over a moment by heavy mist, at once by heaviness 0.
TEST(GroundMist, HeavyMistFeelsAWindChangeOverAMoment) {
    khy::GroundMistSettings s = still();
    khy::GroundMist heavy(s);
    s.heaviness = 0.0f;
    khy::GroundMist quick(s);
    for (khy::GroundMist* m : { &heavy, &quick }) {
        m->follow(glm::vec3(0.0f));
        m->update(1.0f / 60.0f);
        m->setWind(glm::vec2(6.0f, 0.0f));
        run(*m, 0.25f);
    }
    EXPECT_NEAR(quick.windFelt().x, 6.0f, 1e-4f);
    EXPECT_GT(heavy.windFelt().x, 1.0f);
    EXPECT_LT(heavy.windFelt().x, 4.0f);
    run(heavy, 4.0f);
    EXPECT_NEAR(heavy.windFelt().x, 6.0f, 0.05f);
}
