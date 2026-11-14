// ENG-F01 instant bounce (kke/ProbeTransfer.h): probes relit in full from what their rays saw
// once. Checked against LightProbeGrid::bake on the same small box scenes test_light_probes.cpp
// uses: an update per bounce gives what a bake with that many bounces gives, lights changing
// show in the next update, and shadows are only traced again for lights that moved.

#include "kke/LightProbes.h"
#include "kke/ProbeTransfer.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

using kke::LightProbeGrid;
using kke::ProbeBakeSettings;
using kke::ProbeHit;
using kke::ProbeScene;
using kke::ProbeTransfer;

namespace {

struct Box {
    glm::vec3 lo, hi, albedo;
};

ProbeHit traceBoxes(const std::vector<Box>& boxes, const glm::vec3& o, const glm::vec3& d, float maxDistance) {
    ProbeHit best;
    best.distance = maxDistance;
    for (const Box& b : boxes) {
        float t0 = 0.0f, t1 = maxDistance;
        int axis = -1;
        bool inside = true;
        for (int a = 0; a < 3; ++a) {
            if (o[a] < b.lo[a] || o[a] > b.hi[a]) inside = false;
            if (std::abs(d[a]) < 1e-8f) {
                if (o[a] < b.lo[a] || o[a] > b.hi[a]) t0 = maxDistance + 1.0f;
                continue;
            }
            float ta = (b.lo[a] - o[a]) / d[a], tb = (b.hi[a] - o[a]) / d[a];
            if (ta > tb) std::swap(ta, tb);
            if (ta > t0) {
                t0 = ta;
                axis = a;
            }
            t1 = std::min(t1, tb);
        }
        if (inside) {
            best = ProbeHit{ true, 0.0f, -d, b.albedo };
            continue;
        }
        if (t0 <= t1 && t0 < best.distance && axis >= 0) {
            best.hit = true;
            best.distance = t0;
            best.normal = glm::vec3(0.0f);
            best.normal[axis] = d[axis] > 0.0f ? -1.0f : 1.0f;
            best.albedo = b.albedo;
        }
    }
    return best;
}

// Counts the rays it traces (so a test can say "no shadow rays this update").
struct Scene {
    std::vector<Box> boxes;
    std::shared_ptr<size_t> rays = std::make_shared<size_t>(0);
    ProbeScene make(glm::vec3 sky, glm::vec3 sun = glm::vec3(0.0f), glm::vec3 toSun = glm::vec3(0, 1, 0)) const {
        ProbeScene s;
        auto b = boxes;
        auto count = rays;
        s.trace = [b, count](const glm::vec3& o, const glm::vec3& d, float m) {
            ++*count;
            return traceBoxes(b, o, d, m);
        };
        s.sky = [sky](const glm::vec3&) { return sky; };
        s.sun = sun;
        s.toSun = glm::normalize(toSun);
        return s;
    }
};

// A room open on one side (+z); the sun reaches the floor through it.
Scene room() {
    return Scene{ {
        { glm::vec3(-6, -1, -6), glm::vec3(6, 0, 6), glm::vec3(0.6f) },
        { glm::vec3(-6, 3, -6), glm::vec3(6, 3.3f, 6), glm::vec3(0.6f) },
        { glm::vec3(-6, 0, -6.3f), glm::vec3(6, 3, -6), glm::vec3(0.6f) },
        { glm::vec3(-6.3f, 0, -6), glm::vec3(-6, 3, 6), glm::vec3(0.8f, 0.2f, 0.2f) }, // a red wall
        { glm::vec3(6, 0, -6), glm::vec3(6.3f, 3, 6), glm::vec3(0.6f) },
    } };
}

ProbeBakeSettings roomSettings(int bounces) {
    ProbeBakeSettings s;
    s.min = glm::vec3(-4, 1, -4);
    s.max = glm::vec3(4, 2, 4);
    s.spacing = 2.0f;
    s.rays = 256;
    s.bounces = bounces;
    return s;
}

// The worst relative difference of two grids' constant terms (green), over every probe.
float worst(const LightProbeGrid& a, const LightProbeGrid& b) {
    float w = 0.0f;
    for (size_t i = 0; i < a.probes().size(); ++i) {
        const float x = a.probes()[i][0].g, y = b.probes()[i][0].g;
        w = std::max(w, std::abs(x - y) / std::max(std::abs(y), 1e-3f));
    }
    return w;
}

} // namespace

// One update per bounce: 1, 2 and 3 updates from a dark grid give what 1, 2 and 3-bounce bakes give.
TEST(ProbeTransfer, EachUpdateAddsTheBounceABakeWould) {
    const Scene r = room();
    const ProbeScene day = r.make(glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    LightProbeGrid grid = LightProbeGrid::layout(roomSettings(1));
    const ProbeTransfer t = ProbeTransfer::build(grid, day, roomSettings(1));
    ASSERT_TRUE(t.matches(grid));
    EXPECT_GT(t.patches(), 50u);
    ProbeTransfer live = t;
    for (int bounces = 1; bounces <= 3; ++bounces) {
        live.update(grid, day);
        const LightProbeGrid baked = LightProbeGrid::bake(day, roomSettings(bounces));
        EXPECT_LT(worst(grid, baked), 0.12f) << bounces << " bounce(s)";
        std::printf("instant vs bake, %d bounce(s): worst probe %.1f%%\n", bounces, 100.0 * double(worst(grid, baked)));
        // The red wall's bounce is there too.
        const glm::vec3 e = grid.irradiance(glm::vec3(-3.5f, 1.5f, 0), glm::vec3(-1, 0, 0)), b = baked.irradiance(glm::vec3(-3.5f, 1.5f, 0), glm::vec3(-1, 0, 0));
        EXPECT_NEAR(e.r / e.g, b.r / b.g, 0.15f * b.r / b.g) << bounces << " bounce(s)";
        EXPECT_NEAR(grid.sunShareAt(glm::vec3(0, 1.5f, 0)), baked.sunShareAt(glm::vec3(0, 1.5f, 0)), 0.08f);
    }
}

// The sun going down shows in the next update (not in a second or two), and the light
// settles on the night's bake once the day's bounce has faded out.
TEST(ProbeTransfer, TheSunGoingDownShowsInTheNextUpdate) {
    const Scene r = room();
    const ProbeScene day = r.make(glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    const ProbeScene night = r.make(glm::vec3(0.02f));
    LightProbeGrid grid = LightProbeGrid::bake(day, roomSettings(3));
    ProbeTransfer t = ProbeTransfer::build(grid, day, roomSettings(3));
    const glm::vec3 at(0, 1.5f, 3), down(0, -1, 0);
    const float lit = grid.irradiance(at, down).g;
    t.update(grid, night);
    EXPECT_LT(grid.irradiance(at, down).g, lit * 0.3f); // the sunlit floor is gone at once
    // The day's bounce fades a bounce an update; after 30 the light is the night's (30 bounces, all there are).
    for (int i = 0; i < 29; ++i) t.update(grid, night);
    const float dark = LightProbeGrid::bake(night, roomSettings(30)).irradiance(at, down).g;
    EXPECT_NEAR(grid.irradiance(at, down).g, dark, dark * 0.15f);
}

// A lamp switched on lights the room in one update, as a bake with it on does; brighter or
// another colour costs no shadow rays, moving it tests its shadows again.
TEST(ProbeTransfer, ALampLightsTheRoomInOneUpdateAndOnlyMovingItTracesRays) {
    const Scene r = room();
    ProbeScene night = r.make(glm::vec3(0.02f));
    LightProbeGrid grid = LightProbeGrid::bake(night, roomSettings(1));
    ProbeTransfer t = ProbeTransfer::build(grid, night, roomSettings(1));
    t.update(grid, night);
    const glm::vec3 at(0, 1.5f, -2), down(0, -1, 0);
    const float before = grid.irradiance(at, down).g;

    ProbeScene lamp = night;
    lamp.lamps.push_back({ glm::vec3(0, 2.5f, -3), glm::vec3(6.0f, 5.0f, 4.0f), 8.0f });
    *r.rays = 0;
    grid = LightProbeGrid::bake(night, roomSettings(1)); // night, then one update with the lamp: its first bounce only
    t.update(grid, lamp);
    EXPECT_GT(t.lastShadowRays(), 0u); // its shadows, once
    const LightProbeGrid baked = LightProbeGrid::bake(lamp, roomSettings(1));
    EXPECT_GT(grid.irradiance(at, down).g, before * 5.0f);
    EXPECT_NEAR(grid.irradiance(at, down).g, baked.irradiance(at, down).g, baked.irradiance(at, down).g * 0.15f);

    lamp.lamps[0].light *= 2.0f; // brighter: no rays
    *r.rays = 0;
    t.update(grid, lamp);
    EXPECT_EQ(t.lastShadowRays(), 0u);
    EXPECT_EQ(*r.rays, 0u);

    lamp.lamps[0].position.x += 1.0f; // moved: its shadows again
    t.update(grid, lamp);
    EXPECT_GT(t.lastShadowRays(), 0u);
}

// A lamp carried about (a torch in a walking hand) moves every frame: a move shorter than
// lampMoveTolerance weighs its light again at the new place without a ray, a longer one traces.
TEST(ProbeTransfer, ASmallLampMoveWeighsAgainWithoutRays) {
    const Scene r = room();
    ProbeScene lamp = r.make(glm::vec3(0.02f));
    lamp.lamps.push_back({ glm::vec3(0, 2.5f, -3), glm::vec3(6.0f, 5.0f, 4.0f), 8.0f, true });
    LightProbeGrid grid = LightProbeGrid::bake(lamp, roomSettings(1));
    kke::ProbeTransferSettings ts;
    ts.lampMoveTolerance = 0.25f;
    ProbeTransfer t = ProbeTransfer::build(grid, lamp, roomSettings(1), ts);
    t.update(grid, lamp);
    EXPECT_GT(t.lastShadowRays(), 0u);
    const glm::vec3 at(0, 1.5f, -2), down(0, -1, 0);
    const float before = grid.irradiance(at, down).g;

    lamp.lamps[0].position.y -= 0.2f; // 20 cm nearer the floor: no rays, a little more light below it
    *r.rays = 0;
    t.update(grid, lamp);
    EXPECT_EQ(t.lastShadowRays(), 0u);
    EXPECT_EQ(*r.rays, 0u);
    EXPECT_GT(grid.irradiance(at, down).g, before);

    // The same place weighed and traced give about the same light (only the shadows may lag).
    kke::ProbeTransferSettings exact;
    exact.lampMoveTolerance = 0.0f;
    LightProbeGrid traced = LightProbeGrid::bake(r.make(glm::vec3(0.02f)), roomSettings(1));
    LightProbeGrid weighed = traced;
    ProbeTransfer te = ProbeTransfer::build(traced, lamp, roomSettings(1), exact);
    te.update(traced, lamp);
    ProbeScene start = lamp;
    start.lamps[0].position.y += 0.2f;
    ProbeTransfer tw = ProbeTransfer::build(weighed, start, roomSettings(1), ts);
    tw.update(weighed, start);
    weighed = LightProbeGrid::bake(r.make(glm::vec3(0.02f)), roomSettings(1));
    tw.update(weighed, lamp);
    EXPECT_NEAR(weighed.irradiance(at, down).g, traced.irradiance(at, down).g, traced.irradiance(at, down).g * 0.02f);

    lamp.lamps[0].position.x += 0.3f; // past the tolerance from where it was traced: its shadows again
    t.update(grid, lamp);
    EXPECT_GT(t.lastShadowRays(), 0u);
}

// The sun turning a little traces nothing; once it has turned past sunTurnDegrees its shadows
// are tested again a slice an update (sunRayBudget), and then it is quiet again.
TEST(ProbeTransfer, TheSunsShadowsAreTestedAgainInSlicesOnlyAfterItTurned) {
    const Scene r = room();
    kke::ProbeTransferSettings ts;
    ts.sunTurnDegrees = 1.0f;
    ts.sunRayBudget = 64;
    glm::vec3 toSun(0.0f, 0.5f, 1.0f);
    ProbeScene day = r.make(glm::vec3(0.5f), glm::vec3(4.0f), toSun);
    LightProbeGrid grid = LightProbeGrid::layout(roomSettings(1));
    ProbeTransfer t = ProbeTransfer::build(grid, day, roomSettings(1), ts);
    t.update(grid, day);
    EXPECT_GT(t.lastShadowRays(), 64u); // the first time: all of them at once
    day.toSun = glm::normalize(glm::vec3(0.005f, 0.5f, 1.0f)); // a quarter of a degree
    t.update(grid, day);
    EXPECT_EQ(t.lastShadowRays(), 0u);
    day.toSun = glm::normalize(glm::vec3(0.1f, 0.5f, 1.0f)); // about five degrees
    int updates = 0;
    do {
        t.update(grid, day);
        EXPECT_LE(t.lastShadowRays(), 64u + 16u); // a slice (a patch's points may run past the budget)
        ++updates;
    } while (t.sunCatchingUp() && updates < 1000);
    EXPECT_FALSE(t.sunCatchingUp());
    EXPECT_GT(updates, 2);
    t.update(grid, day);
    EXPECT_EQ(t.lastShadowRays(), 0u);
}

// A probe inside a solid takes its neighbours' light, as the bake fills it.
TEST(ProbeTransfer, AProbeInsideASolidTakesItsNeighboursLight) {
    const Scene pillar{ { { glm::vec3(-0.5f, -0.5f, -0.5f), glm::vec3(0.5f, 0.5f, 0.5f), glm::vec3(0.5f) } } };
    ProbeBakeSettings s;
    s.min = glm::vec3(-2.0f, 0.0f, 0.0f);
    s.max = glm::vec3(2.0f, 0.0f, 0.0f);
    s.spacing = 2.0f;
    s.rays = 128;
    const ProbeScene scene = pillar.make(glm::vec3(1.0f));
    LightProbeGrid grid = LightProbeGrid::layout(s);
    ProbeTransfer t = ProbeTransfer::build(grid, scene, s);
    t.update(grid, scene);
    EXPECT_GT(grid.at(1, 0, 0)[0].g, 0.0f);
    EXPECT_NEAR(grid.at(1, 0, 0)[0].g, 0.5f * (grid.at(0, 0, 0)[0].g + grid.at(2, 0, 0)[0].g), 1e-4f);
}

// A grid of another layout is left alone.
TEST(ProbeTransfer, AnotherGridIsLeftAlone) {
    const Scene r = room();
    const ProbeScene day = r.make(glm::vec3(0.5f));
    LightProbeGrid grid = LightProbeGrid::layout(roomSettings(1));
    ProbeTransfer t = ProbeTransfer::build(grid, day, roomSettings(1));
    ProbeBakeSettings other = roomSettings(1);
    other.spacing = 1.0f;
    LightProbeGrid g2 = LightProbeGrid::layout(other);
    EXPECT_FALSE(t.matches(g2));
    t.update(g2, day);
    EXPECT_EQ(g2.probes()[0][0], glm::vec3(0.0f));
}

// Task 159: under the test harness the live probes and the instant-bounce build work a fixed
// number of probes a frame (the same light every run). It was 64 a frame whatever the level,
// which in walk_demo (252 probes through 3 million triangles) cost 18.7 ms of every frame:
// harness profiles and videos showed 46 fps where play shows 423. Now it is enough to go
// through the grid once in about 30 frames, 4 to 32 probes.
TEST(ProbeTransfer, AHarnessSliceGoesThroughAnyGridInAboutThirtyFrames) {
    EXPECT_EQ(LightProbeGrid::harnessSlice(252), 9u); // walk_demo: 6 x 3 x 14
    EXPECT_EQ(LightProbeGrid::harnessSlice(1), LightProbeGrid::kHarnessSliceMin);
    EXPECT_EQ(LightProbeGrid::harnessSlice(100000), LightProbeGrid::kHarnessSliceMax);
    for (size_t probes = 1; probes <= 4000; ++probes) {
        const size_t slice = LightProbeGrid::harnessSlice(probes);
        ASSERT_GE(slice, LightProbeGrid::kHarnessSliceMin);
        ASSERT_LE(slice, LightProbeGrid::kHarnessSliceMax);
        const size_t frames = (probes + slice - 1) / slice;
        if (slice < LightProbeGrid::kHarnessSliceMax) {
            ASSERT_LE(frames, LightProbeGrid::kHarnessSweepFrames) << probes << " probes";
        }
    }
}

// The biggest grid a demo bakes (walk_demo's box) builds its instant bounce, a harness slice a
// frame, in at most 30 frames, and ends with what a build in one go gives.
TEST(ProbeTransfer, AHarnessBuildOfTheBiggestDemoGridFinishesWithinThirtyFrames) {
    const Scene r = room();
    const ProbeScene day = r.make(glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    ProbeBakeSettings s;
    s.min = glm::vec3(-7, 0.2f, -47); // demos/walk_demo/scripts/walk.lua probes.bake
    s.max = glm::vec3(7, 6, -14);
    s.spacing = 2.5f;
    s.rays = 32;
    LightProbeGrid grid = LightProbeGrid::layout(s);
    const size_t total = grid.probes().size();
    ASSERT_EQ(total, 252u);
    ProbeTransfer t;
    t.begin(grid, day, s);
    size_t frames = 0;
    while (t.building()) {
        t.buildMore(grid, day, LightProbeGrid::harnessSlice(total));
        ASSERT_LE(++frames, LightProbeGrid::kHarnessSweepFrames);
    }
    EXPECT_EQ(frames, 28u);
    const ProbeTransfer whole = ProbeTransfer::build(grid, day, s);
    EXPECT_EQ(t.patches(), whole.patches());
    EXPECT_EQ(t.links(), whole.links());
}

// Live probes relit a harness slice a frame light the same, bit for bit, every run (the videos
// compare frame for frame), and the whole grid has been relit after kHarnessSweepFrames frames.
TEST(ProbeTransfer, HarnessSlicesOfLiveProbesLightTheSameEveryRun) {
    const Scene r = room();
    const ProbeScene day = r.make(glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    const ProbeScene night = r.make(glm::vec3(0.02f));
    ProbeBakeSettings s = roomSettings(1);
    s.rays = 64;
    const LightProbeGrid baked = LightProbeGrid::bake(day, s);
    const size_t total = baked.probes().size();
    const size_t slice = LightProbeGrid::harnessSlice(total);
    const auto run = [&] {
        LightProbeGrid g = baked;
        size_t next = 0;
        for (size_t frame = 0; frame < LightProbeGrid::kHarnessSweepFrames; ++frame) {
            for (size_t done = 0; done < slice; ++done) { // as the worker does it: a probe at a time
                g.relightRange(night, s, next, 1, 0.5f);
                next = (next + 1) % total;
            }
        }
        return g;
    };
    const LightProbeGrid a = run(), b = run();
    for (size_t i = 0; i < total; ++i) {
        for (size_t k = 0; k < a.probes()[i].size(); ++k) ASSERT_EQ(a.probes()[i][k], b.probes()[i][k]) << "probe " << i;
        EXPECT_LT(a.probes()[i][0].g, baked.probes()[i][0].g) << "probe " << i << " not relit"; // every probe saw the night
    }
}
