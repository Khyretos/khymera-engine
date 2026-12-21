#include <gtest/gtest.h>

#include <cmath>

#include "khy/BodyClipping.h"
#include "khy/Hitboxes.h"

#include <glm/gtc/matrix_transform.hpp>

using namespace khy;

namespace {

// A stick person, skinned: a spine (root at the hips, up 0.5 m), an arm out to the side from its top (shoulder,
// upper arm, forearm), and a leg down from the hips. Each bone gets a ring of vertices round its segment.
ModelData stickPerson() {
    ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
        return int(m.bones.size()) - 1;
    };
    const int hips = bone("pelvis", -1, { 0, 1, 0 });
    const int spine = bone("spine", hips, { 0, 0, 0 });
    const int chest = bone("chest", spine, { 0, 0.5f, 0 });
    const int clav = bone("clavicle", chest, { 0, 0, 0 });
    const int upper = bone("upperarm", clav, { 0.1f, 0, 0 });
    const int fore = bone("lowerarm", upper, { 0.2f, 0, 0 });
    bone("hand", fore, { 0.3f, 0, 0 });
    const int thigh = bone("thigh", hips, { 0.1f, 0, 0 });
    bone("calf", thigh, { 0, -0.45f, 0 });
    // Bind: geometry space is model space at rest, so inverseBind = inverse(rest world).
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[size_t(p)] * m.bones[b].localRest : m.bones[b].localRest;
        m.bones[b].inverseBind = glm::inverse(world[b]);
    }
    ModelMesh mesh;
    mesh.skinned = true;
    auto ring = [&](int b, glm::vec3 from, glm::vec3 to, float r) {
        const glm::vec3 axis = glm::normalize(to - from);
        const glm::vec3 side = std::abs(axis.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 u = glm::normalize(glm::cross(axis, side)), w = glm::cross(axis, u);
        for (int k = 0; k <= 4; ++k)
            for (int a = 0; a < 8; ++a) {
                const float t = float(k) / 4.0f, ang = float(a) * 0.785398f;
                ModelVertex v;
                v.position = from + (to - from) * t + (u * std::cos(ang) + w * std::sin(ang)) * r;
                v.joints = glm::uvec4(unsigned(b), 0, 0, 0);
                v.weights = glm::vec4(1, 0, 0, 0);
                mesh.vertices.push_back(v);
            }
    };
    auto at = [&](int b) { return glm::vec3(world[size_t(b)][3]); };
    ring(spine, at(spine), at(chest), 0.15f);
    ring(upper, at(upper), at(fore), 0.05f);
    ring(fore, at(fore), at(fore) + glm::vec3(0.3f, 0, 0), 0.04f);
    ring(thigh, at(thigh), at(thigh + 1), 0.07f);
    m.meshes.push_back(mesh);
    (void)clav;
    return m;
}

std::vector<glm::mat4> pose(const ModelData& m, const std::vector<glm::mat4>& locals) {
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[size_t(p)] * locals[b] : locals[b];
    }
    return world;
}

std::vector<glm::mat4> restLocals(const ModelData& m) {
    std::vector<glm::mat4> l;
    l.reserve(m.bones.size());
    for (const ModelBone& b : m.bones) l.push_back(b.localRest);
    return l;
}

} // namespace

TEST(BodyClipping, SegmentsThatCrossAreZeroApartAndParallelOnesTheirGap) {
    glm::vec3 c1, c2;
    EXPECT_NEAR(closestSegmentPoints({ -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, c1, c2), 0.0f, 1e-6f);
    EXPECT_NEAR(closestSegmentPoints({ 0, 0, 0 }, { 1, 0, 0 }, { 0, 2, 0 }, { 1, 2, 0 }, c1, c2), 4.0f, 1e-5f);
    EXPECT_NEAR(closestSegmentPoints({ 0, 0, 0 }, { 1, 0, 0 }, { 3, 0, 0 }, { 4, 0, 0 }, c1, c2), 4.0f, 1e-5f);
}

TEST(BodyClipping, CapsulesComeFromTheSkinAndBonesWithoutVerticesGetNone) {
    const ModelData m = stickPerson();
    const BodyCapsules body = measureBodyCapsules(m, 24);
    ASSERT_EQ(body.size(), 4u); // spine, upper arm, forearm, thigh
    for (const BodyCapsule& c : body.capsules) {
        const std::string& name = m.bones[size_t(c.bone)].name;
        if (name == "spine") {
            EXPECT_NEAR(c.radius, 0.15f, 0.01f);
        } else if (name == "upperarm") {
            EXPECT_NEAR(c.radius, 0.05f, 0.01f);
        } else if (name == "lowerarm") {
            EXPECT_NEAR(glm::length(c.tip), 0.3f, 0.01f); // to its hand
        }
    }
}

TEST(BodyClipping, TheRestPoseDoesNotClipButAnArmFoldedIntoTheChestDoes) {
    const ModelData m = stickPerson();
    const BodyCapsules body = measureBodyCapsules(m, 24);
    std::vector<glm::mat4> locals = restLocals(m);
    EXPECT_TRUE(findBodyClipping(body, pose(m, locals)).empty());
    // The forearm turned back across the chest (180 degrees about up): it runs through the spine's capsule.
    const int fore = m.findBone("lowerarm");
    locals[size_t(fore)] = locals[size_t(fore)] * glm::rotate(glm::mat4(1.0f), glm::radians(-150.0f), glm::vec3(0, 0, 1));
    const auto clips = findBodyClipping(body, pose(m, locals));
    ASSERT_FALSE(clips.empty());
    EXPECT_EQ(m.bones[size_t(clips[0].b)].name == "lowerarm" || m.bones[size_t(clips[0].a)].name == "lowerarm", true);
    EXPECT_GT(clips[0].share, 0.25f);
}

TEST(BodyClipping, NeighboursNeverCountAndAScaledCharacterClipsTheSame) {
    const ModelData m = stickPerson();
    const BodyCapsules body = measureBodyCapsules(m, 24);
    std::vector<glm::mat4> locals = restLocals(m);
    // The upper arm folded flat onto the forearm's place: they are neighbours, so nothing.
    const int fore = m.findBone("lowerarm");
    locals[size_t(fore)] = locals[size_t(fore)] * glm::rotate(glm::mat4(1.0f), glm::radians(170.0f), glm::vec3(0, 0, 1));
    for (const BodyClip& c : findBodyClipping(body, pose(m, locals)))
        EXPECT_FALSE((m.bones[size_t(c.a)].name == "upperarm" && m.bones[size_t(c.b)].name == "lowerarm"));
    // The chest clip, drawn at 100 times the size (a model in centimetres): the same share.
    locals = restLocals(m);
    locals[size_t(fore)] = locals[size_t(fore)] * glm::rotate(glm::mat4(1.0f), glm::radians(-150.0f), glm::vec3(0, 0, 1));
    std::vector<glm::mat4> big = pose(m, locals);
    for (glm::mat4& w : big) w = glm::scale(glm::mat4(1.0f), glm::vec3(100.0f)) * w;
    const auto small = findBodyClipping(body, pose(m, locals)), large = findBodyClipping(body, big);
    ASSERT_EQ(small.size(), large.size());
    ASSERT_FALSE(small.empty());
    EXPECT_NEAR(small[0].share, large[0].share, 1e-3f);
}
