// ENG-F15: light probes baked by tracing rays (kke/LightProbes.h), on small
// analytic scenes: open sky, a floor, a roof, a sunlit red wall, a probe
// inside a solid.

#include "kke/LightProbes.h"
#include "kke/ModelAsset.h"
#include "kke/ProbeMeshScene.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <memory>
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

// ENG-F01: live probes. The same room; the sun goes down after the bake.
// Relighting sweeps move every probe towards the dark (keep 0.5: halfway a
// sweep), and with the sun back they climb to what a 3-bounce bake gives.
TEST(LightProbes, LiveProbesFollowTheSunAndGatherBounces) {
    const std::vector<Box> room = {
        { glm::vec3(-6, -1, -6), glm::vec3(6, 0, 6), glm::vec3(0.6f) },
        { glm::vec3(-6, 3, -6), glm::vec3(6, 3.3f, 6), glm::vec3(0.6f) },
        { glm::vec3(-6, 0, -6.3f), glm::vec3(6, 3, -6), glm::vec3(0.6f) },
        { glm::vec3(-6.3f, 0, -6), glm::vec3(-6, 3, 6), glm::vec3(0.6f) },
        { glm::vec3(6, 0, -6), glm::vec3(6.3f, 3, 6), glm::vec3(0.6f) },
    };
    ProbeBakeSettings s;
    s.min = glm::vec3(-4, 1, -4);
    s.max = glm::vec3(4, 2, 4);
    s.spacing = 2.0f;
    s.rays = 128;
    const glm::vec3 at(0, 1.5f, 3), up(0, -1, 0); // near the open side, facing the sunlit floor
    const ProbeScene day = sceneOf(room, glm::vec3(0.5f), glm::vec3(4.0f), glm::vec3(0.0f, 0.5f, 1.0f));
    const ProbeScene night = sceneOf(room, glm::vec3(0.02f));
    s.bounces = 1;
    LightProbeGrid g = LightProbeGrid::bake(day, s);
    const size_t n = g.probes().size();
    const float lit = g.irradiance(at, up).g;
    s.bounces = 3;
    const float dark = LightProbeGrid::bake(night, s).irradiance(at, up).g;
    const float day3 = LightProbeGrid::bake(day, s).irradiance(at, up).g;
    ASSERT_GT(lit, dark * 4.0f);

    g.relightRange(night, s, 0, n, 0.5f);
    const float once = g.irradiance(at, up).g;
    EXPECT_LT(once, lit * 0.75f); // a step of the way down, not all of it
    EXPECT_GT(once, dark);
    for (int sweep = 0; sweep < 20; ++sweep) g.relightRange(night, s, 0, n, 0.5f);
    EXPECT_NEAR(g.irradiance(at, up).g, dark, dark * 0.25f + 1e-3f);

    // Sun back: each sweep adds a bounce, so it ends near the 3-bounce bake (above the 1-bounce one it started from).
    for (int sweep = 0; sweep < 30; ++sweep) g.relightRange(day, s, 0, n, 0.5f);
    const float settled = g.irradiance(at, up).g;
    EXPECT_GT(settled, lit * 1.03f);
    EXPECT_NEAR(settled, day3, day3 * 0.1f);
}

// A slice of the grid relights only that slice.
TEST(LightProbes, RelightingASliceLeavesTheRestAlone) {
    ProbeBakeSettings s;
    s.min = glm::vec3(0.0f);
    s.max = glm::vec3(4.0f, 0.0f, 0.0f);
    s.spacing = 1.0f;
    s.rays = 64;
    LightProbeGrid g = LightProbeGrid::bake(sceneOf({}, glm::vec3(1.0f)), s);
    const LightProbeGrid before = g;
    g.relightRange(sceneOf({}, glm::vec3(0.0f)), s, 1, 2, 0.0f);
    EXPECT_FLOAT_EQ(g.at(0, 0, 0)[0].g, before.at(0, 0, 0)[0].g);
    EXPECT_FLOAT_EQ(g.at(1, 0, 0)[0].g, 0.0f);
    EXPECT_FLOAT_EQ(g.at(2, 0, 0)[0].g, 0.0f);
    EXPECT_FLOAT_EQ(g.at(3, 0, 0)[0].g, before.at(3, 0, 0)[0].g);
}

// A worker told to stop leaves off between rays: the probe it was tracing
// keeps its old light, the ones before it are relit, and the call says how
// many it did.
TEST(LightProbes, AStoppedRelightLeavesTheProbeItWasOnAlone) {
    ProbeBakeSettings s;
    s.min = glm::vec3(0.0f);
    s.max = glm::vec3(3.0f, 0.0f, 0.0f);
    s.spacing = 1.0f;
    s.rays = 64;
    LightProbeGrid g = LightProbeGrid::bake(sceneOf({}, glm::vec3(1.0f)), s);
    const LightProbeGrid before = g;
    std::atomic<bool> stop{ false };
    int rays = 0;
    ProbeScene dark = sceneOf({}, glm::vec3(0.0f));
    dark.trace = [&](const glm::vec3&, const glm::vec3&, float) {
        if (++rays == 64 + 10) stop = true; // ten rays into the second probe
        return ProbeHit{};
    };
    EXPECT_EQ(g.relightRange(dark, s, 0, 4, 0.0f, &stop), 1u);
    EXPECT_FLOAT_EQ(g.at(0, 0, 0)[0].g, 0.0f);                     // relit
    EXPECT_FLOAT_EQ(g.at(1, 0, 0)[0].g, before.at(1, 0, 0)[0].g); // stopped on: as it was
    EXPECT_FLOAT_EQ(g.at(2, 0, 0)[0].g, before.at(2, 0, 0)[0].g);
    EXPECT_LE(rays, 64 + 11);
    stop = false;
    EXPECT_EQ(g.relightRange(dark, s, 1, 3, 0.0f, &stop), 3u);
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

// A lamp near a white floor, in a dark world: its light bounces off the
// floor into the probe above it, and a lamp behind a wall does not.
TEST(LightProbes, ALampLightsTheFloorThatBouncesIntoTheProbes) {
    const std::vector<Box> floor = { { glm::vec3(-50, -1, -50), glm::vec3(50, 0, 50), glm::vec3(0.8f) } };
    ProbeScene lit = sceneOf(floor, glm::vec3(0.0f));
    lit.lamps.push_back({ glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(4.0f, 2.0f, 1.0f), 6.0f });
    const LightProbeGrid g = LightProbeGrid::bake(lit, one(glm::vec3(0.0f, 0.5f, 0.0f)));
    const glm::vec3 down = g.irradiance(glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0, -1, 0));
    EXPECT_GT(down.r, 0.05f);
    EXPECT_GT(down.r, down.b * 2.0f); // the lamp's warm colour
    // The same lamp under the floor lights nothing the probe sees.
    ProbeScene hidden = sceneOf(floor, glm::vec3(0.0f));
    hidden.lamps.push_back({ glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(4.0f), 6.0f });
    const LightProbeGrid h = LightProbeGrid::bake(hidden, one(glm::vec3(0.0f, 0.5f, 0.0f)));
    EXPECT_LT(h.irradiance(glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0, -1, 0)).r, 1e-3f);
    // Out of its range: nothing.
    ProbeScene far = sceneOf(floor, glm::vec3(0.0f));
    far.lamps.push_back({ glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(4.0f), 0.5f });
    const LightProbeGrid f = LightProbeGrid::bake(far, one(glm::vec3(0.0f, 0.5f, 0.0f)));
    EXPECT_LT(f.irradiance(glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(0, -1, 0)).r, 1e-3f);
}

// The bake through a level's meshes: a red floor under a sunlit sky bleeds red into the probe above it.
TEST(LightProbes, AMeshSceneBouncesItsOwnColour) {
    kke::ModelData model;
    kke::ModelMesh mesh;
    for (const glm::vec3 p : { glm::vec3(-20, 0, -20), glm::vec3(20, 0, -20), glm::vec3(20, 0, 20), glm::vec3(-20, 0, 20) }) {
        kke::ModelVertex v;
        v.position = p;
        mesh.vertices.push_back(v);
    }
    mesh.indices = { 0, 2, 1, 0, 3, 2 };
    kke::ModelMaterial red;
    red.baseColor = glm::vec3(0.8f, 0.1f, 0.1f);
    model.materials.push_back(red);
    model.meshes.push_back(mesh);
    auto meshes = std::make_shared<kke::ProbeMeshScene>();
    meshes->add(model, glm::mat4(1.0f));
    meshes->build();
    EXPECT_EQ(meshes->triangles(), 2u);
    ProbeScene s;
    s.trace = [meshes](const glm::vec3& o, const glm::vec3& d, float m) { return meshes->trace(o, d, m); };
    s.sky = [](const glm::vec3&) { return glm::vec3(0.2f); };
    s.sun = glm::vec3(3.0f);
    s.toSun = glm::vec3(0, 1, 0);
    const LightProbeGrid g = LightProbeGrid::bake(s, one(glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 down = g.irradiance(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0, -1, 0));
    EXPECT_GT(down.r, down.g * 3.0f);
}

// The living sky: each probe knows how much of its light came from the sun, so
// a cloud's shadow can take that part away (lighting_ubo.glsl ambientAt).
TEST(LightProbes, AProbeKnowsHowMuchOfItsLightIsTheSuns) {
    const std::vector<Box> floor = { { glm::vec3(-500, -1, -500), glm::vec3(500, 0, 500), glm::vec3(0.6f) } };
    // A dim sky over a sunlit floor: most of what the probe sees is the floor's sunlight.
    const LightProbeGrid sunny = LightProbeGrid::bake(sceneOf(floor, glm::vec3(0.02f), glm::vec3(4.0f), glm::vec3(0.3f, 1.0f, 0.2f)), one(glm::vec3(0, 1, 0)));
    // The same floor without the sun: all sky.
    const LightProbeGrid skyOnly = LightProbeGrid::bake(sceneOf(floor, glm::vec3(0.5f)), one(glm::vec3(0, 1, 0)));
    ASSERT_EQ(sunny.sunShares().size(), 1u);
    EXPECT_GT(sunny.sunShareAt(glm::vec3(0, 1, 0)), 0.6f);
    EXPECT_LE(sunny.sunShareAt(glm::vec3(0, 1, 0)), 1.0f);
    EXPECT_FLOAT_EQ(skyOnly.sunShareAt(glm::vec3(0, 1, 0)), 0.0f);
}

TEST(LightProbes, TheSunShareIsSavedAndOldFilesLoadWithout) {
    ProbeBakeSettings s;
    s.min = glm::vec3(0.0f);
    s.max = glm::vec3(2.0f, 2.0f, 2.0f);
    s.rays = 64;
    const std::vector<Box> floor = { { glm::vec3(-50, -1, -50), glm::vec3(50, 0, 50), glm::vec3(0.5f) } };
    const LightProbeGrid g = LightProbeGrid::bake(sceneOf(floor, glm::vec3(0.1f), glm::vec3(3.0f), glm::vec3(0, 1, 0)), s);
    const std::string path = (std::filesystem::temp_directory_path() / "kke_test_probe_shares.kkprobes").string();
    ASSERT_TRUE(g.save(path));
    LightProbeGrid back;
    ASSERT_TRUE(back.load(path));
    EXPECT_EQ(back.sunShares(), g.sunShares());
    EXPECT_GT(back.sunShareAt(glm::vec3(1.0f)), 0.3f);
    // A file from before (no shares after the probes) still loads, with no sun share.
    std::filesystem::resize_file(path, std::filesystem::file_size(path) - g.sunShares().size() * sizeof(float));
    LightProbeGrid old;
    ASSERT_TRUE(old.load(path));
    std::filesystem::remove(path);
    EXPECT_EQ(old.dims(), g.dims());
    EXPECT_FLOAT_EQ(old.sunShareAt(glm::vec3(1.0f)), 0.0f);
    EXPECT_EQ(old.irradiance(glm::vec3(1.0f), glm::vec3(0, 1, 0)), g.irradiance(glm::vec3(1.0f), glm::vec3(0, 1, 0)));
}

// Instanced: a model placed many times keeps its triangles once, and a ray finds
// each copy where it stands, turned and scaled, with the normal in the world.
TEST(LightProbes, MeshSceneCopiesShareTheirModel) {
    kke::ModelData model;
    kke::ModelMesh mesh;
    for (const glm::vec3& p : { glm::vec3(-1, 0, -1), glm::vec3(1, 0, -1), glm::vec3(1, 0, 1), glm::vec3(-1, 0, 1) }) {
        kke::ModelVertex v;
        v.position = p;
        mesh.vertices.push_back(v);
    }
    mesh.indices = { 0, 2, 1, 0, 3, 2 }; // a 2 m square, flat on y = 0
    kke::ModelMaterial green;
    green.baseColor = glm::vec3(0.1f, 0.7f, 0.1f);
    model.materials.push_back(green);
    model.meshes.push_back(mesh);
    kke::ProbeMeshScene scene;
    for (int i = 0; i < 1000; ++i) // a row of tiles along x, every 10 m, 5 m up
        scene.add(model, glm::translate(glm::mat4(1.0f), glm::vec3(10.0f * float(i), 5.0f, 0.0f)));
    // One more: stood on its edge (a wall facing +x) at z = 50, three times the size.
    scene.add(model, glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 50)) * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0, 0, 1)) *
                         glm::scale(glm::mat4(1.0f), glm::vec3(3.0f)));
    scene.build();
    EXPECT_EQ(scene.instances(), 1001u);
    EXPECT_EQ(scene.storedTriangles(), 2u);
    EXPECT_EQ(scene.triangles(), 2002u);

    const ProbeHit up = scene.trace(glm::vec3(5230.0f, 0.0f, 0.5f), glm::vec3(0, 1, 0), 100.0f); // under tile 523
    ASSERT_TRUE(up.hit);
    EXPECT_NEAR(up.distance, 5.0f, 1e-3f);
    EXPECT_NEAR(up.normal.y, -1.0f, 1e-4f); // facing the ray
    EXPECT_NEAR(up.albedo.g, 0.7f, 1e-4f);
    EXPECT_FALSE(scene.trace(glm::vec3(5235.0f, 0.0f, 0.5f), glm::vec3(0, 1, 0), 100.0f).hit); // between two tiles

    const ProbeHit wall = scene.trace(glm::vec3(-10.0f, 1.0f, 50.0f), glm::vec3(2, 0, 0), 100.0f); // t in units of dir
    ASSERT_TRUE(wall.hit);
    EXPECT_NEAR(wall.distance, 5.0f, 1e-3f);
    EXPECT_NEAR(wall.normal.x, -1.0f, 1e-4f);
    EXPECT_FALSE(scene.trace(glm::vec3(-10.0f, 4.0f, 50.0f), glm::vec3(1, 0, 0), 100.0f).hit); // above its 3 m half-height

    // Gathered again with the models reused: nothing rebuilt, the same answers.
    kke::ProbeMeshScene again;
    again.reuse(scene);
    again.add(model, glm::translate(glm::mat4(1.0f), glm::vec3(0, 2, 0)));
    again.build();
    EXPECT_EQ(again.storedTriangles(), 2u);
    EXPECT_NEAR(again.trace(glm::vec3(0.3f, 0, 0.2f), glm::vec3(0, 1, 0), 10.0f).distance, 2.0f, 1e-3f);
}
