// Bone pieces (khy/BonePieces.h): a skinned model cut into one closed piece per bone, and hits judged on them.

#include "khy/BonePieces.h"
#include "khy/DistanceMap.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <vector>

namespace {

khy::RigidWorld::Settings quiet() {
    khy::RigidWorld::Settings s;
    s.threads = 1;
    return s;
}

// An arm along +y from the shoulder at the origin, closed at both ends: thick at the shoulder, thin at the wrist, a
// muscle's belly on one side, flatter than wide.
void armModel(float length, std::vector<glm::vec3>& points, std::vector<uint32_t>& indices, int around = 24, int rings = 48) {
    for (int j = 0; j <= rings; ++j) {
        const float u = float(j) / float(rings);
        const float cap = std::sqrt(std::max(0.0f, 1.0f - std::pow(std::abs(2.0f * u - 1.0f), 8.0f)));
        const float r = glm::mix(0.055f, 0.03f, u) * std::max(cap, 0.02f);
        for (int i = 0; i < around; ++i) {
            const float a = 6.2831853f * float(i) / float(around);
            const float belly = 1.0f + 0.35f * std::exp(-std::pow((u - 0.2f) / 0.1f, 2.0f)) * std::max(0.0f, std::cos(a));
            points.push_back({ r * belly * std::cos(a), u * length, 0.75f * r * std::sin(a) });
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : { a, c, b, b, c, d }) indices.push_back(x);
        }
    // The two ends stay open rings of radius 2% : the cutter closes them.
}

float rayOnTriangles(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const glm::vec3& from, const glm::vec3& dir) {
    float best = -1.0f;
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
        const glm::vec3 a = points[indices[k]], e1 = points[indices[k + 1]] - a, e2 = points[indices[k + 2]] - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-14f) continue;
        const glm::vec3 t = from - a;
        const float u = glm::dot(t, p) / det;
        if (u < 0.0f || u > 1.0f) continue;
        const glm::vec3 q = glm::cross(t, e1);
        const float v = glm::dot(dir, q) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float d = glm::dot(e2, q) / det;
        if (d > 0.0f && (best < 0.0f || d < best)) best = d;
    }
    return best;
}

struct Tally {
    int landed = 0, onSkin = 0, within2cm = 0, through = 0, air = 0;
    float worst = 0.0f;
};

// The same strikes from all round `middle` on what the world holds and on the triangles themselves.
void strike(const khy::RigidWorld& world, const std::vector<glm::vec3>& skin, const std::vector<uint32_t>& indices, const glm::vec3& middle, float reach, float spread,
            int strikes, uint32_t seed, Tally& t) {
    uint32_t rng = seed;
    const auto random01 = [&rng] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    for (int i = 0; i < strikes; ++i) {
        const float a = 6.2831853f * random01(), h = 2.0f * random01() - 1.0f, s = std::sqrt(1.0f - h * h);
        const glm::vec3 from = middle + glm::vec3(s * std::cos(a), h, s * std::sin(a)) * reach;
        const glm::vec3 to = middle + glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) * spread;
        const glm::vec3 dir = glm::normalize(to - from);
        const float truth = rayOnTriangles(skin, indices, from, dir);
        const khy::RigidWorld::RayHit hit = world.raycast(from, dir, reach * 2.0f);
        if (truth < 0.0f) {
            if (hit.hit) ++t.air;
            continue;
        }
        ++t.landed;
        if (!hit.hit) {
            ++t.through;
            continue;
        }
        const float away = std::abs(hit.distance - truth);
        t.worst = std::max(t.worst, away);
        if (away <= 0.005f) ++t.onSkin;
        if (away <= 0.02f) ++t.within2cm;
    }
}

} // namespace

TEST(BonePieces, ATubeIsCutInTwoClosedPieces) {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    armModel(0.6f, points, indices);
    std::vector<int> bone(points.size());
    for (size_t i = 0; i < points.size(); ++i) bone[i] = points[i].y < 0.3f ? 0 : 1;
    const std::vector<khy::BonePiece> pieces = khy::cutBonePieces(points, indices, bone, { -1, 0 });
    ASSERT_EQ(pieces.size(), 2u);
    float volume = 0.0f;
    for (const khy::BonePiece& p : pieces) {
        EXPECT_TRUE(khy::DistanceMap::closed(p.indices)) << "bone " << p.bone;
        EXPECT_EQ(p.caps, 2) << "its own open end and the cut";
        const float v = khy::DistanceMap::volume(p.points, p.indices);
        EXPECT_GT(v, 0.0f) << "wound outward";
        volume += v;
    }
    // Together they hold what the whole arm holds.
    const std::vector<khy::BonePiece> whole = khy::cutBonePieces(points, indices, std::vector<int>(points.size(), 0), { -1 });
    ASSERT_EQ(whole.size(), 1u);
    EXPECT_TRUE(khy::DistanceMap::closed(whole[0].indices));
    EXPECT_NEAR(volume, khy::DistanceMap::volume(whole[0].points, whole[0].indices), 1e-6f);
}

TEST(BonePieces, ASmallBoneGivesItsFacesToItsParent) {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    armModel(0.6f, points, indices);
    std::vector<int> bone(points.size());
    for (size_t i = 0; i < points.size(); ++i) bone[i] = points[i].y < 0.3f ? 0 : points[i].y < 0.57f ? 1 : 2; // bone 2: a fingertip
    khy::BonePieceOptions o;
    o.minTriangles = 200;
    const std::vector<khy::BonePiece> pieces = khy::cutBonePieces(points, indices, bone, { -1, 0, 1 }, o);
    ASSERT_EQ(pieces.size(), 2u);
    EXPECT_EQ(pieces[0].bone, 0);
    EXPECT_EQ(pieces[1].bone, 1);
    for (const khy::BonePiece& p : pieces) EXPECT_TRUE(khy::DistanceMap::closed(p.indices));
}

// An arm skinned to two bones, the skin blending from one to the other over 8 cm at the elbow, bent through three
// poses. The pieces ride the bones; the truth is the skin as the renderer would draw it (blended).
TEST(BonePieces, ABentArm) {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    armModel(0.6f, points, indices);
    const float elbowAt = 0.3f;
    std::vector<int> bone(points.size());
    std::vector<float> fore(points.size()); // how much the forearm moves each point
    for (size_t i = 0; i < points.size(); ++i) {
        fore[i] = std::clamp((points[i].y - (elbowAt - 0.04f)) / 0.08f, 0.0f, 1.0f);
        bone[i] = fore[i] > 0.5f ? 1 : 0;
    }
    const std::vector<khy::BonePiece> pieces = khy::cutBonePieces(points, indices, bone, { -1, 0 });
    ASSERT_EQ(pieces.size(), 2u);
    // The whole arm closed, to draw the truth from (the cutter's caps on a one-bone cut).
    const std::vector<khy::BonePiece> whole = khy::cutBonePieces(points, indices, std::vector<int>(points.size(), 0), { -1 });
    khy::RigidWorld world(quiet());
    khy::BonePieceColliders colliders;
    const glm::mat4 modelToWorld = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.4f, 0.0f)) * glm::mat4_cast(glm::angleAxis(glm::pi<float>() - 0.3f, glm::vec3(1, 0, 0)));
    std::vector<glm::mat4> skin = { glm::mat4(1.0f), glm::mat4(1.0f) };
    colliders.create(world, pieces, modelToWorld, skin, khy::BonePieceUse::Hits);
    ASSERT_EQ(colliders.size(), 2u);
    for (float bend : { 0.0f, 0.8f, 1.6f }) {
        skin[1] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, elbowAt, 0.0f)) * glm::mat4_cast(glm::angleAxis(-bend, glm::vec3(1, 0, 0))) *
                  glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -elbowAt, 0.0f));
        colliders.update(world, modelToWorld, skin, 0.0f);
        world.step(1.0f / 60.0f);
        // The drawn skin: every point blended between its two bones.
        std::vector<glm::vec3> drawn = whole[0].points;
        for (glm::vec3& p : drawn) {
            const float w = std::clamp((p.y - (elbowAt - 0.04f)) / 0.08f, 0.0f, 1.0f);
            p = glm::vec3(modelToWorld * (glm::vec4(p, 1.0f) * (1.0f - w) + skin[1] * glm::vec4(p, 1.0f) * w));
        }
        Tally t;
        const glm::vec3 middle = glm::vec3(modelToWorld * glm::vec4(0.0f, elbowAt, 0.0f, 1.0f));
        strike(world, drawn, whole[0].indices, middle, 1.0f, 0.5f, 1500, 0x00c0ffeeu, t);
        std::printf("[bone pieces] arm bent %.1f rad: of %d strikes that should land, %d on the skin (within 5 mm), %d within 2 cm, worst %.1f cm off, %d went through, %d hit thin air\n",
                    double(bend), t.landed, t.onSkin, t.within2cm, double(t.worst) * 100.0, t.through, t.air);
        EXPECT_GT(t.onSkin, t.landed * (bend == 0.0f ? 97 : 80) / 100);
        EXPECT_GT(t.within2cm, t.landed * 95 / 100);
    }
    // For hits only: a ball dropped on the arm falls through it.
    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.03f;
    ball.position = glm::vec3(modelToWorld * glm::vec4(0.0f, 0.15f, 0.0f, 1.0f)) + glm::vec3(0.0f, 0.3f, 0.0f);
    const auto dropped = world.add(ball);
    for (int i = 0; i < 60; ++i) world.step(1.0f / 60.0f);
    EXPECT_LT(world.position(dropped).y, 0.5f);
    const khy::RigidWorld::RayHit hit = world.raycast(glm::vec3(1.0f, 1.3f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), 3.0f);
    if (hit.hit) {
        EXPECT_GE(colliders.boneOf(hit.body), 0);
    }
    colliders.remove(world);
    EXPECT_EQ(colliders.size(), 0u);
}

// The engine's own body (assets/bodies/vitruvian_voluptuous.glb, CC0): cut by its bones, every piece closed, and
// strikes on the pieces against the model's triangles, at rest and with every bone turned a little.
TEST(BonePieces, AWholeBody) {
    const std::filesystem::path path = std::filesystem::path(KHY_SOURCE_DIR) / "assets/bodies/vitruvian_voluptuous.glb";
    if (!std::filesystem::exists(path)) GTEST_SKIP() << "assets/bodies/vitruvian_voluptuous.glb missing";
    const khy::ModelData model = khy::loadModel(path.string());
    ASSERT_TRUE(model.isSkinned());
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    const std::vector<khy::BonePiece> pieces = khy::cutBonePieces(model);
    const double cutMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
    ASSERT_GT(pieces.size(), 8u);
    size_t faces = 0, open = 0;
    for (const khy::BonePiece& p : pieces) {
        faces += p.indices.size() / 3;
        EXPECT_EQ(p.closed, khy::DistanceMap::closed(p.indices));
        if (!p.closed) {
            ++open;
            std::map<std::pair<uint32_t, uint32_t>, int> use;
            for (size_t k = 0; k + 2 < p.indices.size(); k += 3)
                for (int e = 0; e < 3; ++e) ++use[std::minmax(p.indices[k + size_t(e)], p.indices[k + size_t((e + 1) % 3)])];
            int once = 0, more = 0;
            for (const auto& [edge, n] : use) (n == 1 ? once : n > 2 ? more : once) += n == 2 ? 0 : 1;
            std::printf("[bone pieces] not closed: %s (%zu faces, %d caps): %d edges used once, %d used by more than two faces\n", model.bones[size_t(p.bone)].name.c_str(),
                        p.indices.size() / 3, p.caps, once, more);
        }
    }
    khy::RigidWorld world(quiet());
    khy::BonePieceColliders colliders;
    std::vector<glm::mat4> locals;
    locals.reserve(model.bones.size());
    for (const khy::ModelBone& b : model.bones) locals.push_back(b.localRest);
    std::vector<glm::mat4> skin = khy::computeSkinMatrices(model, locals);
    const auto t1 = Clock::now();
    colliders.create(world, pieces, glm::mat4(1.0f), skin, khy::BonePieceUse::Hits);
    const double bakeMs = std::chrono::duration<double, std::milli>(Clock::now() - t1).count();
    // The same pieces for clothes: an exact shape with an inside each.
    khy::BonePieceColliders dressed;
    const auto t2 = Clock::now();
    dressed.create(world, pieces, glm::mat4(1.0f), skin, khy::BonePieceUse::ClothAndHair);
    const double clothMs = std::chrono::duration<double, std::milli>(Clock::now() - t2).count();
    std::printf("[bone pieces] %s: %zu bones, %zu triangles -> %zu pieces (%zu faces with caps), %zu not closed; cut %.1f ms, shapes for hits %.0f ms, shapes for cloth and hair %.0f ms (%zu)\n",
                path.filename().string().c_str(), model.bones.size(), model.triangleCount(), pieces.size(), faces, open, cutMs, bakeMs, clothMs, dressed.size());
    EXPECT_LE(open, 1u); // this model has one edge three faces share, on a finger
    EXPECT_EQ(dressed.size(), pieces.size() - open);
    EXPECT_EQ(colliders.size(), pieces.size());
    // The drawn skin in a pose: every vertex by its weights.
    std::vector<uint32_t> indices;
    std::vector<const khy::ModelVertex*> vertices;
    for (const khy::ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        const uint32_t base = uint32_t(vertices.size());
        for (const khy::ModelVertex& v : mesh.vertices) vertices.push_back(&v);
        for (uint32_t i : mesh.indices) indices.push_back(base + i);
    }
    const glm::vec3 middle = (model.boundsMin + model.boundsMax) * 0.5f;
    const float size = glm::length(model.boundsMax - model.boundsMin);
    for (int pose = 0; pose < 2; ++pose) {
        if (pose == 1) { // every bone turned by up to 0.25 rad about its own axes
            uint32_t rng = 0x5eed1234u;
            const auto random11 = [&rng] {
                rng = rng * 1664525u + 1013904223u;
                return float(rng >> 8) / float(1u << 23) - 1.0f;
            };
            for (size_t b = 1; b < locals.size(); ++b)
                locals[b] = model.bones[b].localRest * glm::mat4_cast(glm::quat(glm::vec3(random11(), random11(), random11()) * 0.25f));
            skin = khy::computeSkinMatrices(model, locals);
        }
        colliders.update(world, glm::mat4(1.0f), skin, 0.0f);
        world.step(1.0f / 60.0f);
        std::vector<glm::vec3> drawn(vertices.size());
        for (size_t i = 0; i < vertices.size(); ++i) {
            const khy::ModelVertex& v = *vertices[i];
            glm::vec4 p(0.0f);
            for (int k = 0; k < 4; ++k)
                if (v.weights[k] > 0.0f) p += skin[v.joints[k]] * glm::vec4(v.position, 1.0f) * v.weights[k];
            drawn[i] = glm::vec3(p);
        }
        Tally t;
        strike(world, drawn, indices, middle, size, size * 0.5f, 600, 0x0badf00du, t);
        std::printf("[bone pieces] whole body, %s: of %d strikes that should land, %d on the skin (within 5 mm), %d within 2 cm, worst %.1f cm off, %d went through, %d hit thin air\n",
                    pose == 0 ? "rest pose" : "every bone turned", t.landed, t.onSkin, t.within2cm, double(t.worst) * 100.0, t.through, t.air);
        EXPECT_GT(t.within2cm, t.landed * (pose == 0 ? 95 : 85) / 100);
        EXPECT_LT(t.through, t.landed / 20 + 1);
    }
}
