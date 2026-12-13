// ENG-F19: the 2D toolkit's pure parts (khy/TwoD.h).

#include "TestEnv.h"
#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"
#include "khy/TwoD.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using khy::Body2D;
using khy::Tilemap;
using khy::World2D;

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
    khy::SpriteAnim run{ { 4, 5, 6, 7 }, 10.0f, true };
    EXPECT_EQ(run.frameAt(0.0f), 4);
    EXPECT_EQ(run.frameAt(0.25f), 6);
    EXPECT_EQ(run.frameAt(0.45f), 4); // wrapped
    khy::SpriteAnim die{ { 8, 9 }, 4.0f, false };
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
    khy::ParallaxLayer far{ 0.2f };
    EXPECT_EQ(far.positionFor(glm::vec2(10.0f, 0.0f)), glm::vec2(8.0f, 0.0f));
    khy::Light2D lamp;
    lamp.position = glm::vec2(0.0f);
    lamp.radius = 4.0f;
    EXPECT_EQ(lamp.lightAt(glm::vec2(5.0f, 0.0f)), glm::vec3(0.0f));
    EXPECT_GT(lamp.lightAt(glm::vec2(1.0f, 0.0f)).r, lamp.lightAt(glm::vec2(3.0f, 0.0f)).r);
}

// A hill: 45-degree ramps up to a one-tile top and down again.
Tilemap hill() {
    Tilemap m;
    m.fromText({
                   "#............#",
                   "#............#",
                   "#...../#\\....#",
                   "#..../###\\...#",
                   "##############",
               },
               "#/\\");
    m.setSlope(2, 0.0f, 1.0f);
    m.setSlope(3, 1.0f, 0.0f);
    return m;
}

TEST(TwoD, SlopesAreSolidBelowTheirLine) {
    const Tilemap m = hill();
    glm::vec2 lr;
    ASSERT_TRUE(m.slope(m.at(5, 1), &lr));
    EXPECT_EQ(lr, glm::vec2(0.0f, 1.0f));
    EXPECT_FLOAT_EQ(m.slopeSurface(5, 1, 5.25f), 1.25f);
    EXPECT_FLOAT_EQ(m.slopeSurface(9, 1, 9.25f), 1.75f);
    EXPECT_FLOAT_EQ(m.slopeSurface(5, 1, 99.0f), 2.0f); // clamped to the cell: its high side
    // Boxes leave the ramps out; shapes add one triangle per ramp tile.
    float boxArea = 0.0f, shapeArea = 0.0f;
    for (const Tilemap::Box& b : m.solidBoxes()) boxArea += (b.max.x - b.min.x) * (b.max.y - b.min.y);
    for (const Tilemap::Shape& sh : m.solidShapes()) {
        for (size_t i = 0; i < sh.points.size(); ++i) {
            const glm::vec2 a = sh.points[i], b = sh.points[(i + 1) % sh.points.size()];
            shapeArea += 0.5f * (a.x * b.y - b.x * a.y); // counter-clockwise: positive
        }
    }
    EXPECT_FLOAT_EQ(boxArea, 14.0f + 5.0f + 3.0f + 2.0f + 2.0f);
    EXPECT_NEAR(shapeArea, boxArea + 4.0f * 0.5f, 1e-4f);
}

TEST(TwoD, BodiesWalkUpAndDownSlopesWithoutLeavingTheGround) {
    const Tilemap m = hill();
    World2D w;
    Body2D b;
    b.position = glm::vec2(2.5f, 1.5f);
    const int id = w.add(b);
    for (int i = 0; i < 10; ++i) w.step(1.0f / 60.0f, &m); // settle on the floor
    ASSERT_TRUE(w.find(id)->onGround);
    float top = 0.0f;
    int airborne = 0, onSlope = 0;
    for (int i = 0; i < 150; ++i) {
        w.find(id)->velocity.x = 5.0f;
        w.step(1.0f / 60.0f, &m);
        const Body2D& p = *w.find(id);
        airborne += !p.onGround;
        onSlope += p.onSlope;
        top = std::max(top, p.position.y - p.half.y);
        // On a ramp, the box's centre stands on the line.
        if (p.position.x > 5.05f && p.position.x < 6.95f) {
            EXPECT_NEAR(p.position.y - p.half.y, p.position.x - 4.0f, 0.01f) << "x " << p.position.x;
        }
        if (p.position.x > 8.05f && p.position.x < 9.95f) {
            EXPECT_NEAR(p.position.y - p.half.y, 11.0f - p.position.x, 0.01f) << "x " << p.position.x;
        }
    }
    const Body2D& p = *w.find(id);
    EXPECT_EQ(airborne, 0);       // up, over the top and down again, always on the ground
    EXPECT_GT(onSlope, 30);
    EXPECT_NEAR(top, 3.0f, 0.01f); // over the top tile
    EXPECT_NEAR(p.position.x + p.half.x, 13.0f, 1e-3f); // walked on to the right wall
    EXPECT_NEAR(p.position.y - p.half.y, 1.0f, 1e-3f);
}

TEST(TwoD, ASlopesHighSideIsAWallAndItsFaceIsAFloor) {
    Tilemap m;
    m.fromText({ "#.........#", "#.../.....#", "###########" }, "#/");
    m.setSlope(2, 0.0f, 1.0f);
    World2D w;
    Body2D walker;
    walker.position = glm::vec2(7.5f, 1.5f);
    walker.velocity = glm::vec2(-6.0f, 0.0f);
    const int a = w.add(walker);
    Body2D dropped;
    dropped.position = glm::vec2(1.5f, 2.5f);
    const int c = w.add(dropped);
    for (int i = 0; i < 60; ++i) {
        w.find(a)->velocity.x = -6.0f;
        if (i == 30) w.find(c)->position = glm::vec2(4.25f, 2.5f); // drop it onto the ramp
        w.step(1.0f / 60.0f, &m);
    }
    EXPECT_TRUE(w.find(a)->hitWall);
    EXPECT_NEAR(w.find(a)->position.x - w.find(a)->half.x, 5.0f, 1e-3f); // stopped at the ramp's high side
    const Body2D& d = *w.find(c);
    EXPECT_TRUE(d.onGround);
    EXPECT_TRUE(d.onSlope);
    EXPECT_NEAR(d.position.y - d.half.y, 1.25f, 1e-3f);
    EXPECT_NEAR(d.groundNormal.x, -std::sqrt(0.5f), 1e-4f);
    EXPECT_NEAR(d.groundNormal.y, std::sqrt(0.5f), 1e-4f);
}

TEST(TwoD, RaysHitTheSlopeLine) {
    const Tilemap m = hill();
    World2D w;
    glm::vec2 hit;
    ASSERT_TRUE(w.raycast(glm::vec2(5.25f, 4.0f), glm::vec2(0, -1), 10.0f, &m, hit));
    EXPECT_NEAR(hit.y, 1.25f, 1e-4f);
    ASSERT_TRUE(w.raycast(glm::vec2(2.0f, 1.5f), glm::vec2(1, 0), 10.0f, &m, hit));
    EXPECT_NEAR(hit.x, 5.5f, 1e-4f); // across the ramp at height 0.5 above its foot
}

TEST(TwoD, SeveralMapsCollideTogether) {
    Tilemap floor, wall;
    floor.fromText({ "........", "########" }, "#");
    wall.fromText({ "...#", "...#" }, "#");
    World2D w;
    Body2D b;
    b.position = glm::vec2(1.5f, 1.5f);
    b.velocity = glm::vec2(8.0f, 0.0f);
    const int id = w.add(b);
    const Tilemap* maps[] = { &floor, &wall };
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f, maps);
    EXPECT_TRUE(w.find(id)->onGround);
    EXPECT_NEAR(w.find(id)->position.x + w.find(id)->half.x, 3.0f, 1e-3f);
}

// The Lua side (khy::ScriptTwoD), without drawing: what it would draw.
TEST(ScriptTwoD, LuaBuildsAMapASpriteOnABodyAndLights) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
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
    std::vector<khy::ScriptTwoD::Quad> quads;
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

// Bug G19 (the 2D kit, 2026-11-24): bodies had their own numbers, so twod.remove(arrowBody) took away
// the hero's sprite of the same number. Every kind now shares one id space.
TEST(ScriptTwoD, RemovingABodyNeverRemovesASpriteWithTheSameNumber) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        hero = twod.sprite { pos = Vec(0, 0), z = 2 }
        lamp = twod.light { pos = Vec(2, 2), radius = 3 }
        arrow = twod.body { pos = Vec(5, 3), size = Vec(0.4, 0.1), gravity = 0 }
        ids = { hero, lamp, arrow }
        for i = 1, #ids do for j = i + 1, #ids do assert(ids[i] ~= ids[j], "two things share id " .. ids[i]) end end
        twod.remove(arrow)
        twod.animate(hero) -- errors if the hero's sprite went with the arrow's body
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    EXPECT_TRUE(td.world().bodies().empty()) << "the body is gone";
}

TEST(ScriptTwoD, LuaSlopesFromTheLegendAndBodiesClimbThem) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        map = twod.tilemap { legend = "#/ab", slopes = { a = { 0, 0.5 }, b = { 0.5, 1 } },
                             rows = { "#...........#", "#.........ab#", "#.../########", "#############" } }
        hero = twod.body { pos = Vec(1.5, 1.5), size = Vec(0.8, 0.9) }
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    int slopeTicks = 0;
    for (int i = 0; i < 240; ++i) {
        const std::string hero = std::to_string(td.world().bodies().front().id);
        ASSERT_TRUE(vm.runString("twod.velocity(" + hero + ", 5, select(2, twod.velocity(" + hero + "))); assert(type(twod.state(" + hero +
                                     ").slope) == 'boolean')",
                                 "check.lua"))
            << vm.errors().back().message;
        td.fixedUpdate(1.0f / 60.0f);
        slopeTicks += td.world().bodies().front().onSlope;
    }
    const khy::Body2D& b = td.world().bodies().front();
    EXPECT_GT(slopeTicks, 15); // up the 45-degree ramp, then the gentle one
    EXPECT_NEAR(b.position.y - b.half.y, 2.8f, 0.01f); // on the gentle ramp, its centre at x = 11.6 on the line
    EXPECT_NEAR(b.position.x + b.half.x, 12.0f, 1e-3f); // against the wall
}

// Per-pixel lights on normal-mapped sprites: the CPU mirror of engine/shaders/sprite2d.frag.
TEST(TwoD, NormalMappedPixelsFaceTheLight) {
    khy::Light2D lamp;
    lamp.position = glm::vec2(0.0f);
    lamp.radius = 6.0f;
    lamp.height = 1.0f;
    const glm::vec2 at(2.0f, 0.0f); // the lamp is to the left
    const glm::vec3 flat = lamp.lightAt(at, glm::vec3(0.0f, 0.0f, 1.0f));
    // A flat normal lights as a sprite without a normal map.
    EXPECT_NEAR(flat.r, lamp.lightAt(at).r, 1e-5f);
    // Leaning towards the lamp: brighter; away: darker; facing right away: dark.
    const float s = std::sqrt(0.5f);
    EXPECT_GT(lamp.lightAt(at, glm::vec3(-s, 0.0f, s)).r, flat.r * 1.5f);
    EXPECT_LT(lamp.lightAt(at, glm::vec3(s, 0.0f, s)).r, flat.r * 0.5f);
    EXPECT_EQ(lamp.lightAt(at, glm::vec3(1.0f, 0.0f, 0.0f)), glm::vec3(0.0f));
    // Up or down doesn't matter for a lamp level with it.
    EXPECT_NEAR(lamp.lightAt(at, glm::vec3(0.0f, s, s)).r, lamp.lightAt(at, glm::vec3(0.0f, -s, s)).r, 1e-6f);
    // Beyond its radius, nothing.
    EXPECT_EQ(lamp.lightAt(glm::vec2(7.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f)), glm::vec3(0.0f));
}

// How the shader turns a normal map's right and up into the world: with the
// sprite's turn, its flips and Tiled's diagonal flip.
TEST(ScriptTwoD, NormalMapsTurnAndFlipWithTheSprite) {
    using khy::ScriptTwoD;
    const glm::vec2 cell[4] = { { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f } };
    const glm::vec2 square[4] = { { 0.0f, 0.0f }, { 2.0f, 0.0f }, { 2.0f, 2.0f }, { 0.0f, 2.0f } };
    auto near = [](const glm::vec4& a, const glm::vec4& b) { return glm::length(a - b) < 1e-5f; };
    EXPECT_TRUE(near(ScriptTwoD::textureAxes(square, cell), glm::vec4(1, 0, 0, 1)));
    // Flipped left-right: the image's right points left.
    glm::vec2 flipped[4];
    for (int k = 0; k < 4; ++k) flipped[k] = glm::vec2(1.0f - cell[k].x, cell[k].y);
    EXPECT_TRUE(near(ScriptTwoD::textureAxes(square, flipped), glm::vec4(-1, 0, 0, 1)));
    // Upside down.
    for (int k = 0; k < 4; ++k) flipped[k] = glm::vec2(cell[k].x, 1.0f - cell[k].y);
    EXPECT_TRUE(near(ScriptTwoD::textureAxes(square, flipped), glm::vec4(1, 0, 0, -1)));
    // Over the diagonal (a and b swapped): right is down, up is left.
    for (int k = 0; k < 4; ++k) flipped[k] = glm::vec2(cell[k].y, cell[k].x);
    EXPECT_TRUE(near(ScriptTwoD::textureAxes(square, flipped), glm::vec4(0, -1, -1, 0)));
    // Turned a quarter anticlockwise, and stretched: still unit directions.
    const glm::vec2 turned[4] = { { 0.0f, 0.0f }, { 0.0f, 3.0f }, { -1.0f, 3.0f }, { -1.0f, 0.0f } };
    EXPECT_TRUE(near(ScriptTwoD::textureAxes(turned, cell), glm::vec4(0, 1, -1, 0)));
}

TEST(ScriptTwoD, LuaNormalMapsAndLightHeights) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_two_d_normals";
    std::filesystem::create_directories(dir);
    for (const char* f : { "rock.png", "rock_n.png" }) std::ofstream(dir / f) << "png";
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(twod.atlas("rock", "rock.png", 2, 2, { normal = "rock_n.png" }) == "rock")
        local ok, why = twod.atlas("bad", "rock.png", 2, 2, { normal = "missing_n.png" })
        assert(ok == nil and why:find("missing_n.png"))
        assert(not pcall(twod.atlas, "worse", "rock.png", 2, 2, { normal = "../escape.png" }))
        twod.sprite { atlas = "rock", pos = Vec(0, 0) }
        twod.light { pos = Vec(1, 0), radius = 4, height = 0.5 }
        twod.ambient(0.1, 0.1, 0.1)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // The flat mirror: ambient plus the lamp's falloff, whatever its height.
    const glm::vec3 lit = td.lightAt(glm::vec2(0.0f), true);
    khy::Light2D lamp;
    lamp.position = glm::vec2(1.0f, 0.0f);
    lamp.radius = 4.0f;
    EXPECT_NEAR(lit.r, 0.1f + lamp.lightAt(glm::vec2(0.0f)).r, 1e-5f);
    EXPECT_EQ(td.lightAt(glm::vec2(0.0f), false), glm::vec3(1.0f));
    std::filesystem::remove_all(dir);
}

TEST(ScriptTwoD, TheShaderGetsTheLightsNearestTheView) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.bind(vm);
    // 70 lights: 64 far to the right, 6 in view; the 6 must be among those drawn.
    ASSERT_TRUE(vm.runString(R"(
        twod.camera(0, 0, 10)
        for i = 1, 64 do twod.light { pos = Vec(1000 + i * 10, 0), radius = 2 } end
        for i = 1, 6 do twod.light { pos = Vec(i - 3, 0), radius = 2, color = Vec(0.5, 0, 0) } end
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    const std::vector<const khy::Light2D*> shown = td.lightsInView(1.0f, 64);
    ASSERT_EQ(shown.size(), 64u);
    int inView = 0;
    for (const khy::Light2D* l : shown)
        if (std::abs(l->position.x) < 10.0f) ++inView;
    EXPECT_EQ(inView, 6);
    EXPECT_EQ(td.lightsInView(1.0f, 100).size(), 70u);
}

// 2D shadows: a wall between the lamp and a point darkens it; the wall's own face stays lit.
TEST(TwoD, ShadowMapsHideWhatIsBehindAWall) {
    khy::Light2D lamp;
    lamp.position = glm::vec2(0.0f);
    lamp.radius = 10.0f;
    lamp.shadows = true;
    lamp.shadowDepth = 0.4f;
    // A box from x = 3 to 4, y = -1 to 1, as four edges.
    const std::vector<glm::vec2> box = { { 3, -1 }, { 4, -1 }, { 4, -1 }, { 4, 1 }, { 4, 1 }, { 3, 1 }, { 3, 1 }, { 3, -1 } };
    khy::ShadowMap2D map;
    map.build(lamp, box);
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(2.0f, 0.0f)), 1.0f, 1e-6f); // in front
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(3.2f, 0.1f)), 1.0f, 1e-6f); // its lit face
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(6.0f, 0.2f)), 0.0f, 1e-6f); // behind
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(6.0f, 4.0f)), 1.0f, 1e-6f); // beside its shadow
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(-6.0f, 0.0f)), 1.0f, 1e-6f); // the other way
    // Every direction the box doesn't cover reaches the radius.
    EXPECT_EQ(*std::max_element(map.distance.begin(), map.distance.end()), 10.0f);
    EXPECT_NEAR(*std::min_element(map.distance.begin(), map.distance.end()), 3.0f, 1e-4f);
    // A box straddling the direction where angles wrap (pi to -pi) shadows both sides of it.
    const std::vector<glm::vec2> left = { { -3, -1 }, { -3, 1 } };
    map.build(lamp, left);
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(-6.0f, 0.01f)), 0.0f, 1e-6f);
    EXPECT_NEAR(map.visibility(lamp, glm::vec2(-6.0f, -0.01f)), 0.0f, 1e-6f);
    // Beyond the radius nothing counts.
    const std::vector<glm::vec2> far = { { 20, -1 }, { 20, 1 } };
    map.build(lamp, far);
    EXPECT_EQ(*std::min_element(map.distance.begin(), map.distance.end()), 10.0f);
}

TEST(ScriptTwoD, LuaShadowsFromTilesRigidBodiesAndOccluders) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        twod.ambient(0, 0, 0)
        twod.tilemap { legend = "#=", oneway = "=", rows = { "....#.......", "....#..===..", "....#.......", "############" } }
        twod.light { pos = Vec(2, 2.5), radius = 12, shadows = true }
        pillar = twod.occluder { points = { Vec(9, 1.5), Vec(9, 3.5) }, closed = false }
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    std::vector<glm::vec2> edges;
    td.shadowSegments(edges);
    EXPECT_FALSE(edges.empty());
    EXPECT_EQ(edges.size() % 2, 0u);
    // The column at x = 4..5 hides x = 6 from the lamp at x = 2; x = 3 sees it.
    EXPECT_GT(td.lightAt(glm::vec2(3.0f, 2.5f), true).r, 0.1f);
    EXPECT_EQ(td.lightAt(glm::vec2(6.0f, 2.5f), true).r, 0.0f);
    // The one-way plank casts nothing: move the lamp past the column and look under the plank.
    ASSERT_TRUE(vm.runString("twod.light { pos = Vec(8, 3.5), radius = 6, shadows = true }", "more.lua"));
    EXPECT_GT(td.lightAt(glm::vec2(8.0f, 1.2f), true).r, 0.0f);
    // The occluder hides x = 10.5 from that lamp; removing it lights it.
    const float before = td.lightAt(glm::vec2(10.5f, 2.5f), true).r;
    ASSERT_TRUE(vm.runString("twod.remove(pillar)", "game.lua"));
    EXPECT_GT(td.lightAt(glm::vec2(10.5f, 2.5f), true).r, before + 0.05f);
    // A rigid body casts a shadow too.
    td.release("more.lua");
    ASSERT_TRUE(vm.runString("crate = twod.rigid { pos = Vec(3, 1.5), size = Vec(0.6, 0.6), kind = 'static' }", "game.lua"));
    EXPECT_EQ(td.lightAt(glm::vec2(3.8f, 0.6f), true).r, 0.0f); // below-right of the crate, seen from the lamp
    EXPECT_FALSE(vm.runString("twod.occluder { points = { Vec(0, 0) } }", "game.lua"));
}

TEST(TwoD, BodiesWalkOverAWideHillTop) {
    Tilemap m;
    m.fromText({
                   "#..............#",
                   "#..............#",
                   "#...../##\\.....#",
                   "#..../####\\....#",
                   "################",
               },
               "#/\\");
    m.setSlope(2, 0.0f, 1.0f);
    m.setSlope(3, 1.0f, 0.0f);
    World2D w;
    Body2D b;
    b.position = glm::vec2(2.5f, 1.5f);
    b.half = glm::vec2(0.3f, 0.45f);
    const int id = w.add(b);
    float maxX = 0.0f, maxY = 0.0f;
    for (int i = 0; i < 600; ++i) {
        w.find(id)->velocity.x = 4.0f;
        w.step(1.0f / 60.0f, &m);
        maxX = std::max(maxX, w.find(id)->position.x);
        maxY = std::max(maxY, w.find(id)->position.y);
    }
    EXPECT_GT(maxY, 3.4f);  // went over the top (its feet at 3)
    EXPECT_GT(maxX, 13.0f); // and down the far side to the wall
}

// G252: the 2D cave clamped its camera for a 4:3 window, so a wide one showed the void past the level's left wall.
TEST(ScriptTwoD, BoundsKeepTheViewInsideTheLevelForAnyWindow) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString("twod.bounds(0, 0, 30, 12); twod.camera(2, 6, 12)", "game.lua"))
        << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // 16:9, 12 tall: 21.33 wide, so the centre stops 10.67 in from either side.
    EXPECT_NEAR(td.boundedCamera(16.0f / 9.0f).x, 32.0f / 3.0f, 1e-4f);
    EXPECT_NEAR(td.boundedCamera(4.0f / 3.0f).x, 8.0f, 1e-4f);
    EXPECT_NEAR(td.boundedCamera(16.0f / 9.0f).y, 6.0f, 1e-4f);
    ASSERT_TRUE(vm.runString("twod.camera(29, 6)", "game.lua"));
    EXPECT_NEAR(td.boundedCamera(16.0f / 9.0f).x, 30.0f - 32.0f / 3.0f, 1e-4f);
    // A window wider than the level: centred on it.
    EXPECT_NEAR(td.boundedCamera(4.0f).x, 15.0f, 1e-4f);
    // Lifted: the camera goes where it is told.
    ASSERT_TRUE(vm.runString("twod.bounds()", "game.lua"));
    EXPECT_NEAR(td.boundedCamera(16.0f / 9.0f).x, 29.0f, 1e-4f);
}
