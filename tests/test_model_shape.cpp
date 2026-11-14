#include "kke/ModelShape.h"

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <utility>

// Task 133h: where a torch's head and a floor tile's walking face are, from
// the vertices, not the box (kke/ModelShape.h).

namespace {

// An axis-aligned box as 12 triangles, normals outward (counter-clockwise seen from outside).
void addBox(kke::ModelMesh& m, glm::vec3 lo, glm::vec3 hi) {
    const auto base = static_cast<uint32_t>(m.vertices.size());
    for (int i = 0; i < 8; ++i) {
        kke::ModelVertex v;
        v.position = { (i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z };
        m.vertices.push_back(v);
    }
    const uint32_t q[6][4] = { { 0, 2, 6, 4 }, { 1, 5, 7, 3 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 6, 7, 5 } };
    const glm::vec3 mid = (lo + hi) * 0.5f;
    for (const auto& f : q) {
        const glm::vec3 a = m.vertices[base + f[0]].position, b = m.vertices[base + f[1]].position, c = m.vertices[base + f[2]].position;
        const bool outward = glm::dot(glm::cross(b - a, c - a), (a + c) * 0.5f - mid) > 0.0f;
        const uint32_t order[6] = { f[0], f[1], f[2], f[0], f[2], f[3] };
        for (int k = 0; k < 6; ++k) m.indices.push_back(base + order[outward ? k : 5 - k]);
    }
}

kke::ModelData model(std::initializer_list<std::pair<glm::vec3, glm::vec3>> boxes) {
    kke::ModelData d;
    kke::ModelMesh m;
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const auto& [lo, hi] : boxes) {
        addBox(m, lo, hi);
        d.boundsMin = glm::min(d.boundsMin, lo);
        d.boundsMax = glm::max(d.boundsMax, hi);
    }
    d.meshes.push_back(std::move(m));
    return d;
}

} // namespace

TEST(ModelShape, AWallTorchsHeadIsOverItsStickNotTheBoxMiddle) {
    // A stick 0.6 m tall at x = 0.3 and a bracket reaching back to the wall at x = 0 low down.
    const kke::ModelData d = model({ { { 0.27f, 0.0f, -0.03f }, { 0.33f, 0.6f, 0.03f } }, { { 0.0f, 0.1f, -0.02f }, { 0.3f, 0.14f, 0.02f } } });
    const glm::vec3 head = kke::modelCentreAt(d, 0.9f, 1.0f);
    EXPECT_NEAR(head.x, 0.30f, 1e-4f); // the box's middle would be 0.165: 13 cm off the stick
    EXPECT_NEAR(head.z, 0.0f, 1e-4f);
    EXPECT_NEAR(head.y, 0.6f, 1e-4f);
}

TEST(ModelShape, ABandWithNoVertexFallsBackToTheBox) {
    const kke::ModelData d = model({ { { 0.0f, 0.0f, 0.0f }, { 1.0f, 2.0f, 1.0f } } });
    const glm::vec3 p = kke::modelCentreAt(d, 0.4f, 0.6f); // only corners at 0 and 2 m
    EXPECT_NEAR(p.x, 0.5f, 1e-5f);
    EXPECT_NEAR(p.y, 1.0f, 1e-5f);
    EXPECT_NEAR(p.z, 0.5f, 1e-5f);
}

TEST(ModelShape, AFlatTilesWalkTopIsItsTop) {
    const kke::ModelData d = model({ { { -2.0f, 0.0f, -2.0f }, { 2.0f, 0.12f, 2.0f } } });
    EXPECT_NEAR(kke::modelWalkTop(d), 0.12f, 1e-5f);
}

TEST(ModelShape, APebbleDoesNotLiftTheWalkTop) {
    // A 4 x 4 m slab 0.1 m thick with a 10 cm pebble on it: the box's top is 0.2, the floor 0.1.
    const kke::ModelData d = model({ { { -2.0f, 0.0f, -2.0f }, { 2.0f, 0.1f, 2.0f } }, { { 0.0f, 0.1f, 0.0f }, { 0.1f, 0.2f, 0.1f } } });
    EXPECT_NEAR(d.boundsMax.y, 0.2f, 1e-5f);
    EXPECT_NEAR(kke::modelWalkTop(d), 0.1f, 1e-5f);
}

TEST(ModelShape, NoUpwardFacesGivesTheBoxTop) {
    kke::ModelData d;
    d.boundsMax = glm::vec3(1.0f, 0.5f, 1.0f);
    EXPECT_FLOAT_EQ(kke::modelWalkTop(d), 0.5f);
}
