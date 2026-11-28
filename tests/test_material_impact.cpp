// MaterialInfo::impact: what one blow does, by the material (physics research 8.2, research/impact-physics.md).
// The cases are the research's table, measured there outside the engine: the engine's rule must give the same.
#include "kke/MaterialLibrary.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

using kke::MaterialInfo;
using Blow = MaterialInfo::Blow;

namespace {

const MaterialInfo& mat(const char* id) {
    const MaterialInfo* m = kke::MaterialLibrary::shared().find(id);
    EXPECT_NE(m, nullptr) << id;
    return *m;
}

MaterialInfo::Response hit(const char* id, float mass, float radius, float speed, float thickness, float size = 2.0f) {
    MaterialInfo::Impact b;
    b.mass = mass;
    b.radius = radius;
    b.speed = speed;
    b.thickness = thickness;
    b.size = size;
    const MaterialInfo::Response r = mat(id).impact(b);
    std::printf("[ impact ] %s %.3f m: %.3f kg at %.0f m/s -> kind %d, %.1f cm wide, %.1f cm deep\n", id, double(thickness), double(mass),
                double(speed), int(r.kind), double(r.radius * 200.0f), double(r.depth * 100.0f));
    return r;
}

} // namespace

TEST(MaterialImpact, SteelSheetDentsFromABallAndAWreckingBallAndTearsOnlyFromAPointedBlow) {
    // Research: cricket ball 9 cm wide 1 cm deep; wrecking ball 81 cm wide, 11 cm deep (capped by `dent` here).
    const auto ball = hit("steel", 0.16f, 0.036f, 30.0f, 0.002f);
    EXPECT_EQ(ball.kind, Blow::Dent);
    EXPECT_NEAR(ball.radius * 2.0f, 0.09f, 0.01f);
    EXPECT_NEAR(ball.depth, 0.0096f, 0.001f);
    const auto wreck = hit("steel", 500.0f, 0.3f, 6.0f, 0.002f);
    EXPECT_EQ(wreck.kind, Blow::Dent);
    EXPECT_NEAR(wreck.radius * 2.0f, 0.81f, 0.05f);
    EXPECT_EQ(hit("steel", 0.005f, 0.008f, 5.0f, 0.002f).kind, Blow::None) << "a marble leaves no mark";
    EXPECT_EQ(hit("steel", 0.008f, 0.0045f, 360.0f, 0.002f).kind, Blow::Tear) << "a 9 mm round pierces it";
    EXPECT_EQ(hit("aluminium", 4.5f, 0.03f, 12.0f, 0.001f).kind, Blow::Tear) << "a sledge tears 1 mm aluminium";
}

TEST(MaterialImpact, BrittleThingsGoByForceABulletChipsBrickASledgeBreaksItGlassShatters) {
    EXPECT_EQ(hit("brick", 0.005f, 0.008f, 5.0f, 0.1f).kind, Blow::None);
    const auto sledge = hit("brick", 4.5f, 0.03f, 12.0f, 0.1f, 3.0f);
    EXPECT_EQ(sledge.kind, Blow::Break);
    EXPECT_NEAR(sledge.radius * 2.0f, 0.54f, 0.05f) << "research: breaks 54 cm";
    const auto round = hit("brick", 0.008f, 0.0045f, 360.0f, 0.1f, 3.0f);
    EXPECT_NE(round.kind, Blow::Shatter);
    EXPECT_LT(round.radius * 2.0f, 0.05f) << "a pistol round takes a few cm out of a brick wall, not 86 cm";
    EXPECT_EQ(hit("glass", 4.5f, 0.03f, 12.0f, 0.005f, 1.0f).kind, Blow::Shatter);
    EXPECT_EQ(hit("adamantium", 500.0f, 0.3f, 6.0f, 0.1f).kind, Blow::None);
}

TEST(MaterialImpact, AGameTunesItWithOneNumber) {
    kke::MaterialLibrary lib;
    std::string why;
    ASSERT_TRUE(lib.add({ { "soft_brick", { { "like", "brick" }, { "crack_strength", 0.2 } } } }, &why)) << why;
    MaterialInfo::Impact b;
    b.mass = 0.16f;
    b.radius = 0.036f;
    b.speed = 30.0f;
    b.thickness = 0.1f;
    b.size = 2.0f;
    EXPECT_GT(lib.find("soft_brick")->impact(b).radius, lib.find("brick")->impact(b).radius * 5.0f);
}

TEST(MaterialImpact, APlateDentsWhereABallLandsAndWhereARoundHitsByItsMaterial) {
    kke::RigidWorld world;
    kke::ScriptBreakables sb{ world };
    // Two plates lying flat, 2 mm steel and 1 mm aluminium, a 5 kg ball dropped on each from 2 m.
    const glm::quat flat = glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto steel = sb.addPlate(glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(1.0f, 1.0f, 0.002f), flat, "steel", glm::vec3(0.5f), "test");
    const auto alu = sb.addPlate(glm::vec3(3.0f, 0.5f, 0.0f), glm::vec3(1.0f, 1.0f, 0.001f), flat, "aluminium", glm::vec3(0.7f), "test");
    for (const float x : { 0.0f, 3.0f }) {
        kke::RigidWorld::BodyDesc b;
        b.shape = kke::RigidWorld::Shape::Sphere;
        b.radius = 0.08f;
        b.mass = 5.0f;
        b.position = glm::vec3(x, 2.5f, 0.0f);
        world.add(b);
    }
    for (int i = 0; i < 90; ++i) {
        world.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, world.takeContacts());
    }
    const float s = sb.plateDeepest(steel), a = sb.plateDeepest(alu);
    std::printf("[ impact ] 5 kg ball from 2 m: steel 2 mm dented %.1f cm, aluminium 1 mm %.1f cm\n", double(s * 100.0f), double(a * 100.0f));
    EXPECT_GT(s, 0.002f);
    EXPECT_GT(a, s) << "thinner and softer: deeper";
    std::vector<kke::ScriptBreakables::BucketChange> changed;
    sb.meshBuckets(changed);
    EXPECT_GE(changed.size(), 2u) << "both plates are drawn";
    // A round dents (or holes) it where it lands.
    const auto r = sb.hitPlate(steel, glm::vec3(0.2f, 0.5f, 0.2f), glm::vec3(0.0f, -360.0f, 0.0f), 0.008f, 0.0045f);
    EXPECT_EQ(r.kind, Blow::Tear);
    EXPECT_GT(sb.plateDeepest(steel), s * 0.99f);
}
