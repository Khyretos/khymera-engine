// ENG-F15: light probes baked by tracing rays (kke/LightProbes.h), on small
// analytic scenes: open sky, a floor, a roof, a sunlit red wall, a probe
// inside a solid.

#include "kke/LightProbes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using kke::LightProbeGrid;
using kke::ProbeBakeSettings;
using kke::ProbeHit;
using kke::ProbeScene;

namespace {

// Axis-aligned boxes, each with an albedo; the closest hit of a ray.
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

ProbeScene sceneOf(const std::vector<Box>& boxes, glm::vec3 sky, glm::vec3 sun = glm::vec3(0.0f), glm::vec3 toSun = glm::vec3(0, 1, 0)) {
    ProbeScene s;
    s.trace = [boxes](const glm::vec3& o, const glm::vec3& d, float m) { return traceBoxes(boxes, o, d, m); };
    s.sky = [sky](const glm::vec3&) { return sky; };
    s.sun = sun;
    s.toSun = glm::normalize(toSun);
    return s;
}

ProbeBakeSettings one(const glm::vec3& at) {
    ProbeBakeSettings s;
    s.min = s.max = at;
    s.rays = 1024;
    return s;
}

} // namespace

TEST(LightProbes, OpenSkyGivesTheSkyFromEveryDirection) {
    const LightProbeGrid g = LightProbeGrid::bake(sceneOf({}, glm::vec3(0.4f, 0.6f, 1.0f)), one(glm::vec3(0.0f)));
    ASSERT_EQ(g.dims(), glm::ivec3(1));
    for (const glm::vec3 n : { glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(1, 0, 0) }) {
        const glm::vec3 e = g.irradiance(glm::vec3(0.0f), n);
        EXPECT_NEAR(e.r, 0.4f, 0.01f);
        EXPECT_NEAR(e.b, 1.0f, 0.02f);
    }
}

TEST(LightProbes, AFloorReflectsLessThanTheSkyGives) {
    const std::vector<Box> floor = { { glm::vec3(-500, -1, -500), glm::vec3(500, 0, 500), glm::vec3(0.5f) } };
    const LightProbeGrid g = LightProbeGrid::bake(sceneOf(floor, glm::vec3(1.0f)), one(glm::vec3(0, 1, 0)));
    const float up = g.irradiance(glm::vec3(0, 1, 0), glm::vec3(0, 1, 0)).g;
    const float down = g.irradiance(glm::vec3(0, 1, 0), glm::vec3(0, -1, 0)).g;
    EXPECT_GT(up, 0.8f);
    EXPECT_LT(down, 0.7f);
    EXPECT_GT(down, 0.35f); // the floor's bounce (albedo 0.5 of what reaches it), plus the sky seen sideways
    EXPECT_GT(up, down);
}

TEST(LightProbes, ARoofTakesMostOfTheSkyAway) {
    std::vector<Box> boxes = { { glm::vec3(-500, -1, -500), glm::vec3(500, 0, 500), glm::vec3(0.4f) } };
    const ProbeScene open = sceneOf(boxes, glm::vec3(1.0f));
    boxes.push_back({ glm::vec3(-50, 3, -50), glm::vec3(50, 3.2f, 50), glm::vec3(0.4f) });
    const ProbeScene roofed = sceneOf(boxes, glm::vec3(1.0f));
    const float outside = LightProbeGrid::bake(open, one(glm::vec3(0, 1.5f, 0))).irradiance(glm::vec3(0, 1.5f, 0), glm::vec3(0, 1, 0)).g;
    const float under = LightProbeGrid::bake(roofed, one(glm::vec3(0, 1.5f, 0))).irradiance(glm::vec3(0, 1.5f, 0), glm::vec3(0, 1, 0)).g;
    EXPECT_LT(under, outside * 0.5f);
}

TEST(LightProbes, ASunlitRedWallBouncesRed) {
    // A red wall at x = 2 facing -x, the sun low in the -x sky shining on it.
    const std::vector<Box> wall = { { glm::vec3(2, -5, -20), glm::vec3(3, 10, 20), glm::vec3(0.9f, 0.1f, 0.1f) } };
    const LightProbeGrid g =
        LightProbeGrid::bake(sceneOf(wall, glm::vec3(0.05f), glm::vec3(3.0f), glm::vec3(-1.0f, 0.3f, 0.0f)), one(glm::vec3(0, 1, 0)));
    const glm::vec3 toWall = g.irradiance(glm::vec3(0, 1, 0), glm::vec3(1, 0, 0));
    const glm::vec3 away = g.irradiance(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0));
    EXPECT_GT(toWall.r, toWall.g * 3.0f);
    EXPECT_GT(toWall.r, away.r * 2.0f);
}

TEST(LightProbes, AProbeInsideASolidTakesItsNeighboursLight) {
    const std::vector<Box> pillar = { { glm::vec3(-0.5f, -0.5f, -0.5f), glm::vec3(0.5f, 0.5f, 0.5f), glm::vec3(0.5f) } };
    ProbeBakeSettings s;
    s.min = glm::vec3(-2.0f, 0.0f, 0.0f);
    s.max = glm::vec3(2.0f, 0.0f, 0.0f);
    s.spacing = 2.0f;
    s.rays = 128;
    const LightProbeGrid g = LightProbeGrid::bake(sceneOf(pillar, glm::vec3(1.0f)), s);
    ASSERT_EQ(g.dims(), glm::ivec3(3, 1, 1));
    EXPECT_EQ(g.invalidProbes(), 1);
    EXPECT_GT(g.at(1, 0, 0)[0].g, 0.5f * g.at(0, 0, 0)[0].g); // not black
    EXPECT_NEAR(g.at(1, 0, 0)[0].g, 0.5f * (g.at(0, 0, 0)[0].g + g.at(2, 0, 0)[0].g), 1e-4f); // its two neighbours' average
}

TEST(LightProbes, MoreBouncesLightAShadedRoomMore) {
    // A room open on one side; the sun reaches the floor through it.
    const std::vector<Box> room = {
        { glm::vec3(-6, -1, -6), glm::vec3(6, 0, 6), glm::vec3(0.6f) },   // floor
        { glm::vec3(-6, 3, -6), glm::vec3(6, 3.3f, 6), glm::vec3(0.6f) }, // roof
        { glm::vec3(-6, 0, -6.3f), glm::vec3(6, 3, -6), glm::vec3(0.6f) }, // back
        { glm::vec3(-6.3f, 0, -6), glm::vec3(-6, 3, 6), glm::vec3(0.6f) }, // left
        { glm::vec3(6, 0, -6), glm::vec3(6.3f, 3, 6), glm::vec3(0.6f) },   // right
    };
    ProbeBakeSettings s;
    s.min = glm::vec3(-4, 1, -4);
    s.max = glm::vec3(4, 2, 4);
    s.spacing = 2.0f;
    s.rays = 128;
    const ProbeScene scene = sceneOf(room, glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    s.bounces = 1;
    const float b1 = LightProbeGrid::bake(scene, s).irradiance(glm::vec3(0, 1.5f, -3), glm::vec3(0, 1, 0)).g;
    s.bounces = 3;
    const float b3 = LightProbeGrid::bake(scene, s).irradiance(glm::vec3(0, 1.5f, -3), glm::vec3(0, 1, 0)).g;
    EXPECT_GT(b3, b1 * 1.05f);
}

TEST(LightProbes, TheGridKeepsUnderItsProbeLimit) {
    ProbeBakeSettings s;
    s.min = glm::vec3(-500.0f);
    s.max = glm::vec3(500.0f);
    s.spacing = 1.0f;
    const LightProbeGrid g = LightProbeGrid::layout(s);
    EXPECT_LE(static_cast<long long>(g.dims().x) * g.dims().y * g.dims().z, ProbeBakeSettings::kMaxProbes);
    EXPECT_NEAR(g.max().x, 500.0f, 1e-3f);
}

TEST(LightProbes, SaveAndLoadGiveTheSameProbes) {
    ProbeBakeSettings s;
    s.min = glm::vec3(0.0f);
    s.max = glm::vec3(4.0f, 2.0f, 2.0f);
    s.rays = 64;
    const std::vector<Box> floor = { { glm::vec3(-50, -1, -50), glm::vec3(50, 0, 50), glm::vec3(0.5f) } };
    const LightProbeGrid g = LightProbeGrid::bake(sceneOf(floor, glm::vec3(0.7f, 0.8f, 1.0f)), s);
    const std::string path = (std::filesystem::temp_directory_path() / "kke_test_probes.kkprobes").string();
    ASSERT_TRUE(g.save(path));
    LightProbeGrid back;
    ASSERT_TRUE(back.load(path));
    std::filesystem::remove(path);
    EXPECT_EQ(back.dims(), g.dims());
    EXPECT_EQ(back.min(), g.min());
    const glm::vec3 p(1.3f, 0.7f, 1.1f), n = glm::normalize(glm::vec3(0.2f, 1.0f, -0.3f));
    EXPECT_EQ(back.irradiance(p, n), g.irradiance(p, n));
    LightProbeGrid bad;
    EXPECT_FALSE(bad.load(path)); // gone
}
