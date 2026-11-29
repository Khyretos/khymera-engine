// Off-mesh links and area costs (ENG-F70, khy/ai/NavMesh.h, khy/ai/Crowd.h).

#include "khy/ai/AiWorld.h"
#include "khy/ai/Crowd.h"
#include "khy/ai/NavMesh.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace khy::ai;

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

// AiWorld creatures cross links too: sent somewhere only a link reaches,
// they walk to its start, go over it the way its kind says and walk on.
namespace {

struct Trip {
    std::vector<AiEvent> events;
    float highest = -1e9f;   // highest y on the way
    float lowest = 1e9f;
    std::vector<std::string> anims;
};

Trip walk(AiWorld& w, AgentId id, int frames) {
    Trip r;
    for (int i = 0; i < frames; ++i) {
        w.update(1.0f / 60.0f);
        const Agent* a = w.agent(id);
        r.highest = std::max(r.highest, a->position.y);
        r.lowest = std::min(r.lowest, a->position.y);
        if (r.anims.empty() || r.anims.back() != a->anim) r.anims.push_back(a->anim);
        for (AiEvent& e : w.takeEvents())
            if (e.who == id && (e.kind == AiEvent::Kind::Crossing || e.kind == AiEvent::Kind::Landed)) r.events.push_back(std::move(e));
    }
    return r;
}

bool played(const Trip& r, const std::string& anim) { return std::find(r.anims.begin(), r.anims.end(), anim) != r.anims.end(); }

Order moveTo(const glm::vec3& p) {
    Order o;
    o.kind = Order::Kind::MoveTo;
    o.position = p;
    o.distance = 0.5f;
    return o;
}

} // namespace

TEST_P(NavLinks, ACreatureJumpsTheGap) {
    Level l;
    l.floor(-10, -5, -2, 5);
    l.floor(2, -5, 10, 5, 1);
    NavMeshSettings s;
    s.links.push_back({ glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(3.0f, 1.0f, 0.0f), 0.6f, true });
    NavMesh mesh;
    ASSERT_TRUE(build(mesh, l, s, GetParam()));
    AiWorld w(7);
    w.setNavMesh(&mesh);
    ASSERT_TRUE(w.addAgent(1, "dog", { -6, 0, 0 }));
    w.order(1, moveTo({ 6, 1, 0 }));
    const Trip r = walk(w, 1, 60 * 15);
    const Agent* a = w.agent(1);
    EXPECT_NEAR(a->position.x, 6.0f, 1.0f) << "it got across";
    EXPECT_NEAR(a->position.y, 1.0f, 0.3f) << "on the far island";
    ASSERT_EQ(r.events.size(), 2u) << "one jump: off and landed";
    EXPECT_EQ(r.events[0].kind, AiEvent::Kind::Crossing);
    EXPECT_EQ(r.events[0].action, "jump");
    EXPECT_NEAR(r.events[0].from.x, -3.0f, 1.0f);
    EXPECT_NEAR(r.events[0].position.x, 3.0f, 0.7f);
    EXPECT_EQ(r.events[1].kind, AiEvent::Kind::Landed);
    EXPECT_GT(r.highest, 1.3f) << "it arcs over the higher side";
    EXPECT_TRUE(played(r, "jump"));
    EXPECT_FALSE(a->crossing.active);

    // And back: the link goes both ways.
    w.order(1, moveTo({ -6, 0, 0 }));
    const Trip back = walk(w, 1, 60 * 15);
    EXPECT_NEAR(w.agent(1)->position.x, -6.0f, 1.0f);
    EXPECT_EQ(back.events.size(), 2u);
}

TEST_P(NavLinks, ACreatureClimbsTheLadder) {
    Level l;
    l.floor(-10, -5, 10, 5);       // the yard
    l.floor(-10, 6, 10, 14, 3.0f); // a loft 3 m up, a metre beyond the yard's edge
    NavMeshSettings s;
    NavMeshSettings::Link ladder{ glm::vec3(0.0f, 0.0f, 4.5f), glm::vec3(0.0f, 3.0f, 6.6f), 0.6f, true };
    ladder.kind = NavMeshSettings::LinkKind::Ladder;
    s.links.push_back(ladder);
    NavMesh mesh;
    ASSERT_TRUE(build(mesh, l, s, GetParam()));
    NavMesh::Path p;
    ASSERT_TRUE(mesh.findPath({ 5, 0, 0 }, { 0, 3, 10 }, p));
    ASSERT_EQ(p.linkKinds.size(), 1u);
    EXPECT_EQ(p.linkKinds[0], NavMeshSettings::LinkKind::Ladder) << "the path says how";

    AiWorld w(7);
    w.setNavMesh(&mesh);
    ASSERT_TRUE(w.addAgent(1, "farmer", { 5, 0, 0 }));
    w.order(1, moveTo({ 0, 3, 10 }));
    // Up the rungs: straight up at the ladder's foot, then a step onto the loft.
    bool upAtTheFoot = false;
    Trip r;
    for (int i = 0; i < 60 * 20; ++i) {
        const Trip step = walk(w, 1, 1);
        r.events.insert(r.events.end(), step.events.begin(), step.events.end());
        const Agent* a = w.agent(1);
        if (a->anim == "climb" && a->position.y > 1.0f && a->position.y < 2.0f) upAtTheFoot = upAtTheFoot || std::abs(a->position.z - 4.5f) < 0.8f;
        r.anims.push_back(a->anim);
    }
    const Agent* a = w.agent(1);
    EXPECT_NEAR(a->position.y, 3.0f, 0.3f) << "on the loft";
    EXPECT_NEAR(a->position.z, 10.0f, 1.0f);
    ASSERT_GE(r.events.size(), 1u);
    EXPECT_EQ(r.events[0].action, "ladder");
    EXPECT_TRUE(upAtTheFoot) << "it climbs at the foot of the ladder, not through the loft's edge";
    EXPECT_TRUE(played(r, "climb"));

    // Down again: onto the rungs first, then down.
    w.order(1, moveTo({ 5, 0, 0 }));
    const Trip down = walk(w, 1, 60 * 20);
    EXPECT_NEAR(w.agent(1)->position.y, 0.0f, 0.3f);
    EXPECT_TRUE(played(down, "climb"));
}

TEST_P(NavLinks, ADropIsOneWay) {
    Level l;
    l.floor(-10, -5, -1, 5, 2.5f); // a ledge
    l.floor(1, -5, 10, 5);         // the ground below, beyond a gap
    NavMeshSettings s;
    NavMeshSettings::Link drop{ glm::vec3(-1.5f, 2.5f, 0.0f), glm::vec3(2.0f, 0.0f, 0.0f), 0.6f, false };
    drop.kind = NavMeshSettings::LinkKind::Drop;
    s.links.push_back(drop);
    NavMesh mesh;
    ASSERT_TRUE(build(mesh, l, s, GetParam()));
    AiWorld w(7);
    w.setNavMesh(&mesh);
    ASSERT_TRUE(w.addAgent(1, "cat", { -6, 2.5f, 0 }));
    w.order(1, moveTo({ 6, 0, 0 }));
    const Trip r = walk(w, 1, 60 * 15);
    EXPECT_NEAR(w.agent(1)->position.x, 6.0f, 1.0f);
    EXPECT_NEAR(w.agent(1)->position.y, 0.0f, 0.3f);
    ASSERT_GE(r.events.size(), 1u);
    EXPECT_EQ(r.events[0].action, "drop");
    EXPECT_LT(r.highest, 2.8f) << "a drop falls, it doesn't hop up first";
    EXPECT_TRUE(played(r, "fall"));

    // There is no way back up.
    w.order(1, moveTo({ -6, 2.5f, 0 }));
    const Trip back = walk(w, 1, 60 * 10);
    EXPECT_TRUE(back.events.empty());
    EXPECT_LT(w.agent(1)->position.y, 0.5f) << "still below";
}

TEST(NavLinksAi, KnockedOffMidJumpItStopsJumping) {
    Level l;
    l.floor(-10, -5, -2, 5);
    l.floor(2, -5, 10, 5, 1);
    NavMeshSettings s;
    s.links.push_back({ glm::vec3(-3.0f, 0.0f, 0.0f), glm::vec3(3.0f, 1.0f, 0.0f), 0.6f, true });
    NavMesh mesh;
    ASSERT_TRUE(build(mesh, l, s, false));
    AiWorld w(7);
    w.setNavMesh(&mesh);
    ASSERT_TRUE(w.addAgent(1, "dog", { -6, 0, 0 }));
    w.order(1, moveTo({ 6, 1, 0 }));
    for (int i = 0; i < 60 * 15 && !w.agent(1)->crossing.active; ++i) w.update(1.0f / 60.0f);
    ASSERT_TRUE(w.agent(1)->crossing.active) << "it set off";
    w.setEnabled(1, false); // the game ragdolls it
    EXPECT_FALSE(w.agent(1)->crossing.active);
    const glm::vec3 where = w.agent(1)->position;
    w.update(1.0f / 60.0f);
    EXPECT_EQ(w.agent(1)->position, where) << "the AI doesn't move a body the game took over";
}

INSTANTIATE_TEST_SUITE_P(BuiltAndDynamic, NavLinks, ::testing::Values(false, true));
