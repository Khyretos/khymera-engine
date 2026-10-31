// ENG-F19: the 2D toolkit's pure parts (kke/TwoD.h).

#include "kke/ScriptTwoD.h"
#include "kke/ScriptVM.h"
#include "kke/TwoD.h"

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

using kke::Body2D;
using kke::Tilemap;
using kke::World2D;

namespace {

// A floor, a wall on the right, a one-way ledge, a gap.
Tilemap level() {
    Tilemap m;
    m.fromText({
                   "#..........#",
                   "#..........#",
                   "#....===...#",
                   "#..........#",
                   "#..........#",
                   "####..######",
               },
               "#=");
    m.setOneWay(2, true);
    return m;
}

} // namespace

TEST(TwoD, TextLevelsReadTopRowFirst) {
    const Tilemap m = level();
    EXPECT_EQ(m.width(), 12);
    EXPECT_EQ(m.height(), 6);
    EXPECT_EQ(m.at(1, 0), 1);   // floor on the bottom row (y = 0)
    EXPECT_EQ(m.at(4, 0), 0);   // the gap
    EXPECT_EQ(m.at(5, 3), 2);   // the ledge
    EXPECT_TRUE(m.oneWay(2));
    EXPECT_EQ(m.cellAt(glm::vec2(4.5f, 0.2f)), glm::ivec2(4, 0));
}

TEST(TwoD, SolidBoxesMergeTheMapIntoFewRectangles) {
    const Tilemap m = level();
    const std::vector<Tilemap::Box> boxes = m.solidBoxes();
    int cells = 0, oneWay = 0;
    float area = 0.0f;
    for (const Tilemap::Box& b : boxes) {
        area += (b.max.x - b.min.x) * (b.max.y - b.min.y);
        oneWay += b.oneWay;
    }
    for (int y = 0; y < m.height(); ++y)
        for (int x = 0; x < m.width(); ++x) cells += m.solidAt(x, y);
    EXPECT_FLOAT_EQ(area, float(cells)); // every solid tile once
    EXPECT_EQ(oneWay, 1);
    EXPECT_LE(boxes.size(), 6u); // walls, two floor pieces, the ledge
}

TEST(TwoD, TileUvsWalkTheAtlas) {
    EXPECT_EQ(Tilemap::tileUv(1, 4, 2), glm::vec4(0.0f, 0.0f, 0.25f, 0.5f));
    EXPECT_EQ(Tilemap::tileUv(6, 4, 2), glm::vec4(0.25f, 0.5f, 0.5f, 1.0f));
    EXPECT_EQ(Tilemap::tileUv(0, 4, 2), glm::vec4(0.0f));
}

TEST(TwoD, AnimationsLoopOrHoldTheLastFrame) {
    kke::SpriteAnim run{ { 4, 5, 6, 7 }, 10.0f, true };
    EXPECT_EQ(run.frameAt(0.0f), 4);
    EXPECT_EQ(run.frameAt(0.25f), 6);
    EXPECT_EQ(run.frameAt(0.45f), 4); // wrapped
    kke::SpriteAnim die{ { 8, 9 }, 4.0f, false };
    EXPECT_EQ(die.frameAt(10.0f), 9);
    EXPECT_TRUE(die.finished(0.6f));
    EXPECT_FALSE(run.finished(100.0f));
}

TEST(TwoD, ABodyFallsLandsAndStandsOnTheFloor) {
    const Tilemap m = level();
    World2D w;
    Body2D b;
    b.position = glm::vec2(2.5f, 4.0f);
    const int id = w.add(b);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f, &m);
    const Body2D* p = w.find(id);
    ASSERT_NE(p, nullptr);
    EXPECT_TRUE(p->onGround);
    EXPECT_NEAR(p->position.y - p->half.y, 1.0f, 1e-3f); // on top of the bottom row
    EXPECT_EQ(p->velocity.y, 0.0f);
}

TEST(TwoD, WallsStopFastBodiesWithoutTunnelling) {
    const Tilemap m = level();
    World2D w;
    Body2D b;
    b.position = glm::vec2(8.5f, 1.5f);
    b.velocity = glm::vec2(400.0f, 0.0f); // 6.7 tiles in one step
    b.gravityScale = 0.0f;
    const int id = w.add(b);
    w.step(1.0f / 60.0f, &m);
    const Body2D* p = w.find(id);
    EXPECT_TRUE(p->hitWall);
    EXPECT_NEAR(p->position.x + p->half.x, 11.0f, 1e-3f); // against the right wall's face
}

TEST(TwoD, OneWayLedgesHoldFromAboveAndLetYouJumpThrough) {
    const Tilemap m = level();
    World2D w;
    Body2D up;
    up.position = glm::vec2(6.5f, 1.5f);
    up.velocity = glm::vec2(0.0f, 14.0f); // jumping up from the floor, through the ledge
    const int a = w.add(up);
    Body2D down;
    down.position = glm::vec2(5.5f, 5.0f); // dropping onto it
    const int c = w.add(down);
    bool aboveLedge = false;
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f, &m);
        if (w.find(a)->position.y - w.find(a)->half.y > 4.0f) aboveLedge = true;
    }
    EXPECT_TRUE(aboveLedge);                                   // went through it on the way up
    EXPECT_NEAR(w.find(c)->position.y - w.find(c)->half.y, 4.0f, 1e-3f); // stands on the ledge (its top is y = 4)
    EXPECT_TRUE(w.find(c)->onGround);
}

TEST(TwoD, SolidBodiesBlockAndTriggersReportOverlaps) {
    World2D w;
    w.gravity = glm::vec2(0.0f);
    Body2D crate;
    crate.position = glm::vec2(3.0f, 0.0f);
    crate.half = glm::vec2(0.5f);
    crate.movable = false;
    w.add(crate);
    Body2D coin;
    coin.position = glm::vec2(-2.0f, 0.0f);
    coin.solid = false;
    coin.movable = false;
    const int coinId = w.add(coin);
    Body2D player;
    player.position = glm::vec2(-4.0f, 0.0f);
    player.velocity = glm::vec2(5.0f, 0.0f);
    const int pid = w.add(player);
    bool gotCoin = false;
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f, nullptr);
        for (auto [x, y] : w.overlaps()) gotCoin = gotCoin || (x == coinId || y == coinId);
    }
    EXPECT_TRUE(gotCoin);
    EXPECT_NEAR(w.find(pid)->position.x + w.find(pid)->half.x, 2.5f, 1e-3f); // stopped at the crate
}

TEST(TwoD, RaysHitTilesAndBodies) {
    const Tilemap m = level();
    World2D w;
    Body2D b;
    b.position = glm::vec2(6.0f, 1.5f);
    b.half = glm::vec2(0.5f);
    const int id = w.add(b);
    glm::vec2 hit;
    int body = 0;
    ASSERT_TRUE(w.raycast(glm::vec2(1.5f, 1.5f), glm::vec2(1, 0), 20.0f, &m, hit, &body));
    EXPECT_NEAR(hit.x, 5.5f, 1e-3f);
    EXPECT_EQ(body, id);
    ASSERT_TRUE(w.raycast(glm::vec2(2.5f, 3.5f), glm::vec2(0, -1), 20.0f, &m, hit, &body));
    EXPECT_NEAR(hit.y, 1.0f, 1e-3f); // the floor's top
    EXPECT_EQ(body, 0);
    EXPECT_FALSE(w.raycast(glm::vec2(4.5f, 3.5f), glm::vec2(0, -1), 1.0f, &m, hit)); // too short
}

TEST(TwoD, ParallaxAndLights) {
    kke::ParallaxLayer far{ 0.2f };
    EXPECT_EQ(far.positionFor(glm::vec2(10.0f, 0.0f)), glm::vec2(8.0f, 0.0f));
    kke::Light2D lamp;
    lamp.position = glm::vec2(0.0f);
    lamp.radius = 4.0f;
    EXPECT_EQ(lamp.lightAt(glm::vec2(5.0f, 0.0f)), glm::vec3(0.0f));
    EXPECT_GT(lamp.lightAt(glm::vec2(1.0f, 0.0f)).r, lamp.lightAt(glm::vec2(3.0f, 0.0f)).r);
}

// The Lua side (kke::ScriptTwoD), without drawing: what it would draw.
TEST(ScriptTwoD, LuaBuildsAMapASpriteOnABodyAndLights) {
    kke::ScriptVM vm;
    kke::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        twod.background(0.1, 0.1, 0.2)
        twod.camera(4, 2, 8)
        map = twod.tilemap { legend = "#o", passable = "o", rows = { "#..o..#", "#######" } }
        body = twod.body { pos = Vec(2.5, 3), size = Vec(0.8, 0.8) }
        hero = twod.sprite { pos = Vec(0, 0), body = body, z = 2 }
        twod.animate(hero, { frames = { 3, 4 }, fps = 10 })
        lamp = twod.light { pos = Vec(2, 2), radius = 3 }
        twod.ambient(0.2, 0.2, 0.2)
        assert(twod.tile(map, 3, 1) == 2)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    for (int i = 0; i < 90; ++i) {
        td.fixedUpdate(1.0f / 60.0f);
        td.update(1.0f / 60.0f);
    }
    // The body landed on the floor (the bottom row's top is y = 1); the sprite rides it.
    std::vector<kke::ScriptTwoD::Quad> quads;
    td.buildQuads(16.0f / 9.0f, quads);
    ASSERT_FALSE(quads.empty());
    EXPECT_EQ(quads.front().color, glm::vec4(0.1f, 0.1f, 0.2f, 1.0f)); // the background first
    // 2 + 7 + the coin = 10 tiles, then the sprite last (z = 2).
    EXPECT_EQ(quads.size(), 1u + 10u + 1u);
    const glm::vec2 c = (quads.back().corners[0] + quads.back().corners[2]) * 0.5f;
    EXPECT_NEAR(c.y, 1.4f, 0.02f);
    // Reloading the script takes away what it made.
    td.release("game.lua");
    td.buildQuads(16.0f / 9.0f, quads);
    EXPECT_EQ(quads.size(), 1u);
    EXPECT_FALSE(vm.runString("twod.sprite{atlas = 'nope'}", "game.lua"));
}
