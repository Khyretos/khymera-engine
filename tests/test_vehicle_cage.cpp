// A car body on a cage that bends like sheet metal, and doors and bumpers that come off (khy/VehicleCage.h,
// khy/VehicleParts.h; task 200 step 2): the cage's held and free corners, a push that stays bent where it landed and
// nowhere else, the body riding on the cage, and the parts found on a plain shell, harmed, hung and torn off.
#include "khy/VehicleCage.h"
#include "khy/VehicleFlex.h"
#include "khy/VehicleParts.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

// A car-sized box from `lo` to `hi`, each face its own four corners, counter-clockwise seen from outside.
khy::ModelData shell(const glm::vec3& lo, const glm::vec3& hi, const std::string& name = "SM_Veh_Car_Body") {
    const glm::vec3 c[8] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    const int faces[6][4] = { { 4, 5, 6, 7 }, { 1, 0, 3, 2 }, { 5, 1, 2, 6 }, { 0, 4, 7, 3 }, { 3, 7, 6, 2 }, { 0, 1, 5, 4 } };
    khy::ModelData m;
    m.meshes.resize(1);
    m.meshes[0].name = name;
    for (const auto& f : faces) {
        auto at = [&](int k) { return lo + c[f[k]] * (hi - lo); };
        const glm::vec3 n = glm::normalize(glm::cross(at(1) - at(0), at(3) - at(0)));
        const uint32_t first = static_cast<uint32_t>(m.meshes[0].vertices.size());
        for (int k = 0; k < 4; ++k) {
            khy::ModelVertex v;
            v.position = at(k);
            v.normal = n;
            m.meshes[0].vertices.push_back(v);
        }
        m.meshes[0].indices.insert(m.meshes[0].indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
    }
    m.boundsMin = lo;
    m.boundsMax = hi;
    return m;
}

const glm::vec3 kLo(-0.9f, 0.25f, -2.2f), kHi(0.9f, 1.45f, 2.2f); // a saloon: 1.8 wide, 1.2 high, 4.4 long

khy::VehicleShape saloon() {
    khy::VehicleShape s;
    s.min = kLo;
    s.max = kHi;
    for (const float x : { 0.8f, -0.8f })
        for (const float z : { 1.4f, -1.4f }) {
            s.wheels.push_back(glm::vec3(x, 0.35f, z));
            s.radius.push_back(0.35f);
        }
    return s;
}

// The free corner nearest `p`.
size_t freeNear(const khy::VehicleCage& cage, const glm::vec3& p) {
    size_t best = 0;
    float bestD = 1e9f;
    for (size_t v = 0; v < cage.tets.vertices.size(); ++v) {
        if (cage.held[v]) continue;
        const float d = glm::length(cage.tets.vertices[v] - p);
        if (d < bestD) { bestD = d; best = v; }
    }
    return best;
}

const khy::VehiclePart* named(const std::vector<khy::VehiclePart>& parts, const std::string& name) {
    for (const khy::VehiclePart& p : parts)
        if (p.name == name) return &p;
    return nullptr;
}

} // namespace

TEST(VehicleCage, TheCageHoldsItsInsideAndFloorAndFreesItsSkin) {
    const khy::VehicleCage cage = khy::buildVehicleCage(shell(kLo, kHi), 1.0f);
    ASSERT_FALSE(cage.empty());
    ASSERT_EQ(cage.held.size(), cage.tets.vertices.size());
    EXPECT_GT(cage.freeCorners(), 20u);
    EXPECT_LT(cage.freeCorners(), cage.tets.vertices.size());
    float floorY = 1e9f;
    for (const glm::vec3& v : cage.tets.vertices) floorY = std::min(floorY, v.y);
    for (size_t v = 0; v < cage.tets.vertices.size(); ++v) {
        const glm::vec3& p = cage.tets.vertices[v];
        if (p.y <= floorY + 1e-4f) { EXPECT_TRUE(cage.held[v]) << "a floor corner is free"; }
        // A corner on the left side's skin, above the floor, bends.
        if (p.x > kHi.x - 1e-3f && p.y > floorY + 0.5f && p.y < kHi.y - 1e-3f) { EXPECT_FALSE(cage.held[v]) << "a side corner is held"; }
    }
}

TEST(VehicleCage, APushReachesOnlyFreeCornersNearTheHit) {
    const khy::VehicleCage cage = khy::buildVehicleCage(shell(kLo, kHi), 1.0f);
    const glm::vec3 hit(kHi.x, 0.85f, 0.0f);
    const std::vector<khy::CagePush> pushes = khy::cagePushes(cage, {}, hit, glm::vec3(-1, 0, 0), 0.12f, 0.6f);
    ASSERT_FALSE(pushes.empty());
    for (const khy::CagePush& p : pushes) {
        EXPECT_FALSE(cage.held[p.corner]);
        EXPECT_LT(glm::length(cage.tets.vertices[p.corner] - hit), 0.6f);
        EXPECT_LE(glm::length(p.push), 0.12f + 1e-5f);
        EXPECT_LT(p.push.x, 0.0f); // along the push
    }
}

TEST(VehicleCage, TheSpringCageKeepsADentWhereItLandedAndNowhereElse) {
    const khy::VehicleCage cage = khy::buildVehicleCage(shell(kLo, kHi), 1.0f);
    std::unique_ptr<khy::CageSolver> solver = khy::makeCageSolver(cage, {}, "springs");
    ASSERT_TRUE(solver);
    EXPECT_STREQ(solver->name(), "springs");
    const glm::vec3 hit(kHi.x, 0.85f, 0.0f);
    const size_t at = freeNear(cage, hit);
    std::vector<glm::vec3> now;
    solver->push(khy::cagePushes(cage, {}, hit, glm::vec3(-1, 0, 0), 0.12f, 0.6f));
    bool moving = true;
    for (int frame = 0; frame < 240 && moving; ++frame) moving = solver->step(1.0f / 60.0f, now);
    EXPECT_FALSE(moving) << "the cage never came to rest";
    ASSERT_EQ(now.size(), cage.tets.vertices.size());
    const float dent = cage.tets.vertices[at].x - now[at].x;
    EXPECT_GT(dent, 0.04f) << "the metal sprang back";
    EXPECT_LT(dent, 0.13f);
    for (size_t v = 0; v < now.size(); ++v) {
        if (cage.held[v]) { EXPECT_EQ(now[v], cage.tets.vertices[v]) << "a held corner moved"; }
        if (cage.tets.vertices[v].x < kLo.x + 1e-3f) { EXPECT_LT(glm::length(now[v] - cage.tets.vertices[v]), 0.01f) << "the far side moved"; }
        EXPECT_LE(glm::length(now[v] - cage.tets.vertices[v]), 0.25f + 1e-4f) << "past the metal's give";
    }
    // Still bent a while later, and repaired it is as made.
    for (int frame = 0; frame < 60; ++frame) solver->step(1.0f / 60.0f, now);
    EXPECT_GT(cage.tets.vertices[at].x - now[at].x, 0.04f);
    solver->reset();
    solver->step(1.0f / 60.0f, now);
    EXPECT_EQ(now[at], cage.tets.vertices[at]);
}

TEST(VehicleCage, AFemfxCageKeepsADentWhenTheBuildHasIt) {
    const khy::VehicleCage cage = khy::buildVehicleCage(shell(kLo, kHi), 1.0f);
    std::string why;
    std::unique_ptr<khy::CageSolver> solver = khy::makeFemfxCage(cage, {}, &why);
    if (!solver) GTEST_SKIP() << why;
    const glm::vec3 hit(kHi.x, 0.85f, 0.0f);
    const size_t at = freeNear(cage, hit);
    std::vector<glm::vec3> now;
    solver->push(khy::cagePushes(cage, {}, hit, glm::vec3(-1, 0, 0), 0.12f, 0.6f));
    for (int frame = 0; frame < 180; ++frame) solver->step(1.0f / 60.0f, now);
    ASSERT_EQ(now.size(), cage.tets.vertices.size());
    const float dent = cage.tets.vertices[at].x - now[at].x;
    EXPECT_GT(dent, 0.01f) << "FEMFX's metal sprang back (KHY_VEHICLE_CAGE_E / _YIELD to tune)";
    EXPECT_LE(dent, 0.25f + 1e-4f);
    for (size_t v = 0; v < now.size(); ++v)
        if (cage.held[v]) { EXPECT_LT(glm::length(now[v] - cage.tets.vertices[v]), 1e-3f) << "a pinned corner moved"; }
}

TEST(VehicleCage, TheBodyRidesOnTheCage) {
    const khy::ModelData model = shell(kLo, kHi);
    const khy::VehicleCage cage = khy::buildVehicleCage(model, 1.0f);
    khy::DentedBody body = khy::makeDentedBody(model);
    khy::refineNear(body, glm::vec3(0.0f), 10.0f, 0.4f);
    const khy::CageSkin skin = khy::skinOnCage(cage, body, 1.0f);
    ASSERT_EQ(skin.corners(), body.rest[0].size());
    // As made: where it was made, its normals its own.
    khy::moveSkin(cage, skin, cage.tets.vertices, body);
    for (size_t i = 0; i < body.rest[0].size(); ++i) {
        EXPECT_LT(glm::length(body.positions[0][i] - body.rest[0][i].position), 1e-3f);
        EXPECT_GT(glm::dot(body.normals[0][i], body.rest[0][i].normal), 0.999f);
    }
    // The whole cage moved: the body with it, its normals unturned.
    std::vector<glm::vec3> moved = cage.tets.vertices;
    for (glm::vec3& v : moved) v += glm::vec3(0.0f, 0.0f, 0.5f);
    khy::moveSkin(cage, skin, moved, body);
    for (size_t i = 0; i < body.rest[0].size(); ++i) {
        EXPECT_LT(glm::length(body.positions[0][i] - body.rest[0][i].position - glm::vec3(0, 0, 0.5f)), 1e-3f);
        EXPECT_GT(glm::dot(body.normals[0][i], body.rest[0][i].normal), 0.999f);
    }
    // Drawn twice its size, the body is still found in the cage (a body drawn at scale 2: the cage in metres).
    const khy::VehicleCage big = khy::buildVehicleCage(model, 2.0f);
    const khy::CageSkin bigSkin = khy::skinOnCage(big, body, 2.0f);
    khy::moveSkin(big, bigSkin, big.tets.vertices, body);
    for (size_t i = 0; i < body.rest[0].size(); ++i) EXPECT_LT(glm::length(body.positions[0][i] - body.rest[0][i].position), 1e-3f);
}

TEST(VehicleParts, ASaloonHasFourDoorsAndTwoBumpers) {
    const khy::ModelData model = shell(kLo, kHi);
    const std::vector<khy::VehiclePart> parts = khy::findVehicleParts(model, 1.0f, saloon());
    for (const char* n : { "door_front_left", "door_front_right", "door_rear_left", "door_rear_right", "bumper_front", "bumper_back" })
        EXPECT_NE(named(parts, n), nullptr) << n;
    const khy::VehiclePart* fl = named(parts, "door_front_left");
    ASSERT_NE(fl, nullptr);
    EXPECT_EQ(fl->side, 1);
    EXPECT_GT(fl->min.z, -0.5f);   // behind it the rear door
    EXPECT_LT(fl->max.z, 1.4f);    // ahead of it the front wheel's arch
    EXPECT_LT(fl->max.y, 1.2f);    // below the window line
    // A pickup's bed takes the rear doors' place.
    khy::VehicleShape pickup = saloon();
    pickup.bedLength = 1.9f;
    const std::vector<khy::VehiclePart> p2 = khy::findVehicleParts(model, 1.0f, pickup);
    EXPECT_NE(named(p2, "door_front_left"), nullptr);
    EXPECT_EQ(named(p2, "door_rear_left"), nullptr);
    // Without wheels nothing is found on a plain shell.
    EXPECT_TRUE(khy::findVehicleParts(model, 1.0f, khy::VehicleShape{}).empty());
}

TEST(VehicleParts, ADoorIsItsOutsideFacesOnly) {
    const khy::ModelData model = shell(kLo, kHi);
    const std::vector<khy::VehiclePart> parts = khy::findVehicleParts(model, 1.0f, saloon());
    khy::DentedBody body = khy::makeDentedBody(model);
    khy::refineNear(body, glm::vec3(0.0f), 10.0f, 0.2f);
    const std::vector<std::vector<int16_t>> of = khy::partsOfTriangles(parts, body, 1.0f);
    ASSERT_EQ(of.size(), 1u);
    size_t left = 0, bumper = 0;
    for (size_t t = 0; t < of[0].size(); ++t) {
        if (of[0][t] < 0) continue;
        const khy::VehiclePart& p = parts[static_cast<size_t>(of[0][t])];
        const glm::vec3 a = body.rest[0][3 * t].position, b = body.rest[0][3 * t + 1].position, c = body.rest[0][3 * t + 2].position;
        const glm::vec3 n = glm::normalize(glm::cross(b - a, c - a));
        if (p.kind == khy::VehiclePart::Kind::Door) {
            EXPECT_GT(n.x * static_cast<float>(p.side), 0.5f) << p.name << " took a face not on its side";
            left += p.side > 0 ? 1 : 0;
        } else {
            ++bumper;
        }
    }
    EXPECT_GT(left, 4u);
    EXPECT_GT(bumper, 4u);
    // A part of its own by name is all of that mesh part.
    khy::ModelData withDoor = model;
    withDoor.meshes.push_back(shell(glm::vec3(0.85f, 0.35f, 0.0f), glm::vec3(0.9f, 0.95f, 1.0f), "SM_Veh_Car_Door_L").meshes[0]);
    const std::vector<khy::VehiclePart> p2 = khy::findVehicleParts(withDoor, 1.0f, saloon());
    const khy::VehiclePart* door = named(p2, "door_front_left");
    ASSERT_NE(door, nullptr);
    EXPECT_EQ(door->mesh, 1);
    EXPECT_TRUE(khy::partHasTriangle(*door, 1, glm::vec3(100.0f), glm::vec3(0, 1, 0)));
    EXPECT_FALSE(khy::partHasTriangle(*door, 0, glm::vec3(0.9f, 0.6f, 0.5f), glm::vec3(1, 0, 0)));
}

TEST(VehicleParts, HardHitsHangADoorThenTearItOff) {
    std::vector<khy::VehiclePart> parts = khy::findVehicleParts(shell(kLo, kHi), 1.0f, saloon());
    const size_t door = static_cast<size_t>(named(parts, "door_front_left") - parts.data());
    const glm::vec3 hit(kHi.x, 0.6f, 0.4f);
    // A soft touch: nothing hangs.
    EXPECT_TRUE(khy::harmParts(parts, hit, 0.03f).empty());
    EXPECT_EQ(parts[door].state, khy::VehiclePart::State::On);
    // A hard one (about 10 m/s): the door hangs; the doors across the car are not touched.
    std::vector<size_t> changed = khy::harmParts(parts, hit, 0.1f);
    ASSERT_EQ(changed.size(), 1u);
    EXPECT_EQ(changed[0], door);
    EXPECT_EQ(parts[door].state, khy::VehiclePart::State::Hanging);
    EXPECT_EQ(named(parts, "door_front_right")->harm, 0.0f);
    // Another: off.
    changed = khy::harmParts(parts, hit, 0.2f);
    EXPECT_EQ(parts[door].state, khy::VehiclePart::State::Off);
    EXPECT_STREQ(khy::partStateName(parts[door].state), "off");
    // Off stays off; no more harm counts.
    const float harm = parts[door].harm;
    khy::harmParts(parts, hit, 0.2f);
    EXPECT_EQ(parts[door].harm, harm);
}

TEST(VehicleParts, ADoorSwingsOutOnItsFrontEdgeAndABumperHangsFromItsFarEnd) {
    const std::vector<khy::VehiclePart> parts = khy::findVehicleParts(shell(kLo, kHi), 1.0f, saloon());
    const khy::VehiclePart& left = *named(parts, "door_front_left");
    const khy::PartHinge h = khy::partHinge(left, glm::vec3(0.0f));
    EXPECT_NEAR(h.anchor.z, left.max.z, 1e-5f);
    EXPECT_EQ(h.axis, glm::vec3(0, 1, 0));
    // Turned within its limits about +Y, its back edge goes out (+X), never in.
    for (const float deg : { h.minDeg, 0.5f * (h.minDeg + h.maxDeg) }) {
        const float a = glm::radians(deg);
        const glm::vec3 back(0.0f, 0.0f, -(left.max.z - left.min.z));
        const float x = back.x * std::cos(a) + back.z * std::sin(a);
        EXPECT_GE(x, -0.05f) << deg;
    }
    const khy::VehiclePart& right = *named(parts, "door_front_right");
    const khy::PartHinge hr = khy::partHinge(right, glm::vec3(0.0f));
    EXPECT_GT(hr.maxDeg, 45.0f);
    EXPECT_LT(hr.minDeg, 0.0f);
    EXPECT_GT(hr.minDeg, -5.0f);
    // A bumper hit on its right end hangs from its left end, its free end dropping.
    const khy::VehiclePart& bumper = *named(parts, "bumper_front");
    const khy::PartHinge hb = khy::partHinge(bumper, glm::vec3(-0.8f, 0.4f, 2.2f));
    EXPECT_GT(hb.anchor.x, 0.5f);
    EXPECT_EQ(hb.axis, glm::vec3(0, 0, 1));
    const float a = glm::radians(hb.maxDeg);
    const glm::vec3 free(bumper.min.x - hb.anchor.x, 0.0f, 0.0f); // the free end, from the hinge
    EXPECT_LT(free.x * std::sin(a), 0.0f) << "the free end rises";
}
