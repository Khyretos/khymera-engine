#include "khy/JigglePhysics.h"

#include "khy/AnimRig.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>

using khy::ModelData;
using khy::Pose;

namespace {

khy::ModelBone bone(const char* name, int parent, const glm::mat4& local) {
    khy::ModelBone b;
    b.name = name;
    b.parent = parent;
    b.localRest = local;
    return b;
}

glm::mat4 at(float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); }

// A body at 1 m with a tail of three 0.2 m bones hanging along -Z.
ModelData tail() {
    ModelData m;
    m.bones.push_back(bone("Body", -1, at(0, 1, 0)));
    m.bones.push_back(bone("Tail1", 0, at(0, 0, -0.2f)));
    m.bones.push_back(bone("Tail2", 1, at(0, 0, -0.2f)));
    m.bones.push_back(bone("Tail3", 2, at(0, 0, -0.2f)));
    return m;
}

// A torso with a skinned mesh: a grid of vertices on its chest (z = 0.1),
// all weighted to the chest bone, geometry space = model space.
ModelData torso() {
    ModelData m;
    m.bones.push_back(bone("Hips", -1, at(0, 1, 0)));
    m.bones.push_back(bone("Chest", 0, at(0, 0.4f, 0)));
    m.bones.push_back(bone("UpperArm", 1, at(0.25f, 0.1f, 0)));
    const auto rest = khy::restModelTransforms(m);
    for (size_t b = 0; b < m.bones.size(); ++b) m.bones[b].inverseBind = glm::inverse(rest[b]);
    khy::ModelMesh mesh;
    mesh.skinned = true;
    const int n = 11;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            khy::ModelVertex v;
            v.position = glm::vec3(-0.25f + 0.5f * static_cast<float>(i) / (n - 1), 1.15f + 0.5f * static_cast<float>(j) / (n - 1), 0.1f);
            v.normal = glm::vec3(0, 0, 1);
            // The right edge column belongs to the arm (an arm against the chest).
            v.joints = glm::uvec4(i == n - 1 ? 2u : 1u, 0u, 0u, 0u);
            v.weights = glm::vec4(1, 0, 0, 0);
            mesh.vertices.push_back(v);
        }
    for (int j = 0; j + 1 < n; ++j)
        for (int i = 0; i + 1 < n; ++i) {
            const uint32_t a = static_cast<uint32_t>(j * n + i), b = a + 1, c = a + n, d = c + 1;
            mesh.indices.insert(mesh.indices.end(), { a, b, d, a, d, c });
        }
    m.meshes.push_back(mesh);
    khy::ModelAnimation anim;
    anim.name = "Idle";
    anim.duration = 1.0f;
    anim.frames.assign(2, { m.bones[0].localRest, m.bones[1].localRest, m.bones[2].localRest });
    m.animations.push_back(anim);
    return m;
}

Pose restPose(const ModelData& m) { return khy::AnimationSet(m).restPose(); }

glm::vec3 skinned(const ModelData& m, const khy::ModelVertex& v, const std::vector<glm::mat4>& modelBones) {
    glm::vec3 p(0.0f);
    for (int k = 0; k < 4; ++k)
        if (v.weights[k] > 0.0f) p += glm::vec3(modelBones[v.joints[k]] * m.bones[v.joints[k]].inverseBind * glm::vec4(v.position, 1.0f)) * v.weights[k];
    return p;
}

khy::JiggleSettings noGravity() {
    khy::JiggleSettings s;
    s.gravity = 0.0f;
    return s;
}

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

} // namespace

TEST(Jiggle, ClockRunsFixedStepsAndCapsHitches) {
    khy::JiggleClock clock(100.0f, 4);
    EXPECT_EQ(clock.advance(0.025f), 2);
    EXPECT_NEAR(clock.alpha(), 0.5f, 1e-3f);
    EXPECT_EQ(clock.advance(1.0f), 4); // a one-second hitch doesn't run 100 steps
    EXPECT_EQ(clock.advance(0.0f), 0);
    EXPECT_EQ(clock.advance(-1.0f), 0);
}

TEST(Jiggle, ExtractRotationFindsTheRotationOfAStretchedMatrix) {
    const glm::quat truth = glm::angleAxis(1.1f, glm::normalize(glm::vec3(0.3f, 1.0f, -0.5f)));
    const glm::mat3 a = glm::mat3_cast(truth) * glm::mat3(glm::scale(glm::mat4(1.0f), glm::vec3(1.4f, 0.8f, 1.1f)));
    glm::quat q(1, 0, 0, 0);
    khy::extractRotation(a, q, 40);
    EXPECT_GT(std::abs(glm::dot(q, truth)), 0.999f);
}

TEST(Jiggle, StillRigStaysOnItsPoseAndSleeps) {
    ModelData m = tail();
    khy::JiggleRig rig(m, { { 1, {}, noGravity() } });
    ASSERT_EQ(rig.pointCount(), 4u); // three bones + the tip
    const Pose rest = restPose(m);
    Pose p = rest;
    for (int f = 0; f < 120; ++f) {
        p = rest;
        rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f);
    }
    const auto a = khy::poseToModel(m, rest), b = khy::poseToModel(m, p);
    for (size_t i = 0; i < a.size(); ++i) EXPECT_LT(glm::length(glm::vec3(a[i][3]) - glm::vec3(b[i][3])), 1e-4f);
    EXPECT_TRUE(rig.sleeping());
    const uint64_t steps = rig.stepsRun();
    p = rest;
    rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f);
    EXPECT_EQ(rig.stepsRun(), steps); // asleep: no work
}

TEST(Jiggle, TailLagsWhenTheBodyMovesThenSettles) {
    ModelData m = tail();
    khy::JiggleRig rig(m, { { 1, {}, noGravity() } });
    const Pose rest = restPose(m);
    Pose p = rest;
    rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f);
    // The body slides +X at 3 m/s for 0.2 s.
    float x = 0.0f;
    for (int f = 0; f < 12; ++f) {
        x += 3.0f / 60.0f;
        p = rest;
        rig.apply(m, p, at(x, 0, 0), 1.0f / 60.0f);
    }
    const glm::vec3 tip = glm::vec3(at(x, 0, 0) * khy::poseToModel(m, p)[3][3]);
    EXPECT_LT(tip.x, x - 0.02f); // trailing behind the body
    EXPECT_FALSE(rig.sleeping());
    // Bones keep their length (stretch is small).
    const auto w = khy::poseToModel(m, p);
    EXPECT_NEAR(glm::length(glm::vec3(w[3][3]) - glm::vec3(w[2][3])), 0.2f, 0.03f);
    // Stop: it swings back and settles on the pose.
    for (int f = 0; f < 360; ++f) {
        p = rest;
        rig.apply(m, p, at(x, 0, 0), 1.0f / 60.0f);
    }
    const glm::vec3 settled = glm::vec3(at(x, 0, 0) * khy::poseToModel(m, p)[3][3]);
    EXPECT_LT(glm::length(settled - glm::vec3(x, 1, -0.6f)), 0.005f);
}

TEST(Jiggle, GravityMakesItSag) {
    ModelData m = tail();
    khy::JiggleSettings s;
    s.gravity = 1.0f;
    s.stiffness = 0.05f;
    khy::JiggleRig rig(m, { { 1, {}, s } });
    const Pose rest = restPose(m);
    Pose p = rest;
    for (int f = 0; f < 240; ++f) {
        p = rest;
        rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f);
    }
    EXPECT_LT(khy::poseToModel(m, p)[3][3].y, 0.99f);
}

TEST(Jiggle, TeleportResetsInsteadOfWhipping) {
    ModelData m = tail();
    khy::JiggleRig rig(m, { { 1, {}, noGravity() } });
    const Pose rest = restPose(m);
    Pose p = rest;
    rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f);
    p = rest;
    rig.apply(m, p, at(50, 0, 0), 1.0f / 60.0f);
    const auto a = khy::poseToModel(m, rest), b = khy::poseToModel(m, p);
    EXPECT_LT(glm::length(glm::vec3(a[3][3]) - glm::vec3(b[3][3])), 1e-4f);
}

TEST(Jiggle, CollidersPushPointsOut) {
    ModelData m = tail();
    khy::JiggleSettings s = noGravity();
    s.radius = 0.02f;
    khy::JiggleRig rig(m, { { 1, {}, s } });
    const Pose rest = restPose(m);
    // A sphere sitting where the tail tip hangs.
    khy::JiggleCollider c;
    c.a = c.b = glm::vec3(0, 1, -0.6f);
    c.radius = 0.1f;
    Pose p = rest;
    for (int f = 0; f < 60; ++f) {
        p = rest;
        rig.apply(m, p, glm::mat4(1.0f), 1.0f / 60.0f, { c });
    }
    EXPECT_GE(glm::length(rig.pointPosition(3) - c.a), c.radius + s.radius - 1e-3f);
}

TEST(Jiggle, AddedBoneTakesNearbySkinAndChangesNothingAtRest) {
    ModelData m = torso();
    const auto restBefore = khy::restModelTransforms(m);
    std::vector<glm::vec3> before;
    for (const auto& v : m.meshes[0].vertices) before.push_back(skinned(m, v, restBefore));

    const glm::vec3 centre(0.1f, 1.4f, 0.1f);
    const int b = khy::addJiggleBone(m, 1, "Breast_L", centre, glm::vec3(0, 0, 1), 0.15f);
    ASSERT_EQ(b, 3);
    EXPECT_EQ(m.bones.size(), 4u);
    EXPECT_EQ(m.animations[0].frames[0].size(), 4u);
    EXPECT_EQ(khy::addJiggleBone(m, 99, "bad", centre, glm::vec3(0, 0, 1), 0.1f), -1);

    const auto rest = khy::restModelTransforms(m);
    // Local +Y of the new bone points along the axis (forward).
    EXPECT_GT(glm::dot(glm::normalize(glm::vec3(rest[static_cast<size_t>(b)][1])), glm::vec3(0, 0, 1)), 0.999f);
    int taken = 0;
    for (size_t i = 0; i < m.meshes[0].vertices.size(); ++i) {
        const auto& v = m.meshes[0].vertices[i];
        EXPECT_NEAR(v.weights.x + v.weights.y + v.weights.z + v.weights.w, 1.0f, 1e-4f);
        EXPECT_LT(glm::length(skinned(m, v, rest) - before[i]), 1e-4f);
        bool usesNew = false;
        for (int k = 0; k < 4; ++k) usesNew |= v.joints[k] == static_cast<uint32_t>(b) && v.weights[k] > 0.0f;
        if (usesNew) {
            ++taken;
            EXPECT_LT(glm::length(before[i] - centre), 0.15f);
            EXPECT_NE(v.joints.x, 2u) << "the arm's skin must stay the arm's";
        }
    }
    EXPECT_GT(taken, 3);

    // Turning the new bone moves only its skin.
    Pose p = restPose(m);
    p[static_cast<size_t>(b)].r = glm::angleAxis(0.4f, glm::vec3(1, 0, 0));
    const auto posed = khy::poseToModel(m, p);
    for (size_t i = 0; i < m.meshes[0].vertices.size(); ++i) {
        const float moved = glm::length(skinned(m, m.meshes[0].vertices[i], posed) - before[i]);
        if (glm::length(before[i] - centre) > 0.16f) {
            EXPECT_LT(moved, 1e-4f);
        }
    }
}

TEST(Jiggle, InflateSkinSwellsOnlyTheRegion) {
    ModelData m = torso();
    const glm::vec3 centre(-0.1f, 1.4f, 0.1f);
    std::vector<glm::vec3> before;
    for (const auto& v : m.meshes[0].vertices) before.push_back(v.position);
    const size_t moved = khy::inflateSkin(m, centre, 0.12f, 0.05f, glm::vec3(0, 0, 1), 0.7f);
    EXPECT_GT(moved, 3u);
    float most = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) {
        const glm::vec3 d = m.meshes[0].vertices[i].position - before[i];
        if (glm::length(before[i] - centre) >= 0.12f) EXPECT_LT(glm::length(d), 1e-6f);
        else EXPECT_GE(d.z, -1e-6f); // outward (forward), never inward
        most = std::max(most, d.z);
        EXPECT_NEAR(glm::length(m.meshes[0].vertices[i].normal), 1.0f, 1e-3f);
    }
    EXPECT_NEAR(most, 0.05f, 0.01f);
}

TEST(Jiggle, SkinDisplacementFallsOffSmoothly) {
    std::vector<khy::SkinJiggleOffset> zones = { { glm::vec3(0), 0.2f, glm::vec3(0, 0.1f, 0) } };
    EXPECT_NEAR(khy::skinJiggleDisplacement(zones, glm::vec3(0)).y, 0.1f, 1e-6f);
    const float mid = khy::skinJiggleDisplacement(zones, glm::vec3(0.1f, 0, 0)).y;
    EXPECT_GT(mid, 0.0f);
    EXPECT_LT(mid, 0.1f);
    EXPECT_EQ(khy::skinJiggleDisplacement(zones, glm::vec3(0.25f, 0, 0)).y, 0.0f);
}

TEST(Jiggle, SkinZoneLagsAndStaysWithinItsLimit) {
    ModelData m = torso();
    khy::JiggleSkin::Zone z;
    z.bone = 0;
    z.radius = 0.15f;
    z.maxOffset = 0.03f;
    z.settings = noGravity();
    khy::JiggleSkin skin(m, { z }, { glm::vec3(0, 1.1f, 0.1f) });
    ASSERT_TRUE(skin.valid());
    const Pose rest = restPose(m);
    skin.apply(m, rest, glm::mat4(1.0f), 1.0f / 60.0f);
    EXPECT_LT(glm::length(skin.offsets()[0].offset), 1e-6f);
    float y = 0.0f, most = 0.0f;
    for (int f = 0; f < 10; ++f) {
        y += 4.0f / 60.0f; // a hop
        skin.apply(m, rest, at(0, y, 0), 1.0f / 60.0f);
        most = std::max(most, -skin.offsets()[0].offset.y);
        EXPECT_LE(glm::length(skin.offsets()[0].offset), 0.03f + 1e-5f);
    }
    EXPECT_GT(most, 0.005f); // the belly lags below the body going up
    EXPECT_NEAR(skin.offsets()[0].center.y, 1.1f, 1e-4f); // model space
}

TEST(Jiggle, JellySettlesAndABallBouncesOffIt) {
    khy::JellyBody::Params p;
    khy::JellyBody jelly(p);
    std::vector<khy::JellyBody::Ball> none;
    for (int f = 0; f < 120; ++f) jelly.step(1.0f / 60.0f, none);
    EXPECT_LT(jelly.deformation(), 0.02f); // holds its shape under its own weight

    khy::JellyBody::Ball ball;
    ball.pos = glm::vec3(0.1f, 1.4f, 0.0f);
    ball.radius = 0.1f;
    std::vector<khy::JellyBody::Ball> balls = { ball };
    float lowest = 10.0f, most = 0.0f;
    bool bounced = false, hit = false;
    for (int f = 0; f < 180; ++f) {
        jelly.step(1.0f / 60.0f, balls);
        lowest = std::min(lowest, balls[0].pos.y);
        most = std::max(most, jelly.deformation());
        if (balls[0].pos.y < p.max.y + 0.25f) hit = true;
        if (hit && balls[0].vel.y > 0.5f) bounced = true;
        ASSERT_TRUE(finite(balls[0].pos));
    }
    EXPECT_TRUE(bounced);
    EXPECT_GT(lowest, p.max.y - 0.25f); // dents the jelly, doesn't go through it
    EXPECT_GT(most, 0.01f);             // the jelly visibly deformed
    for (const glm::vec3& x : jelly.particles()) ASSERT_TRUE(finite(x));
}

TEST(Jiggle, JellySurfaceIsClosedAndFacesOut) {
    khy::JellyBody::Params p;
    khy::JellyBody jelly(p);
    jelly.buildSurface(6);
    EXPECT_EQ(jelly.surfaceIndices().size(), 6u * 6u * 6u * 2u * 3u);
    // Welded: every edge is shared by exactly two triangles.
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    const auto& idx = jelly.surfaceIndices();
    for (size_t t = 0; t < idx.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            uint32_t a = idx[t + static_cast<size_t>(e)], b = idx[t + static_cast<size_t>((e + 1) % 3)];
            edges[{ std::min(a, b), std::max(a, b) }]++;
        }
    for (const auto& [e, n] : edges) EXPECT_EQ(n, 2);
    const glm::vec3 mid = (p.min + p.max) * 0.5f;
    for (size_t i = 0; i < jelly.surfacePositions().size(); ++i)
        EXPECT_GT(glm::dot(jelly.surfaceNormals()[i], jelly.surfacePositions()[i] - mid), 0.0f);
    // A poke dents the surface.
    jelly.poke(glm::vec3(0, p.max.y, 0), glm::vec3(0, -2.0f, 0), 0.3f);
    std::vector<khy::JellyBody::Ball> none;
    jelly.step(1.0f / 30.0f, none);
    jelly.deform();
    EXPECT_GT(jelly.deformation(), 0.001f);
}

TEST(Jiggle, JellyNeverSwallowsBalls) {
    khy::JellyBody::Params p;
    p.min = glm::vec3(-0.42f, 0.0f, -0.42f);
    p.max = glm::vec3(0.42f, 0.5f, 0.42f);
    p.cells = glm::ivec3(7, 4, 7);
    khy::JellyBody jelly(p);
    std::vector<khy::JellyBody::Ball> balls;
    uint32_t seed = 12345;
    auto r01 = [&] {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) * (1.0f / 16777216.0f);
    };
    for (int f = 0; f < 600; ++f) {
        if (f % 20 == 0 && balls.size() < 14) {
            khy::JellyBody::Ball b;
            b.radius = 0.05f + r01() * 0.07f;
            b.mass = 0.3f * std::pow(b.radius / 0.1f, 3.0f);
            b.pos = glm::vec3((r01() - 0.5f) * 0.7f, 2.5f + r01(), (r01() - 0.5f) * 0.7f);
            b.vel = glm::vec3(0.0f, -3.0f, 0.0f); // fast: ~8 m/s on arrival
            balls.push_back(b);
        }
        jelly.step(1.0f / 60.0f, balls);
        for (const auto& b : balls) {
            ASSERT_TRUE(finite(b.pos));
            const bool over = std::abs(b.pos.x) < 0.3f && std::abs(b.pos.z) < 0.3f;
            // Dents, never more than ~20 cm into a 50 cm jelly.
            if (over) {
                EXPECT_GT(b.pos.y - b.radius, 0.3f) << "ball swallowed at frame " << f << " y " << b.pos.y << " r " << b.radius << " vy " << b.vel.y << " deform " << jelly.deformation();
            }
        }
    }
}

// Jelly on a thing's real faces (JellyBody::Solid, contact theory): a block of jelly dropped on a ring that lies on
// the floor rests on the ring, sags into its hole, and no particle ends up inside the ring.
namespace {

struct RingMesh {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
};
// A ring lying flat on the floor: R to the middle of its tube, r the tube's radius.
RingMesh ringOnFloor(float R, float r, int around = 32, int tube = 16) {
    RingMesh m;
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < tube; ++j) {
            const float a = 6.2831853f * float(i) / float(around), b = 6.2831853f * float(j) / float(tube);
            m.points.push_back({(R + r * std::cos(b)) * std::cos(a), r + r * std::sin(b), (R + r * std::cos(b)) * std::sin(a)});
        }
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < tube; ++j) {
            const uint32_t p00 = uint32_t(i * tube + j), p10 = uint32_t(((i + 1) % around) * tube + j);
            const uint32_t p01 = uint32_t(i * tube + (j + 1) % tube), p11 = uint32_t(((i + 1) % around) * tube + (j + 1) % tube);
            for (uint32_t x : {p00, p01, p10, p10, p01, p11}) m.indices.push_back(x);
        }
    return m;
}

struct JellyRun {
    double us = 0.0; // per step of 1/60 s
    int inside = 0;
    float deepest = 0.0f, middle = 0.0f, rim = 0.0f;
};
// what 0: floor only, 1: on the ring's real faces, 2: sixteen loose balls laid in a circle (the only obstacle before).
JellyRun jellyOn(int what, int cells, const khy::DistanceMap& ring, const khy::DistanceMap& truth, int frames = 240) {
    khy::JellyBody::Params p;
    p.min = glm::vec3(-0.4f, 0.4f, -0.4f);
    p.max = glm::vec3(0.4f, 0.8f, 0.4f);
    p.cells = glm::ivec3(cells, cells * 2 / 3, cells);
    p.pinBottom = false;
    khy::JellyBody jelly(p);
    std::vector<khy::JellyBody::Ball> balls;
    if (what == 2)
        for (int i = 0; i < 16; ++i) {
            khy::JellyBody::Ball b;
            b.radius = 0.08f;
            b.mass = 50.0f;
            b.pos = glm::vec3(0.3f * std::cos(6.2831853f * float(i) / 16.0f), 0.08f, 0.3f * std::sin(6.2831853f * float(i) / 16.0f));
            balls.push_back(b);
        }
    std::vector<khy::JellyBody::Solid> solids;
    if (what == 1) solids.push_back({&ring, glm::mat4(1.0f), 0.5f});
    const auto t0 = std::chrono::steady_clock::now();
    for (int f = 0; f < frames; ++f) jelly.step(1.0f / 60.0f, balls, solids);
    JellyRun r;
    r.us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / double(frames);
    float lowMiddle = 1e9f, lowRim = 1e9f;
    for (const glm::vec3& x : jelly.particles()) {
        float d = 0.0f;
        if (truth.sample(x, d) && d < 0.0f) { ++r.inside; r.deepest = std::max(r.deepest, -d); }
        const float out = std::sqrt(x.x * x.x + x.z * x.z);
        if (out < 0.1f) lowMiddle = std::min(lowMiddle, x.y);
        if (out > 0.25f && out < 0.35f) lowRim = std::min(lowRim, x.y);
    }
    r.middle = lowMiddle; r.rim = lowRim;
    return r;
}

} // namespace

TEST(Jiggle, JellyLiesOnARingsRealFaces) {
    const RingMesh m = ringOnFloor(0.3f, 0.08f);
    const khy::DistanceMap ring = khy::DistanceMap::bake(m.points, m.indices, 32, 0.08f), truth = khy::DistanceMap::bake(m.points, m.indices, 96, 0.08f);
    const JellyRun floor = jellyOn(0, 6, ring, truth), on = jellyOn(1, 6, ring, truth);
    std::printf("[jelly on a ring] lowest jelly over the tube %.3f m (tube top 0.160), in the hole %.3f m; particles inside the ring %d (deepest %.1f mm); floor only: %d inside\n",
                double(on.rim), double(on.middle), on.inside, double(on.deepest * 1000.0f), floor.inside);
    EXPECT_GT(floor.inside, 0) << "without the ring as a solid the jelly should fall through it: the test proves nothing";
    EXPECT_EQ(on.inside, 0);
    EXPECT_GT(on.rim, 0.15f) << "the jelly rests on the tube";
    EXPECT_LT(on.middle, on.rim - 0.01f) << "and sags into the hole";
}

// The jelly's weight is felt by what it lies on (JellyBody::pushes): a 4 kg block of jelly dropped on a table top,
// off to one side, pushes down with its weight once it lies still, under where it lies, and with more when it lands.
TEST(Jiggle, JellyHasWeightOnWhatItLiesOn) {
    // A table top 1.6 x 0.1 x 1.6 m, its upper face 0.3 m above the floor.
    std::vector<glm::vec3> points;
    points.reserve(8);
    for (int i = 0; i < 8; ++i) points.push_back({(i & 1) ? 0.8f : -0.8f, (i & 2) ? 0.3f : 0.2f, (i & 4) ? 0.8f : -0.8f});
    const std::vector<uint32_t> indices = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    const khy::DistanceMap top = khy::DistanceMap::bake(points, indices, 32, 0.08f);
    khy::JellyBody::Params p;
    p.min = glm::vec3(0.1f, 0.5f, -0.2f); // its middle 0.3 m to the side of the table's middle
    p.max = glm::vec3(0.5f, 0.8f, 0.2f);
    p.cells = glm::ivec3(6, 4, 6);
    p.pinBottom = false;
    khy::JellyBody jelly(p);
    std::vector<khy::JellyBody::Ball> balls;
    const std::vector<khy::JellyBody::Solid> solids = {{&top, glm::mat4(1.0f), 0.5f}};
    const float dt = 1.0f / 60.0f, weight = p.mass * 9.81f;
    float landing = 0.0f, resting = 0.0f, sideways = 0.0f, atX = 0.0f, atY = 0.0f;
    for (int f = 0; f < 240; ++f) {
        jelly.step(dt, balls, solids);
        ASSERT_EQ(jelly.pushes().size(), 1u);
        const khy::JellyBody::Push& push = jelly.pushes()[0];
        landing = std::max(landing, -push.impulse.y / dt);
        if (f >= 180) {
            resting += -push.impulse.y / dt / 60.0f;
            sideways += std::sqrt(push.impulse.x * push.impulse.x + push.impulse.z * push.impulse.z) / dt / 60.0f;
            atX += push.at.x / 60.0f; atY += push.at.y / 60.0f;
        }
    }
    std::printf("[jelly weight] the jelly weighs %.1f N; the table feels %.1f N lying still (sideways %.2f N), %.0f N at the landing; "
                "it pushes at x %.3f m (jelly's middle 0.300), height %.3f m (table top 0.300); before: 0 N\n",
                double(weight), double(resting), double(sideways), double(landing), double(atX), double(atY));
    EXPECT_NEAR(resting, weight, weight * 0.05f) << "lying still, the table feels the jelly's weight";
    EXPECT_LT(sideways, weight * 0.02f) << "and no push to the side";
    EXPECT_GT(landing, weight * 1.5f) << "landing pushes harder than lying";
    EXPECT_NEAR(atX, 0.3f, 0.03f) << "the push is under the jelly, not at the table's middle";
    EXPECT_NEAR(atY, 0.3f, 0.06f);
}

// Measures, checks nothing: khy_tests --gtest_also_run_disabled_tests --gtest_filter='JiggleBench.DISABLED_JellyOnShapes'
TEST(JiggleBench, DISABLED_JellyOnShapes) {
    const RingMesh m = ringOnFloor(0.3f, 0.08f);
    const khy::DistanceMap ring = khy::DistanceMap::bake(m.points, m.indices, 32, 0.08f), truth = khy::DistanceMap::bake(m.points, m.indices, 96, 0.08f);
    const char* names[3] = {"floor only", "ring, real faces", "16 loose balls"};
    for (int cells : {6, 12, 18})
        for (int what = 0; what < 3; ++what) {
            JellyRun best;
            best.us = 1e12;
            for (int go = 0; go < 5; ++go) {
                const JellyRun run = jellyOn(what, cells, ring, truth);
                if (run.us < best.us) best = run;
            }
            std::printf("[jelly %d particles on %-16s] %.1f us a step; particles inside the ring %d (deepest %.1f mm); lowest over the tube %.3f m, in the hole %.3f m\n",
                        (cells + 1) * (cells * 2 / 3 + 1) * (cells + 1), names[what], best.us, best.inside, double(best.deepest * 1000.0f), double(best.rim), double(best.middle));
        }
}

// ---------------------------------------------------------------------
// G262 r2: soft parts bouncing per axis (khy/JiggleTissue.h).

namespace {

// One part, its frame at `at` (axes = the world's), and the solver's offset after each frame.
struct TissueRun {
    std::unique_ptr<khy::TissueSolver> solver;
    std::vector<glm::mat4> frames{ glm::mat4(1.0f) };
    std::vector<glm::vec3> offsets;
    glm::vec3 step(const glm::vec3& at, float dt, const std::vector<khy::JiggleCollider>& colliders = {}) {
        frames[0] = glm::translate(glm::mat4(1.0f), at);
        solver->update(frames, colliders, dt, offsets);
        return offsets.empty() ? glm::vec3(0.0f) : offsets[0];
    }
};

TissueRun tissueRun(khy::TissueKind kind, const khy::TissueZone& zone = {}) {
    TissueRun r;
    r.solver = khy::makeTissueSolver(kind, { zone });
    return r;
}

// Highest |offset.y| while the frame bobs up and down 3.5 cm at 2.7 Hz for 3 s, at `fps`.
float bobPeak(int fps) {
    TissueRun r = tissueRun(khy::TissueKind::Springs);
    float most = 0.0f;
    const int frames = 3 * fps;
    for (int f = 0; f < frames; ++f) {
        const float t = static_cast<float>(f) / static_cast<float>(fps);
        const glm::vec3 o = r.step(glm::vec3(0.0f, 0.035f * std::sin(t * 6.2831853f * 2.7f), 0.0f), 1.0f / static_cast<float>(fps));
        if (t > 1.0f) most = std::max(most, std::abs(o.y));
    }
    return most;
}

} // namespace

TEST(JiggleTissue, KindsHaveNames) {
    for (const khy::TissueKind k : { khy::TissueKind::Springs, khy::TissueKind::Jolt, khy::TissueKind::Femfx }) {
        khy::TissueKind back = khy::TissueKind::Springs;
        ASSERT_TRUE(khy::parseTissueKind(khy::tissueKindName(k), back));
        EXPECT_EQ(back, k);
    }
    khy::TissueKind x;
    EXPECT_FALSE(khy::parseTissueKind("jelly", x));
}

// In the air the body falls and the breasts float up on it; landing throws them down; then they settle where the
// animation puts them.
TEST(JiggleTissue, SpringsFloatInTheAirDropOnLandingAndSettle) {
    TissueRun r = tissueRun(khy::TissueKind::Springs);
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 30; ++f) r.step(glm::vec3(0.0f, 1.0f, 0.0f), dt);
    float y = 1.0f, v = 0.0f, upMost = 0.0f;
    for (int f = 0; f < 24; ++f) { // 0.4 s falling
        v -= 9.81f * dt;
        y += v * dt;
        upMost = std::max(upMost, r.step(glm::vec3(0.0f, y, 0.0f), dt).y);
    }
    EXPECT_GT(upMost, 0.01f) << "falling, the part rises on the body";
    float downMost = 0.0f;
    glm::vec3 last(0.0f);
    for (int f = 0; f < 150; ++f) {
        last = r.step(glm::vec3(0.0f, y, 0.0f), dt); // landed: stopped dead
        if (f < 20) downMost = std::min(downMost, last.y);
    }
    EXPECT_LT(downMost, -0.01f) << "landing throws it down";
    EXPECT_LT(glm::length(last), 0.002f) << "and it settles (2.5 s)";
}

// The same bounce at 30, 60 and 144 frames a second.
TEST(JiggleTissue, SpringsBounceTheSameAtAnyFrameRate) {
    const float a = bobPeak(30), b = bobPeak(60), c = bobPeak(144);
    std::printf("bob peak: 30 fps %.1f mm, 60 fps %.1f mm, 144 fps %.1f mm\n", double(a) * 1000.0, double(b) * 1000.0, double(c) * 1000.0);
    EXPECT_GT(b, 0.01f);
    EXPECT_NEAR(a, b, 0.15f * b);
    EXPECT_NEAR(c, b, 0.15f * b);
}

// Shaken hard every way, it eases into its travel and never past it.
TEST(JiggleTissue, SpringsNeverPassTheirTravel) {
    khy::TissueZone z;
    TissueRun r = tissueRun(khy::TissueKind::Springs, z);
    for (int f = 0; f < 300; ++f) {
        const float t = static_cast<float>(f) / 60.0f;
        const glm::vec3 at(0.2f * std::sin(t * 31.0f), 0.3f * std::sin(t * 23.0f), 0.25f * std::sin(t * 17.0f));
        const glm::vec3 o = r.step(at, 1.0f / 60.0f);
        EXPECT_LE(std::abs(o.x), z.spring.travel.x + 1e-5f);
        EXPECT_LE(std::abs(o.y), z.spring.travel.y + 1e-5f);
        EXPECT_LE(std::abs(o.z), z.spring.travel.z + 1e-5f);
    }
}

// More damping: a bounce dies sooner after the body stops.
TEST(JiggleTissue, SpringsDampingSettlesSooner) {
    auto after = [](float damping) {
        khy::TissueZone z;
        z.spring.damping = glm::vec3(damping);
        TissueRun r = tissueRun(khy::TissueKind::Springs, z);
        float x = 0.0f;
        for (int f = 0; f < 60; ++f) r.step(glm::vec3(x += 0.05f, 0.0f, 0.0f), 1.0f / 60.0f); // 3 m/s across
        float most = 0.0f;
        for (int f = 0; f < 60; ++f) {
            const glm::vec3 o = r.step(glm::vec3(x, 0.0f, 0.0f), 1.0f / 60.0f); // stopped dead
            if (f >= 30) most = std::max(most, glm::length(o));
        }
        return most;
    };
    EXPECT_LT(after(0.6f), 0.5f * after(0.1f));
}

// The contact test: a stick a centimetre into the part's front pushes it in and stops there.
TEST(JiggleTissue, ContactFindsTheDepthAndAStickPushesThePart) {
    khy::TissueZone z;
    khy::JiggleCollider stick;
    stick.radius = 0.015f;
    stick.a = glm::vec3(0.0f, -0.15f, z.half.z + stick.radius - 0.01f);
    stick.b = glm::vec3(0.0f, 0.15f, z.half.z + stick.radius - 0.01f);
    glm::vec3 surface(0.0f), out(0.0f);
    const float depth = khy::tissueContact(glm::mat4(1.0f), glm::vec3(0.0f), z.half, stick, &surface, &out);
    EXPECT_NEAR(depth, 0.01f, 1e-4f);
    EXPECT_NEAR(surface.z, z.half.z, 1e-4f);
    EXPECT_NEAR(out.z, 1.0f, 1e-4f);
    khy::JiggleCollider far = stick;
    far.a.z = far.b.z = 0.5f;
    EXPECT_LT(khy::tissueContact(glm::mat4(1.0f), glm::vec3(0.0f), z.half, far), 0.0f);
    TissueRun r = tissueRun(khy::TissueKind::Springs, z);
    glm::vec3 o(0.0f);
    for (int f = 0; f < 60; ++f) o = r.step(glm::vec3(0.0f), 1.0f / 60.0f, { stick });
    EXPECT_NEAR(o.z, -0.005f, 0.0015f) << "pushed in by its give: half the depth (the other half dents the skin)";
}

// The soft solvers: a body running at 3 m/s that stops dead throws the part forward, and it comes back. FEMFX only
// where the build has it.
TEST(JiggleTissue, SoftBodiesLagAndComeBack) {
    for (const khy::TissueKind kind : { khy::TissueKind::Jolt, khy::TissueKind::Femfx }) {
        std::string why;
        khy::TissueZone z;
        TissueRun r;
        r.solver = khy::makeTissueSolver(kind, { z }, &why);
        if (!r.solver) {
            std::printf("%s: not in this build (%s)\n", khy::tissueKindName(kind), why.c_str());
            continue;
        }
        float x = 0.0f, ahead = 0.0f;
        glm::vec3 o(0.0f);
        for (int f = 0; f < 60; ++f) r.step(glm::vec3(0.0f, 0.0f, x += 0.05f), 1.0f / 60.0f);
        for (int f = 0; f < 180; ++f) {
            o = r.step(glm::vec3(0.0f, 0.0f, x), 1.0f / 60.0f);
            if (f < 30) ahead = std::max(ahead, o.z);
        }
        std::printf("%s: %zu points, thrown %.1f mm forward, %.1f mm left after 3 s, last frame %.3f ms\n", khy::tissueKindName(kind),
                    r.solver->points(), double(ahead) * 1000.0, double(glm::length(o)) * 1000.0, r.solver->lastMs());
        EXPECT_GT(r.solver->points(), 8u);
        EXPECT_GT(ahead, 0.002f) << khy::tissueKindName(kind) << ": stopping dead throws it forward";
        EXPECT_LT(glm::length(o), 0.5f * ahead + 0.001f) << khy::tissueKindName(kind) << ": and it comes back";
    }
}
