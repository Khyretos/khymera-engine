// khy/Dormancy.h (G430/G487): houses stay one cheap static body until a player is near or hits them, then wake into their pieces
// and go back to sleep when every player is far. The numbers compare 8 houses of test town (khy/StreetPlan.h) as all their pieces
// against one static body each.
#include "khy/Dormancy.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptDormancy.h"
#include "khy/ScriptVM.h"
#include "khy/StreetPlan.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <lua.h>
#include <vector>

using khy::Dormancy;

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

// A house piece as a body in the town (the house kit's local space turned by the placement's yaw, then moved).
khy::RigidWorld::BodyDesc pieceBody(const khy::streetplan::Placement& p, const khy::housekit::Piece& piece, khy::RigidWorld::Motion motion) {
    const float s = p.yaw > 1.0f ? -1.0f : 1.0f; // yaw 0 or pi
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Box;
    b.motion = motion;
    b.halfExtents = glm::max(piece.size * 0.5f, glm::vec3(0.01f));
    b.position = glm::vec3(p.origin.x + s * piece.pos.x, piece.pos.y, p.origin.y + s * piece.pos.z);
    const glm::quat turn = p.yaw > 1.0f ? glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0)) : glm::quat(1, 0, 0, 0);
    b.rotation = turn * piece.rot;
    return b;
}

} // namespace

TEST(Dormancy, ABuildingWakesNearAHitOrAViewerAndSleepsWhenAllAreFar) {
    Dormancy d({ 8.0f, 16.0f, 2.0f });
    const int a = d.add({ 0, 0, 0 }, 10.0f);
    const int b = d.add({ 100, 0, 0 }, 10.0f);
    EXPECT_EQ(d.dormantCount(), 2u);
    // A viewer 30 m from a's middle (20 m from its edge): nothing wakes.
    std::vector<glm::vec3> v = { { 30, 0, 0 } };
    EXPECT_TRUE(d.update(v, 0.1f).empty());
    // 17 m from its middle = 7 m from its edge: a wakes (once), b stays.
    v = { { 17, 0, 0 } };
    auto ev = d.update(v, 0.1f);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].id, a);
    EXPECT_EQ(ev[0].change, Dormancy::Change::Wake);
    EXPECT_EQ(d.state(a), Dormancy::State::Awake);
    EXPECT_TRUE(d.update(v, 0.1f).empty()) << "no second wake";
    // Moving between the wake and sleep distances (8..16 m): it stays awake, however long (the hysteresis).
    v = { { 30, 0, 0 } }; // 20 m from the edge, beyond sleep distance: starts the clock
    EXPECT_TRUE(d.update(v, 1.0f).empty());
    v = { { 22, 0, 0 } }; // 12 m: between, the clock restarts
    EXPECT_TRUE(d.update(v, 5.0f).empty());
    EXPECT_EQ(d.state(a), Dormancy::State::Awake);
    // Far for 2 s: asleep, nothing changed, so no new mesh is needed.
    v = { { 40, 0, 0 } };
    EXPECT_TRUE(d.update(v, 1.0f).empty());
    ev = d.update(v, 1.1f);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].change, Dormancy::Change::Sleep);
    EXPECT_FALSE(ev[0].changed);
    // A hit wakes it from anywhere, and the sleep after it asks for a new mesh.
    d.touch(b);
    v = { { 500, 0, 0 } };
    ev = d.update(v, 0.1f);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].id, b);
    EXPECT_EQ(ev[0].change, Dormancy::Change::Wake);
    d.update(v, 2.5f);
    EXPECT_EQ(d.state(b), Dormancy::State::Dormant);
}

TEST(Dormancy, EveryPlayerCountsAndPiecesInMotionKeepItAwake) {
    Dormancy d({ 8.0f, 16.0f, 1.0f });
    const int a = d.add({ 0, 0, 0 }, 5.0f, true);
    // Two players: one far, one near: it never sleeps; a player near wakes a dormant one too.
    std::vector<glm::vec3> v = { { 200, 0, 0 }, { 10, 0, 0 } };
    for (int i = 0; i < 10; ++i) EXPECT_TRUE(d.update(v, 1.0f).empty());
    // Both far, but a piece still rolling: it stays awake until at rest.
    v = { { 200, 0, 0 }, { -200, 0, 0 } };
    d.setAtRest(a, false);
    for (int i = 0; i < 10; ++i) EXPECT_TRUE(d.update(v, 1.0f).empty());
    d.setAtRest(a, true);
    d.markChanged(a);
    d.update(v, 0.6f);
    const auto ev = d.update(v, 0.6f);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].change, Dormancy::Change::Sleep);
    EXPECT_TRUE(ev[0].changed) << "a changed house is baked again when it sleeps";
    // No players at all: awake ones sleep (a server with nobody on it).
    Dormancy e;
    const int x = e.add({ 0, 0, 0 }, 5.0f, true);
    e.update({}, 3.0f);
    EXPECT_EQ(e.state(x), Dormancy::State::Dormant);
}

// G430 (phone 521b9f99a): town 1's first eight houses went to sleep in one frame, each baking its static mesh: a 7 s frame.
// One sleep a step by default; the others stay ready and go in the next steps. Wakes are never held back.
TEST(Dormancy, HousesGoToSleepOneAStepAndTheRestWaitReady) {
    Dormancy d({ 8.0f, 16.0f, 2.0f });
    for (int i = 0; i < 3; ++i) d.add({ float(i) * 30.0f, 0, 0 }, 5.0f, true);
    const std::vector<glm::vec3> far = { { 1000, 0, 0 } };
    EXPECT_EQ(d.update(far, 2.5f).size(), 1u);
    EXPECT_EQ(d.awakeCount(), 2u);
    EXPECT_EQ(d.update(far, 0.016f).size(), 1u) << "the next one goes at once: it was ready";
    EXPECT_EQ(d.update(far, 0.016f).size(), 1u);
    EXPECT_EQ(d.dormantCount(), 3u);
    // All three wake together (a player among them), and with no limit all three sleep together.
    const std::vector<glm::vec3> among = { { 30, 0, 0 } };
    d.setConfig({ 100.0f, 200.0f, 2.0f, 0 });
    EXPECT_EQ(d.update(among, 0.016f).size(), 3u);
    d.setConfig({ 8.0f, 16.0f, 2.0f, 0 });
    EXPECT_EQ(d.update(far, 2.5f).size(), 3u);
}

TEST(Dormancy, TownOneAsOneBodyAHouseAgainstAllItsPieces) {
    const khy::streetplan::Town town = khy::streetplan::sampleTown();
    // Before: every piece of every house a body (asleep, as they rest when built).
    khy::RigidWorld all(single());
    const auto t0 = Clock::now();
    size_t pieces = 0;
    for (size_t i = 0; i < town.lots.size(); ++i) {
        const khy::housekit::House h = khy::streetplan::houseFor(town, i);
        for (const khy::housekit::Piece& p : h.pieces) {
            const auto id = all.add(pieceBody(town.lots[i], p, khy::RigidWorld::Motion::Dynamic));
            all.sleep(id);
            ++pieces;
        }
    }
    const double allBuildMs = msSince(t0);
    const auto t1 = Clock::now();
    for (int i = 0; i < 60; ++i) all.step(1.0f / 60.0f);
    const double allStepMs = msSince(t1) / 60.0;
    // After: a house is one static box over its footprint (the walls and roof, not the garden), 8 m high.
    khy::RigidWorld dormant(single());
    double dormantBuildMs = 0.0;
    std::vector<glm::vec3> centres;
    std::vector<float> radii;
    for (size_t i = 0; i < town.lots.size(); ++i) {
        const khy::streetplan::Placement& p = town.lots[i];
        const khy::housekit::House h = khy::streetplan::houseFor(town, i);
        const float s = p.yaw > 1.0f ? -1.0f : 1.0f;
        const glm::vec2 a(p.origin.x + s * h.footprint.min.x, p.origin.y + s * h.footprint.min.y);
        const glm::vec2 c(p.origin.x + s * h.footprint.max.x, p.origin.y + s * h.footprint.max.y);
        const glm::vec2 lo = glm::min(a, c), hi = glm::max(a, c);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Box;
        b.motion = khy::RigidWorld::Motion::Static;
        b.halfExtents = glm::vec3((hi.x - lo.x) * 0.5f, 4.0f, (hi.y - lo.y) * 0.5f);
        b.position = glm::vec3((lo.x + hi.x) * 0.5f, 4.0f, (lo.y + hi.y) * 0.5f);
        const auto t2 = Clock::now();
        dormant.add(b);
        dormantBuildMs += msSince(t2);
        centres.push_back(b.position);
        radii.push_back(0.5f * glm::length(glm::vec2(hi.x - lo.x, hi.y - lo.y)));
    }
    const auto t3 = Clock::now();
    for (int i = 0; i < 60; ++i) dormant.step(1.0f / 60.0f);
    const double dormantStepMs = msSince(t3) / 60.0;
    EXPECT_EQ(all.bodyCount(), pieces);
    EXPECT_EQ(dormant.bodyCount(), town.lots.size());
    EXPECT_LT(dormant.bodyCount() * 100, all.bodyCount());
    std::printf("[dormancy] test town: all pieces %zu bodies, made in %.0f ms, a step %.3f ms | dormant %zu bodies (one static box a house), made in %.1f ms, a step %.3f ms\n",
                all.bodyCount(), allBuildMs, allStepMs, dormant.bodyCount(), dormantBuildMs, dormantStepMs);
    // A player walking down the street wakes only the houses near, never more than a few at a time.
    Dormancy d({ 8.0f, 16.0f, 2.0f });
    for (size_t i = 0; i < centres.size(); ++i) d.add(centres[i], radii[i]);
    size_t mostAwake = 0;
    for (int xStep = 0; float(xStep) * 0.5f <= 100.0f; ++xStep) {
        const float x = float(xStep) * 0.5f;
        const glm::vec3 v(x, 1.7f, 0.0f);
        d.update({ &v, 1 }, 0.25f);
        mostAwake = std::max(mostAwake, d.awakeCount());
    }
    EXPECT_GE(mostAwake, 1u);
    EXPECT_LT(mostAwake, town.lots.size());
    std::printf("[dormancy] a player walking down test town's street: at most %zu of %zu houses awake at once\n", mostAwake, town.lots.size());
}

TEST(Dormancy, TheLuaApiCallsWakeAndSleepAndCountsBuildings) {
    khy::ScriptVM vm;
    khy::ScriptDormancy d;
    d.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
      log = ""
      dormancy.config { wake = 8, sleep = 16, settle = 1 }
      a = dormancy.add { pos = Vec(0, 0, 0), radius = 10,
        wake = function(id) log = log .. "W" .. id .. " " end,
        sleep = function(id, changed) log = log .. "S" .. id .. (changed and "c" or "") .. " " end }
      b = dormancy.add { pos = Vec(200, 0, 0), radius = 10, wake = function(id) log = log .. "W" .. id .. " " end }
      before = dormancy.state(a)
      bad = tostring(pcall(dormancy.touch, 99))
      badRadius = tostring(pcall(dormancy.add, { radius = -1 }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("before"), "dormant");
    EXPECT_EQ(str("bad"), "false");
    EXPECT_EQ(str("badRadius"), "false");
    const glm::vec3 near(15.0f, 0, 0);
    d.update(0.1f, vm, { &near, 1 });
    EXPECT_EQ(str("log"), "W0 ") << "a (the first building, id 0) wakes once, with its id";
    ASSERT_TRUE(vm.runString("touchedFar = dormancy.touchAt(Vec(200, 0, 0), 5); awake, dormant = dormancy.counts(); counts = awake .. '/' .. dormant", "console"));
    EXPECT_EQ(str("touchedFar"), "1");
    EXPECT_EQ(str("counts"), "1/1");
    const glm::vec3 far(500.0f, 0, 0);
    d.update(0.1f, vm, { &far, 1 }); // b wakes from the touch
    d.update(1.5f, vm, { &far, 1 }); // a sleeps (nothing changed)
    d.update(1.5f, vm, { &far, 1 }); // b sleeps (it was touched, so changed; it has no sleep function)
    EXPECT_NE(str("log").find('S'), std::string::npos);
    d.release("");
}

// The small rules round the wake and sleep: settings that would flicker are kept apart, a blast's reach is measured from the
// building's edge, a removed building's slot is used again, and ids nobody made (or removed) are ignored everywhere.
TEST(Dormancy, SettingsReachAndRemovedBuildingsKeepTheirLimits) {
    Dormancy bad({ -3.0f, 0.0f, -1.0f });
    EXPECT_EQ(bad.config().wakeDistance, 0.0f);
    EXPECT_EQ(bad.config().sleepDistance, 1.0f) << "sleep stays 1 m beyond wake, so it cannot flicker";
    EXPECT_EQ(bad.config().settleSeconds, 0.0f);

    Dormancy d({ 8.0f, 16.0f, 2.0f });
    const int a = d.add({ 0, 0, 0 }, 10.0f);
    const int b = d.add({ 50, 0, 0 }, -4.0f); // a negative radius counts as 0
    EXPECT_TRUE(d.near(a, { 12, 0, 0 }, 2.0f)) << "2 m from its edge, reach 2 m";
    EXPECT_FALSE(d.near(a, { 12, 0, 0 }, 1.9f));
    EXPECT_TRUE(d.near(a, { 3, 0, 0 }, 0.0f)) << "inside it";
    EXPECT_TRUE(d.near(b, { 51, 0, 0 }, 1.0f));
    EXPECT_FALSE(d.near(b, { 52, 0, 0 }, 1.0f));
    EXPECT_FALSE(d.near(-1, { 0, 0, 0 }, 100.0f));
    EXPECT_FALSE(d.near(99, { 0, 0, 0 }, 100.0f));

    d.remove(a);
    EXPECT_FALSE(d.near(a, { 0, 0, 0 }, 100.0f)) << "removed: nowhere";
    EXPECT_EQ(d.dormantCount(), 1u);
    d.touch(a); // ignored, like every call on an id that is gone
    d.markChanged(a);
    d.setAtRest(a, false);
    d.touch(99);
    d.remove(99);
    const std::vector<glm::vec3> far = { { 1000, 0, 0 } };
    EXPECT_TRUE(d.update(far, 0.1f).empty()) << "a removed building never wakes";
    EXPECT_EQ(d.state(-1), Dormancy::State::Dormant);
    EXPECT_EQ(d.state(99), Dormancy::State::Dormant);

    const int c = d.add({ 0, 0, 0 }, 1.0f, true);
    EXPECT_EQ(c, a) << "the removed building's slot is used again";
    EXPECT_EQ(d.awakeCount(), 1u);
    EXPECT_EQ(d.dormantCount(), 1u);
    auto ev = d.update(far, 2.5f);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].id, c);
    EXPECT_FALSE(ev[0].changed) << "what was marked on the removed one does not carry over to the new one";
}
