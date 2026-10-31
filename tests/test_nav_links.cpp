// Off-mesh links and area costs (ENG-F70, kke/ai/NavMesh.h, kke/ai/Crowd.h).

#include "kke/ai/Crowd.h"
#include "kke/ai/NavMesh.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace kke::ai;

namespace {

struct Level {
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    void floor(float x0, float z0, float x1, float z1, float y = 0.0f) {
        const uint32_t b = static_cast<uint32_t>(v.size());
        v.insert(v.end(), { { x0, y, z0 }, { x1, y, z0 }, { x1, y, z1 }, { x0, y, z1 } });
        idx.insert(idx.end(), { b, b + 2, b + 1, b, b + 3, b + 2 });
    }
};

bool build(NavMesh& mesh, const Level& l, const NavMeshSettings& s, bool dynamic) {
    std::string error;
    const bool ok = dynamic ? mesh.buildDynamic(l.v, l.idx, s, {}, &error) : mesh.build(l.v, l.idx, s, &error);
    EXPECT_TRUE(ok) << error;
    return ok;
}

float pathLength(const NavMesh::Path& p) {
    float n = 0.0f;
    for (size_t i = 1; i < p.points.size(); ++i) n += glm::length(p.points[i] - p.points[i - 1]);
    return n;
}

} // namespace

class NavLinks : public ::testing::TestWithParam<bool> {};

TEST_P(NavLinks, AJumpJoinsTwoIslands) {
    Level l;
    l.floor(-10, -5, -2, 5);  // west island
    l.floor(2, -5, 10, 5, 1); // east island, a metre up, 4 m away
    NavMeshSettings s;
    s.cellSize = 0.25f;
    NavMesh without;
    ASSERT_TRUE(build(without, l, s, GetParam()));
    NavMesh::Path p;
    ASSERT_TRUE(without.findPath({ -6, 0, 0 }, { 6, 1, 0 }, p));
    EXPECT_TRUE(p.partial) << "no way across without a link";

    s.links.push_back({ glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(3.0f, 1.0f, 0.0f), 0.6f, true });
    NavMesh with;
    ASSERT_TRUE(build(with, l, s, GetParam()));
    EXPECT_EQ(with.linkCount(), 1u);
    NavMesh::Path q;
    ASSERT_TRUE(with.findPath({ -6, 0, 0 }, { 6, 1, 0 }, q));
    EXPECT_FALSE(q.partial) << "the jump joins them";
    ASSERT_EQ(q.linkStarts.size(), 1u);
    const glm::vec3 from = q.points[q.linkStarts[0]], to = q.points[q.linkStarts[0] + 1];
    EXPECT_NEAR(from.x, -3.0f, 0.5f);
    EXPECT_NEAR(to.x, 3.0f, 0.5f);
    NavMesh::Path back;
    ASSERT_TRUE(with.findPath({ 6, 1, 0 }, { -6, 0, 0 }, back));
    EXPECT_FALSE(back.partial) << "both ways";

    // A crowd agent takes it too.
    Crowd crowd(with, 8, 0.6f);
    const Crowd::AgentId a = crowd.add({ -6, 0, 0 });
    ASSERT_NE(a, 0u);
    ASSERT_TRUE(crowd.moveTo(a, { 6, 1, 0 }));
    for (int i = 0; i < 60 * 20; ++i) crowd.update(1.0f / 60.0f);
    EXPECT_GT(crowd.position(a).x, 4.0f) << "it crossed";
}

TEST_P(NavLinks, CostlyGroundIsWalkedRound) {
    Level l;
    l.floor(-20, -20, 20, 20);
    NavMeshSettings s;
    s.cellSize = 0.3f;
    s.areas.push_back({ glm::vec3(-3.0f, -1.0f, -12.0f), glm::vec3(3.0f, 2.0f, 12.0f), 5 }); // a strip of mud across the way
    NavMesh mesh;
    ASSERT_TRUE(build(mesh, l, s, GetParam()));
    NavMesh::Path straight;
    ASSERT_TRUE(mesh.findPath({ -10, 0, 0 }, { 10, 0, 0 }, straight));
    EXPECT_NEAR(pathLength(straight), 20.0f, 0.5f) << "mud costs nothing yet: straight through";
    mesh.setAreaCost(5, 10.0f);
    NavMesh::Path round;
    ASSERT_TRUE(mesh.findPath({ -10, 0, 0 }, { 10, 0, 0 }, round));
    EXPECT_GT(pathLength(round), 26.0f) << "now it goes round the end of the strip";
    float furthest = 0.0f;
    for (const glm::vec3& c : round.points) furthest = std::max(furthest, std::abs(c.z));
    EXPECT_GT(furthest, 11.0f);
}

INSTANTIATE_TEST_SUITE_P(BuiltAndDynamic, NavLinks, ::testing::Values(false, true));
