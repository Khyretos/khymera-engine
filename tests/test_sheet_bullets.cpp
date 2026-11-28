// Bullets through sheets (kke::ProjectileMaterial::sheet and limitSpeed, the Recht-Ipson rule): a shipping
// container of one-sided 2 mm steel, as game art is (no inner faces). Kees 2026-11-28: bullets through a container,
// slower each wall; physics research 8.3 (research/impact-physics.md) measured the same numbers outside the engine.
#include "kke/MaterialLibrary.h"
#include "kke/Projectiles.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

enum : uint32_t { kSteel = 3 };

// A closed box of single faces, outward, 6 x 2.4 x 2.4 m, centred at `at`.
kke::RigidWorld::BodyId container(kke::RigidWorld& w, const glm::vec3& at) {
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Mesh;
    d.motion = kke::RigidWorld::Motion::Static;
    const glm::vec3 h(3.0f, 1.2f, 1.2f);
    for (int i = 0; i < 8; ++i) d.points.push_back(glm::vec3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z));
    d.indices = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    d.position = at;
    d.material = kSteel;
    return w.add(d);
}

struct Range {
    kke::RigidWorld world;
    kke::Projectiles shots{ world };
    std::vector<kke::Projectiles::Hit> hits;
    kke::ProjectileMaterial steel = kke::Projectiles::steelSheet();
    Range() {
        container(world, glm::vec3(0.0f, 1.2f, 0.0f));
        shots.materialOf = [this](uint32_t) { return steel; };
        shots.onHit = [this](const kke::Projectiles::Hit& h) { hits.push_back(h); };
    }
    // Fires one shot across the container's width (z) at `deg` off straight, and runs it out.
    void fire(const kke::Projectiles::Type& t, float speed, float deg) {
        const float a = glm::radians(deg);
        const glm::vec3 dir(std::sin(a), 0.0f, -std::cos(a));
        shots.fire(glm::vec3(0.0f, 1.2f, 0.0f) - dir * 4.0f, dir * speed, t);
        for (int i = 0; i < 30; ++i) shots.step(1.0f / 60.0f);
    }
    int exits() const {
        int n = 0;
        for (const auto& h : hits) n += h.exit;
        return n;
    }
    float lastExitSpeed() const {
        float v = 0.0f;
        for (const auto& h : hits)
            if (h.exit) v = glm::length(h.velocity);
        return v;
    }
};

kke::Projectiles::Type bb() {
    kke::Projectiles::Type t;
    t.mass = 0.0002f;
    t.diameter = 0.006f;
    t.minSpeed = 5.0f;
    return t;
}

} // namespace

TEST(SheetBullets, APistolGoesThroughBothWallsOfAContainerSlowerEachTime) {
    Range r;
    r.fire(kke::Projectiles::pistol(), 360.0f, 0.0f);
    ASSERT_EQ(r.exits(), 2) << "in the near wall and out the far one";
    float first = 0.0f;
    for (const auto& h : r.hits)
        if (h.exit) {
            first = glm::length(h.velocity);
            break;
        }
    // v_r = m/(m+plug) sqrt(v^2 - v_bl^2), v_bl = 700 m/s x 2 mm / 9 mm = 156 m/s, a 1 g plug on an 8 g bullet.
    // It arrives a little slower than fired (4 m of air drag): 360 m/s at the muzzle would give 289.
    const float in = glm::length(r.hits.front().velocity);
    const float plug = 7850.0f * 3.14159265f * 0.0045f * 0.0045f * 0.002f;
    EXPECT_NEAR(first, 0.008f / (0.008f + plug) * std::sqrt(in * in - 155.6f * 155.6f), 0.5f);
    EXPECT_GT(first, 280.0f);
    EXPECT_LT(r.lastExitSpeed(), first);
    EXPECT_GT(r.lastExitSpeed(), 150.0f);
}

TEST(SheetBullets, WithoutASheetOneSidedArtStopsEveryBullet) {
    Range r;
    r.steel.sheet = 0.0f;
    r.fire(kke::Projectiles::rifle(), 900.0f, 0.0f);
    EXPECT_EQ(r.exits(), 0) << "the old way: no far side found means solid";
}

TEST(SheetBullets, AnAirsoftBBStopsASlantedPistolShotLosesMoreARifleKeepsGoing) {
    Range bbRange;
    bbRange.fire(bb(), 100.0f, 0.0f);
    EXPECT_EQ(bbRange.exits(), 0);

    Range slant;
    slant.steel.ricochetBelow = 0.0f; // the angle alone, no bounce
    slant.fire(kke::Projectiles::pistol(), 360.0f, 50.0f);
    Range straight;
    straight.fire(kke::Projectiles::pistol(), 360.0f, 0.0f);
    float slantOut = 0.0f, straightOut = 0.0f;
    for (const auto& h : slant.hits)
        if (h.exit) {
            slantOut = glm::length(h.velocity);
            break;
        }
    for (const auto& h : straight.hits)
        if (h.exit) {
            straightOut = glm::length(h.velocity);
            break;
        }
    EXPECT_GT(slantOut, 0.0f);
    EXPECT_LT(slantOut, straightOut - 20.0f) << "more wall in the way on the slant";

    Range rifle;
    rifle.fire(kke::Projectiles::rifle(), 850.0f, 0.0f);
    EXPECT_EQ(rifle.exits(), 2);
    EXPECT_GT(rifle.lastExitSpeed(), 650.0f);
}

TEST(SheetBullets, AHundredBulletsCostLittle) {
    Range r;
    for (int i = 0; i < 100; ++i) {
        const float a = glm::radians(float(i % 20) * 2.0f - 20.0f);
        const glm::vec3 dir(std::sin(a), 0.0f, -std::cos(a));
        r.shots.fire(glm::vec3(0.0f, 0.4f + float(i / 20) * 0.4f, 0.0f) - dir * 4.0f, dir * 360.0f, kke::Projectiles::pistol());
    }
    const auto t0 = std::chrono::steady_clock::now();
    r.shots.step(1.0f / 60.0f); // 360 m/s x 1/60 s = 6 m: every shot crosses both walls in this step
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("[ bullets ] 100 pistol shots through a 2 mm steel container in one step: %.3f ms, %d exits\n", ms, r.exits());
    EXPECT_GE(r.exits(), 150);
    EXPECT_LT(ms, 5.0);
}

TEST(SheetBullets, TheSharedMaterialsSayHowTheyTakeBulletsAndAGameCanChangeIt) {
    const kke::ProjectileMaterial steel = kke::Projectiles::fromMaterial("steel");
    EXPECT_EQ(steel.limitSpeed, 700.0f);
    EXPECT_GT(steel.sheet, 0.0f);
    EXPECT_EQ(steel.ricochetBelow, 30.0f);
    const kke::ProjectileMaterial card = kke::Projectiles::fromMaterial("cardboard");
    EXPECT_EQ(card.sheet, 0.005f);
    EXPECT_LT(card.limitSpeed, 20.0f);
    EXPECT_EQ(kke::Projectiles::fromMaterial("wood").limitSpeed, 0.0f);
    EXPECT_EQ(kke::Projectiles::fromMaterial("no such thing").resistance, kke::Projectiles::brick().resistance);

    // A game makes its containers bullet-proof: one number.
    kke::MaterialLibrary lib;
    std::string why;
    ASSERT_TRUE(lib.add({ { "armour_plate", { { "like", "steel" }, { "bullet_limit", 5000 } } } }, &why)) << why;
    EXPECT_EQ(lib.find("armour_plate")->bulletLimit, 5000.0f);
    Range r;
    r.steel.limitSpeed = lib.find("armour_plate")->bulletLimit;
    r.fire(kke::Projectiles::rifle(), 850.0f, 0.0f);
    EXPECT_EQ(r.exits(), 0);
}

TEST(SheetBullets, ScriptsFireThroughWhatABodyIsMadeOf) {
    kke::RigidWorld world;
    kke::ScriptBreakables sb{ world };
    kke::ScriptVM vm;
    sb.bind(vm);
    const kke::RigidWorld::BodyId box = container(world, glm::vec3(0.0f, 1.2f, 0.0f));
    std::map<std::string, double> kept;
    vm.registerFunction("test", "box", [box](lua_State* L) {
        lua_pushinteger(L, lua_Integer(box));
        return 1;
    });
    vm.registerFunction("test", "keep", [&kept](lua_State* L) {
        kept[lua_tostring(L, 1)] = lua_isboolean(L, 2) ? double(lua_toboolean(L, 2)) : lua_tonumber(L, 2);
        return 0;
    });
    ASSERT_TRUE(vm.runString(R"(
        local BOX = test.box()
        bullet.made(BOX, "steel")
        local hits = bullet.fire(Vec(0, 1.2, 4), Vec(0, 0, -360))
        local exits = 0
        for _, h in ipairs(hits) do if h.exit then exits = exits + 1 end end
        test.keep("exits", exits)
        test.keep("out1", hits[1].out)
        test.keep("steel", hits[1].material == "steel")
        -- a game makes it armour: one number in the shared table
        materials.define { armour = { like = "steel", bullet_limit = 50000 } }
        bullet.made(BOX, "armour")
        test.keep("stopped", bullet.fire(Vec(0, 1.2, 4), Vec(0, 0, -360))[1].stopped)
        test.keep("bb", #bullet.fire(Vec(0, 1.2, 4), Vec(0, 0, -100), { mass = 0.0002, diameter = 0.006, min_speed = 5 }))
    )", "test.lua"));
    EXPECT_EQ(kept["exits"], 2.0);
    EXPECT_GT(kept["out1"], 270.0);
    EXPECT_LT(kept["out1"], 300.0);
    EXPECT_EQ(kept["steel"], 1.0);
    EXPECT_EQ(kept["stopped"], 1.0);
    EXPECT_EQ(kept["bb"], 1.0) << "a BB stays in the first wall";
}

// A plate (breakable.plate) is its own material to a bullet, not the world's default (concrete), without bullet.made.
TEST(SheetBullets, APlateIsWhatItIsMadeOfToABullet) {
    kke::RigidWorld world;
    kke::ScriptBreakables sb{ world };
    kke::ScriptVM vm;
    sb.bind(vm);
    std::map<std::string, double> kept;
    vm.registerFunction("test", "keep", [&kept](lua_State* L) {
        kept[lua_tostring(L, 1)] = lua_isboolean(L, 2) ? double(lua_toboolean(L, 2)) : lua_tonumber(L, 2);
        return 0;
    });
    ASSERT_TRUE(vm.runString(R"(
        breakable.plate{ pos = Vec(0, 1.2, 0), size = Vec(1.4, 1.4, 0.002), material = "steel" }
        local hits = bullet.fire(Vec(0, 1.2, 4), Vec(0, 0, -360))
        test.keep("steel", hits[1].material == "steel")
        test.keep("through", hits[1].through)
    )", "test.lua"));
    EXPECT_EQ(kept["steel"], 1.0);
    EXPECT_EQ(kept["through"], 1.0) << "a pistol goes through 2 mm steel";
}
