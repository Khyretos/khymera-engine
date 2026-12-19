// Joints where a structure's parts touch (khy/JoinTouching.h, G326): which pairs, which types, how many in a row.
#include "khy/JoinTouching.h"
#include "khy/JointLibrary.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace khy;

namespace {
JoinBox box(glm::vec3 centre, glm::vec3 size, const char* material) {
    JoinBox b;
    b.centre = centre;
    b.size = size;
    b.material = material;
    return b;
}
} // namespace

TEST(JoinTouching, TouchingPartsGetTheirMaterialsJoints) {
    // Two studs 1.2 m tall, a 1.2 m board across their faces, a stone block on the floor apart from them all.
    const std::vector<JoinBox> parts = {
        box({ 0.0f, 0.6f, 0.0f }, { 0.1f, 1.2f, 0.1f }, "wood"),     // 0: stud
        box({ 1.0f, 0.6f, 0.0f }, { 0.1f, 1.2f, 0.1f }, "wood"),     // 1: stud
        box({ 0.5f, 0.6f, 0.06f }, { 1.2f, 1.2f, 0.02f }, "wood"),   // 2: board on both studs' fronts
        box({ 5.0f, 0.25f, 0.0f }, { 0.5f, 0.5f, 0.5f }, "stone"),   // 3: alone
    };
    JoinRules r;
    r.map["wood|wood"] = { "nail", "glue" };
    r.spacing["nail"] = 0.3f;
    const JointLibrary lib;
    const std::vector<JoinPlan> plan = planJoints(parts, r, lib);
    ASSERT_EQ(plan.size(), 4u) << "the board on each stud: a row of nails and the glue";
    EXPECT_EQ(plan[0].a, 0u);
    EXPECT_EQ(plan[0].b, 2u);
    EXPECT_EQ(plan[0].type, "nail");
    EXPECT_FLOAT_EQ(plan[0].count, 4.0f) << "1.2 m touch, one each 0.3 m";
    EXPECT_EQ(plan[1].type, "glue");
    EXPECT_FLOAT_EQ(plan[1].count, 1.0f) << "a surface joint is one over the face";
    EXPECT_EQ(plan[2].a, 1u);
    EXPECT_NEAR(plan[0].point.y, 0.6f, 1e-5f) << "in the middle of the touch";
    for (const JoinPlan& p : plan) EXPECT_NE(p.b, 3u) << "the stone touches nothing";
}

TEST(JoinTouching, AnyOtherPairAndUnknownTypes) {
    const std::vector<JoinBox> parts = {
        box({ 0.0f, 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f }, "brick"),
        box({ 1.01f, 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f }, "concrete"), // 1 cm apart: within the gap
        box({ 2.1f, 0.5f, 0.0f }, { 1.0f, 1.0f, 1.0f }, "brick"),     // 9 cm from the concrete: too far
    };
    JoinRules r;
    r.map["*"] = { "mortar", "weld" };
    std::vector<std::string> unknown;
    const std::vector<JoinPlan> plan = planJoints(parts, r, JointLibrary(), &unknown);
    ASSERT_EQ(plan.size(), 1u);
    EXPECT_EQ(plan[0].type, "mortar");
    EXPECT_EQ(unknown, std::vector<std::string>{ "weld" }) << "named once, not made";
    EXPECT_EQ(joinTypesFor(r, "wood", ""), nullptr) << "a part with no material ties nothing";
}

TEST(JoinTouching, TurnedPartsUseTheirTurnedBox) {
    JoinBox tall = box({ 0.0f, 0.5f, 0.0f }, { 1.0f, 0.1f, 0.1f }, "wood"); // 1 m along its x...
    tall.right = { 0.0f, 1.0f, 0.0f };                                        // ...which points up
    tall.up = { -1.0f, 0.0f, 0.0f };
    glm::vec3 lo, hi;
    joinBounds(tall, lo, hi);
    EXPECT_NEAR(hi.y - lo.y, 1.0f, 1e-5f);
    EXPECT_NEAR(hi.x - lo.x, 0.1f, 1e-5f);
}
