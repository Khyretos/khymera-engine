#include "khy/BodyProxies.h"
#include "khy/Cloth.h"
#include "khy/Human.h"
#include "khy/HumanPack.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

// Body proxies (khy/BodyProxies.h) on MakeHuman's CC0 body: a capsule per
// bone that moves enough skin, sitting about on the skin, following the
// bones as they turn, and holding cloth up.

namespace {

const khy::HumanPack& pack() {
    static const khy::HumanPack p = [] {
        namespace fs = std::filesystem;
        const fs::path path = fs::path(KHY_SOURCE_DIR) / "assets/humans/makehuman.kkhpack";
        return fs::exists(path) ? khy::HumanPack::load(path.string()) : khy::HumanPack{};
    }();
    return p;
}

#define NEED_PACK()                                                                                                    \
    if (pack().positions().empty()) GTEST_SKIP() << "assets/humans/makehuman.kkhpack missing"

int boneNamed(const khy::ModelData& m, const std::string& part) {
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (m.bones[i].name.find(part) != std::string::npos) return int(i);
    return -1;
}

float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + t * ab));
}

// Share of the bone's own skin vertices (posed by `skin`) inside its proxy.
float inside(const khy::ModelData& m, const khy::BodyProxy& proxy, const std::vector<glm::mat4>& skin) {
    glm::vec3 a, b;
    khy::placeBodyProxy(proxy, glm::mat4(1.0f), skin, a, b);
    size_t in = 0, all = 0;
    for (const khy::ModelMesh& mesh : m.meshes) {
        if (!mesh.skinned) continue;
        for (const khy::ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            if (int(v.joints[best]) != proxy.bone || v.weights[best] < 0.5f) continue;
            glm::vec3 p, n;
            khy::skinVertex(v, skin, p, n);
            ++all;
            if (segmentDistance(p, a, b) <= proxy.radius + 0.005f) ++in;
        }
    }
    return all ? float(in) / float(all) : 0.0f;
}

std::vector<glm::mat4> restLocals(const khy::ModelData& m) {
    std::vector<glm::mat4> l;
    l.reserve(m.bones.size());
    for (const khy::ModelBone& b : m.bones) l.push_back(b.localRest);
    return l;
}

} // namespace

TEST(BodyProxies, FitTheBodyBoneByBone) {
    NEED_PACK();
    khy::Human h(pack());
    const khy::Human::Bake bake = h.bake();
    const std::vector<khy::BodyProxy> proxies = khy::fitBodyProxies(bake.model);
    std::printf("%zu proxies on %zu bones\n", proxies.size(), bake.model.bones.size());
    ASSERT_GE(proxies.size(), 12u);
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(bake.model, restLocals(bake.model));
    bool upperArm = false;
    for (const khy::BodyProxy& p : proxies) {
        EXPECT_GE(p.radius, 0.012f);
        EXPECT_LT(p.radius, 0.25f) << bake.model.bones[size_t(p.bone)].name;
        if (bake.model.bones[size_t(p.bone)].name.find("upperarm") != std::string::npos) upperArm = true;
        // About on the skin: most of the bone's skin inside, not all of it (a bulge's capsule covers only its clump).
        if (p.bulge) continue;
        const float share = inside(bake.model, p, skin);
        EXPECT_GT(share, 0.6f) << bake.model.bones[size_t(p.bone)].name;
    }
    EXPECT_TRUE(upperArm);
}

TEST(BodyProxies, FollowTheBones) {
    NEED_PACK();
    khy::Human h(pack());
    const khy::Human::Bake bake = h.bake();
    const std::vector<khy::BodyProxy> proxies = khy::fitBodyProxies(bake.model);
    const int arm = boneNamed(bake.model, "upperarm");
    ASSERT_GE(arm, 0);
    std::vector<glm::mat4> locals = restLocals(bake.model);
    locals[size_t(arm)] = locals[size_t(arm)] * glm::rotate(glm::mat4(1.0f), 1.0f, glm::vec3(0, 0, 1));
    const std::vector<glm::mat4> rest = khy::computeSkinMatrices(bake.model, restLocals(bake.model));
    const std::vector<glm::mat4> posed = khy::computeSkinMatrices(bake.model, locals);
    for (const khy::BodyProxy& p : proxies) {
        if (p.bone != arm) continue;
        glm::vec3 a0, b0, a1, b1;
        khy::placeBodyProxy(p, glm::mat4(1.0f), rest, a0, b0);
        khy::placeBodyProxy(p, glm::mat4(1.0f), posed, a1, b1);
        EXPECT_GT(glm::length(b1 - b0) + glm::length(a1 - a0), 0.02f) << "the arm turned, its capsule should have";
        EXPECT_NEAR(glm::length(b1 - a1), glm::length(b0 - a0), 1e-3f) << "moved as one piece";
        EXPECT_GT(inside(bake.model, p, posed), 0.6f) << "still round the turned arm";
    }
}

TEST(BodyProxies, HoldClothUpOnTheShoulders) {
    NEED_PACK();
    khy::Human h(pack());
    const khy::Human::Bake bake = h.bake();
    const std::vector<khy::BodyProxy> proxies = khy::fitBodyProxies(bake.model);
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    khy::RigidWorld::BodyDesc floor;
    floor.motion = khy::RigidWorld::Motion::Static;
    floor.halfExtents = glm::vec3(5.0f, 0.05f, 5.0f);
    floor.position = glm::vec3(0.0f, bake.model.boundsMin.y - 0.05f, 0.0f);
    w.add(floor);
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(bake.model, restLocals(bake.model));
    khy::BodyProxyColliders colliders;
    colliders.create(w, proxies, glm::mat4(1.0f), skin);
    EXPECT_EQ(colliders.size(), proxies.size());
    // A sheet dropped over the head and shoulders, like a poncho.
    const float top = bake.model.boundsMax.y;
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0.0f, top + 0.1f, 0.0f), 0.9f, 0.9f, 20, 20, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    d.fabric = khy::clothFabric("cotton");
    const auto id = w.addCloth(d);
    // Every step: no vertex of the sheet deeper in a capsule than a centimetre.
    std::vector<glm::vec3> a(proxies.size()), b(proxies.size());
    for (size_t k = 0; k < proxies.size(); ++k) khy::placeBodyProxy(proxies[k], glm::mat4(1.0f), skin, a[k], b[k]);
    float deepest = 0.0f, highestAtOneSecond = 0.0f;
    std::vector<glm::vec3> p;
    for (int i = 0; i < 120; ++i) {
        colliders.update(w, glm::mat4(1.0f), skin, 1.0f / 60.0f);
        w.step(1.0f / 60.0f);
        w.clothPositions(id, p);
        for (const glm::vec3& v : p)
            for (size_t k = 0; k < proxies.size(); ++k) deepest = std::max(deepest, proxies[k].radius - segmentDistance(v, a[k], b[k]));
        if (i == 59)
            for (const glm::vec3& v : p) highestAtOneSecond = std::max(highestAtOneSecond, v.y - bake.model.boundsMin.y);
    }
    const float height = top - bake.model.boundsMin.y;
    std::printf("after a second the sheet's top is %.2f m over the floor (the body %.2f m tall); deepest into a capsule %.1f mm\n", static_cast<double>(highestAtOneSecond), static_cast<double>(height),
                static_cast<double>(1000.0f * deepest));
    EXPECT_GT(highestAtOneSecond, 0.9f * height) << "the sheet should lie on the head and shoulders, not fall through them";
    EXPECT_LT(deepest, 0.01f) << "cloth went into the body";
    colliders.remove(w);
    EXPECT_EQ(colliders.size(), 0u);
}

// G642 round 2 (BUILD P15, 23ff9c932: the T-shirt went into the UBC woman's chest): the skin standing out of a bone's
// capsule (her breasts, on spine_03) gets capsules of its own, so cloth meets it. Off: KHY_OPTION_BODY_PROXY_BULGES=off.
TEST(BodyProxies, BulgesGetTheirOwnCapsules) {
    namespace fs = std::filesystem;
    const fs::path file = fs::path(KHY_SOURCE_DIR) / "assets/bodies/ubc_female/Superhero_Female_FullBody.fbx";
    if (!fs::exists(file)) GTEST_SKIP() << file;
    const khy::ModelData m = khy::loadModel(file.string());
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(m, restLocals(m));
    const int chest = boneNamed(m, "spine_03");
    ASSERT_GE(chest, 0);
    // The share of the chest's skin within 5 mm of any of the chest's capsules.
    auto covered = [&](const std::vector<khy::BodyProxy>& proxies, int* bulges) {
        std::vector<std::pair<glm::vec3, glm::vec3>> ends;
        std::vector<float> radii;
        *bulges = 0;
        for (const khy::BodyProxy& p : proxies) {
            if (p.bone != chest) continue;
            glm::vec3 a, b;
            khy::placeBodyProxy(p, glm::mat4(1.0f), skin, a, b);
            ends.emplace_back(a, b);
            radii.push_back(p.radius);
            if (p.bulge) ++*bulges;
        }
        size_t in = 0, all = 0;
        for (const khy::ModelMesh& mesh : m.meshes) {
            if (!mesh.skinned) continue;
            for (const khy::ModelVertex& v : mesh.vertices) {
                int best = 0;
                for (int k = 1; k < 4; ++k)
                    if (v.weights[k] > v.weights[best]) best = k;
                if (int(v.joints[best]) != chest || v.weights[best] < 0.5f) continue;
                glm::mat4 s(0.0f);
                for (int k = 0; k < 4; ++k)
                    if (v.weights[k] > 0.0f && v.joints[k] < skin.size()) s += v.weights[k] * skin[v.joints[k]];
                const glm::vec3 p(s * glm::vec4(v.position, 1.0f));
                ++all;
                for (size_t k = 0; k < ends.size(); ++k)
                    if (segmentDistance(p, ends[k].first, ends[k].second) <= radii[k] + 0.005f) {
                        ++in;
                        break;
                    }
            }
        }
        return all ? float(in) / float(all) : 0.0f;
    };
    khy::BodyProxyOptions old;
    old.bulgeMargin = 0.0f;
    int bulgesBefore = 0, bulgesAfter = 0;
    const float before = covered(khy::fitBodyProxies(m, old), &bulgesBefore);
    const char* off = std::getenv("KHY_OPTION_BODY_PROXY_BULGES");
    const float after = covered(khy::fitBodyProxies(m), &bulgesAfter);
    std::printf("chest skin covered: %.0f%% with its one capsule, %.0f%% with %d bulge capsule(s)\n", double(100.0f * before),
                double(100.0f * after), bulgesAfter);
    EXPECT_EQ(bulgesBefore, 0);
    if (off && std::string(off) == "off") GTEST_SKIP() << "KHY_OPTION_BODY_PROXY_BULGES=off";
    EXPECT_GE(bulgesAfter, 2) << "one for each breast";
    // On the UBC woman: 45% with the one capsule, 68% with the bulges (cloud, 23ff9c932); the rest is under the capsules.
    EXPECT_GT(after, before + 0.15f);
}
