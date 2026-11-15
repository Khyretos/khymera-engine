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

// Task 133j: TorchStick_01 showed nothing in the hand. A piece that lies on its side in its file is
// held by its long side, the wide end (the head) up; an upright one is held as before.
TEST(ModelShape, ALyingTorchIsHeldByItsLongSideHeadUp) {
    // A stick 0.8 m long along -z, 4 cm thick, its head (a 12 cm block) at z = -0.8.
    const kke::ModelData d = model({ { { -0.02f, 0.0f, -0.7f }, { 0.02f, 0.04f, 0.0f } }, { { -0.06f, -0.04f, -0.8f }, { 0.06f, 0.08f, -0.68f } } });
    const kke::HeldShape s = kke::modelHeldShape(d, 0.3f);
    ASSERT_TRUE(s.turned);
    EXPECT_NEAR(s.up.z, -1.0f, 1e-5f); // handle -> head
    EXPECT_NEAR(s.length, 0.8f, 1e-4f);
    // The grip's y runs along the stick, 0.3 of the way from the handle's end (z = 0) to the head.
    const glm::vec3 gripY = glm::normalize(glm::vec3(s.grip[1]));
    EXPECT_NEAR(gripY.z, -1.0f, 1e-4f);
    EXPECT_NEAR(s.grip[3].z, -0.24f, 1e-3f);
    EXPECT_NEAR(s.grip[3].x, 0.0f, 1e-3f);
    EXPECT_NEAR(s.grip[3].y, 0.02f, 1e-3f); // no vertex at the grip here: the turned box's middle
    // The flame's place: the head's far end, on its middle.
    EXPECT_NEAR(s.top.z, -0.8f, 1e-4f);
    EXPECT_NEAR(s.top.x, 0.0f, 1e-3f);
    EXPECT_NEAR(s.top.y, 0.02f, 1e-3f);
}

TEST(ModelShape, AnUprightTorchIsHeldAsItStands) {
    // The wall torch of the test above: taller than it is deep, so it stays as it is.
    const kke::ModelData d = model({ { { 0.27f, 0.0f, -0.03f }, { 0.33f, 0.6f, 0.03f } }, { { 0.0f, 0.1f, -0.02f }, { 0.3f, 0.14f, 0.02f } } });
    const kke::HeldShape s = kke::modelHeldShape(d, 0.3f);
    EXPECT_FALSE(s.turned);
    EXPECT_NEAR(s.up.y, 1.0f, 1e-6f);
    EXPECT_NEAR(s.grip[3].y, 0.18f, 1e-4f);
    EXPECT_NEAR(s.grip[1].y, 1.0f, 1e-6f);
    EXPECT_NEAR(s.top.x, 0.30f, 1e-4f);
    EXPECT_NEAR(s.top.y, 0.6f, 1e-4f);
}

// Task 133k: a wall torch (SM_Prop_Torch_Ornate_02) comes with its wall plate and bracket; held,
// they stuck out of the fist as a grey block in the hand camera's face.
TEST(ModelShape, AWallTorchIsCarriedWithoutItsPlateAndBracket) {
    // A stick at z = 0.36 with a basket on top, an arm from the wall reaching the stick, a wall plate at z = -0.15.
    const kke::ModelData d = model({ { { -0.02f, 0.0f, 0.34f }, { 0.02f, 0.75f, 0.38f } },     // stick
                                     { { -0.08f, 0.75f, 0.28f }, { 0.08f, 0.9f, 0.44f } },     // basket (the top)
                                     { { -0.02f, 0.3f, -0.15f }, { 0.02f, 0.34f, 0.36f } },    // arm, its end in the stick
                                     { { -0.12f, 0.15f, -0.18f }, { 0.12f, 0.5f, -0.12f } } }); // wall plate
    const kke::HeldTrim t = kke::modelHeldTrim(d);
    ASSERT_TRUE(t.trimmed);
    EXPECT_EQ(t.islands, 4u);
    EXPECT_EQ(t.islandsDropped, 2u);
    EXPECT_EQ(t.trianglesDropped, 24u);
    EXPECT_LT(t.droppedCentre.z, 0.2f);
    // What is left is the stick and the basket: its box, and the grip and head found on it.
    EXPECT_NEAR(t.model.boundsMin.z, 0.28f, 1e-5f);
    EXPECT_NEAR(t.model.boundsMax.z, 0.44f, 1e-5f);
    EXPECT_EQ(t.model.triangleCount(), 24u);
    const kke::HeldShape s = kke::modelHeldShape(t.model, 0.3f);
    EXPECT_NEAR(s.grip[3].z, 0.36f, 1e-4f);
    EXPECT_NEAR(s.head.z, 0.36f, 1e-4f);
    EXPECT_NEAR(s.head.y, 0.9f, 0.1f * 0.9f);
    // The whole piece (as before) would grip between the stick and the arm's middle.
    EXPECT_LT(kke::modelHeldShape(d, 0.3f).grip[3].z, 0.3f);
}

TEST(ModelShape, ATorchInOnePieceOrAPlainStickIsLeftWhole) {
    EXPECT_FALSE(kke::modelHeldTrim(model({ { { -0.02f, 0.0f, -0.02f }, { 0.02f, 1.3f, 0.02f } } })).trimmed);
    // A stick and a basket as two pieces: both on the axis, both stay.
    const kke::HeldTrim t = kke::modelHeldTrim(model({ { { -0.02f, 0.0f, -0.02f }, { 0.02f, 0.7f, 0.02f } },
                                                       { { -0.08f, 0.7f, -0.08f }, { 0.08f, 0.8f, 0.08f } } }));
    EXPECT_FALSE(t.trimmed);
    EXPECT_EQ(t.islands, 2u);
}

TEST(ModelShape, ALeaningWallTorchKeepsItsWholeStick) {
    // One island leaning 25 degrees out from the wall (a stick of joined segments) and a wall plate:
    // the axis follows the lean, so a stick piece far below the head stays.
    kke::ModelData d;
    kke::ModelMesh m;
    const float lean = 0.466f; // tan(25 degrees)
    // Basket + stick as one island: quads sharing vertices along the lean.
    for (int i = 0; i <= 8; ++i) {
        const float y = 0.1f * float(i), z = lean * y;
        const float w = i == 8 ? 0.08f : 0.02f;
        for (const glm::vec2 c : { glm::vec2(-w, -w), glm::vec2(w, -w), glm::vec2(w, w), glm::vec2(-w, w) }) {
            kke::ModelVertex v;
            v.position = { c.x, y, z + c.y };
            m.vertices.push_back(v);
        }
        if (i == 0) continue;
        const auto b = static_cast<uint32_t>(4 * (i - 1));
        for (uint32_t k = 0; k < 4; ++k) {
            const uint32_t a0 = b + k, a1 = b + (k + 1) % 4, c0 = a0 + 4, c1 = a1 + 4;
            m.indices.insert(m.indices.end(), { a0, a1, c1, a0, c1, c0 });
        }
    }
    const size_t stickTris = m.indices.size() / 3;
    addBox(m, { -0.1f, 0.1f, -0.25f }, { 0.1f, 0.4f, -0.2f }); // the wall plate
    d.meshes.push_back(std::move(m));
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const kke::ModelVertex& v : d.meshes[0].vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const kke::HeldTrim t = kke::modelHeldTrim(d);
    ASSERT_TRUE(t.trimmed);
    EXPECT_EQ(t.islandsDropped, 1u);
    EXPECT_EQ(t.model.triangleCount(), stickTris);
}
