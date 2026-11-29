// The cookbook (docs/cookbook/): the code the pages quote is the code these
// tests run. Lua recipes must compile, the play-to-make ones run on a fake
// world, and the cookbook game's C++ helpers (games/cookbook/*.h) behave
// the way the pages say.

#include "Bindings.h"
#include "khy/Steps.h"
#include "PhysicsRecipes.h"
#include "Procedural.h"

#include "FakePlayWorld.h"
#include "cookbook_recipes.h"

#include "khy/GroundMist.h"
#include "khy/InputMap.h"
#include "khy/LuaAux.h"
#include "khy/PlayScript.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <tuple>
#include <SDL3/SDL.h>

namespace {

const char* recipe(const std::string& path) {
    for (const CookbookRecipe& r : kCookbookRecipes)
        if (path == r.path) return r.lua;
    return nullptr;
}

class FakeInput : public khy::InputState {
public:
    std::map<std::pair<int, int>, float> values;
    void set(khy::SourceKind k, int code, float v) { values[{ int(k), code }] = v; }
    float value(const khy::InputSource& s, const std::vector<uint32_t>*) const override {
        auto it = values.find({ int(s.kind), s.code });
        return it == values.end() ? 0.0f : it->second;
    }
};

} // namespace

TEST(Cookbook, EveryLuaRecipeCompiles) {
    ASSERT_GT(std::size(kCookbookRecipes), 20u);
    khy::ScriptVM vm;
    lua_State* L = vm.state();
    for (const CookbookRecipe& r : kCookbookRecipes) {
        const std::string name = std::string("@") + r.path;
        const int status = luaL_loadbufferx(L, r.lua, std::strlen(r.lua), name.c_str(), "t");
        EXPECT_EQ(status, LUA_OK) << r.path << ": " << (lua_isstring(L, -1) ? lua_tostring(L, -1) : "");
        lua_pop(L, 1);
    }
}

TEST(Cookbook, PlayRecipeKnocksOverScoresAndStandsBackUp) {
    khy::ScriptVM vm;
    FakePlayWorld world;
    khy::bindPlayBlocks(vm, world);
    const uint32_t person = world.add("person");
    const char* lua = recipe("play/ouch.lua");
    ASSERT_NE(lua, nullptr);
    ASSERT_TRUE(vm.runString(lua, "ouch.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);

    khy::firePlayHit(vm, { person, "ball", glm::vec3(0.0f), glm::vec3(1.0f), "person" }); // not the bat
    EXPECT_TRUE(world.ragdolls.empty());
    khy::firePlayHit(vm, { person, "bat", glm::vec3(1.0f), glm::vec3(3, 1, 0), "person" });
    ASSERT_EQ(world.ragdolls.size(), 1u);
    EXPECT_EQ(world.points, 1.0);
    ASSERT_FALSE(world.said.empty());
    EXPECT_EQ(world.said.back(), "Ouch!");
    EXPECT_TRUE(world.isDown(person));

    vm.updateTimers(vm.now() + 3.1);
    EXPECT_FALSE(world.isDown(person));
    EXPECT_TRUE(vm.errors().empty());
}

TEST(Cookbook, BatLuaDoesWhatTheBatGraphDoes) {
    khy::ScriptVM vm;
    FakePlayWorld world;
    khy::bindPlayBlocks(vm, world);
    const uint32_t person = world.add("person");
    ASSERT_TRUE(vm.runString(recipe("play/bat.lua"), "bat.lua"));
    khy::firePlayHit(vm, { person, "bat", glm::vec3(1, 1, 1), glm::vec3(4, 1, 0), "person" });
    ASSERT_EQ(world.ragdolls.size(), 1u);
    EXPECT_EQ(world.ragdolls[0].second, glm::vec3(4, 1, 0));
    ASSERT_EQ(world.sounds.size(), 1u);
    EXPECT_EQ(world.sounds[0], "wood");
}

TEST(Cookbook, SpringArrivesWithoutOvershootAtAnyFrameRate) {
    for (float dt : { 1.0f / 30.0f, 1.0f / 240.0f }) {
        float x = 0.0f, v = 0.0f, highest = 0.0f;
        for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, 2.0f, dt)) {
            cookbook::springTowards(x, v, 10.0f, 0.2f, dt);
            highest = std::max(highest, x);
        }
        EXPECT_NEAR(x, 10.0f, 0.01f) << dt;
        EXPECT_LE(highest, 10.0f + 1e-3f) << dt;
    }
    // Halfway after one half-life (from rest, it lags a little: critically
    // damped, not exponential), and the same at both frame rates.
    float a = 0.0f, av = 0.0f, b = 0.0f, bv = 0.0f;
    for (int i = 0; i < 30; ++i) cookbook::springTowards(a, av, 1.0f, 0.5f, 1.0f / 60.0f);
    for (int i = 0; i < 120; ++i) cookbook::springTowards(b, bv, 1.0f, 0.5f, 1.0f / 240.0f);
    EXPECT_NEAR(a, b, 1e-4f);
    EXPECT_GT(a, 0.3f);
    EXPECT_LT(a, 0.7f);
}

TEST(Cookbook, ShakeGrowsWithTraumaSquared) {
    EXPECT_EQ(cookbook::shakeOffset(0.0f, 1.7f), glm::vec3(0.0f));
    float small = 0.0f, big = 0.0f;
    for (int i = 0; i < 200; ++i) {
        const float t = static_cast<float>(i) * 0.01f;
        small = std::max(small, glm::length(cookbook::shakeOffset(0.5f, t)));
        big = std::max(big, glm::length(cookbook::shakeOffset(1.0f, t)));
    }
    EXPECT_NEAR(small / big, 0.25f, 0.02f); // (0.5)^2
    EXPECT_LE(big, 6.0f * std::sqrt(3.0f));
}

TEST(Cookbook, TurnTowardsStopsAtTheLimit) {
    const glm::vec3 ahead(0, 0, 1), side(1, 0, 0);
    const glm::quat full = cookbook::turnTowards(ahead, side, 180.0f);
    EXPECT_NEAR(glm::dot(full * ahead, side), 1.0f, 1e-4f);
    const glm::quat limited = cookbook::turnTowards(ahead, side, 30.0f);
    EXPECT_NEAR(glm::degrees(std::acos(glm::dot(limited * ahead, ahead))), 30.0f, 0.01f);
    const glm::quat none = cookbook::turnTowards(ahead, ahead, 30.0f);
    EXPECT_NEAR(glm::dot(none * ahead, ahead), 1.0f, 1e-6f);
    EXPECT_NEAR(glm::dot(cookbook::turnTowards(ahead, -ahead, 180.0f) * ahead, -ahead), 1.0f, 1e-4f);
}

TEST(Cookbook, BindingsDoWhatTheInputPageSays) {
    khy::InputMap in;
    cookbook::addCookbookBindings(in);
    FakeInput keys;
    double now = 0.0;
    auto frame = [&] { in.update(keys, now += 1.0 / 60.0); };

    keys.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1.0f);
    frame();
    EXPECT_TRUE(in.pressed("camera.next"));
    keys.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0.0f);
    frame();

    // Hold Q: the charge starts after the hold time; letting go throws.
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_Q, 1.0f);
    frame();
    EXPECT_FALSE(in.held("throw.charge"));
    for (int i = 0; i < 30; ++i) frame();
    EXPECT_TRUE(in.held("throw.charge"));
    EXPECT_FALSE(in.pressed("throw"));
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_Q, 0.0f);
    frame();
    EXPECT_TRUE(in.pressed("throw"));

    // R alone does nothing; Ctrl+R resets.
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_R, 1.0f);
    frame();
    EXPECT_FALSE(in.pressed("level.reset"));
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_R, 0.0f);
    frame();
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_LCTRL, 1.0f);
    frame();
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_R, 1.0f);
    frame();
    EXPECT_TRUE(in.pressed("level.reset"));
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_R, 0.0f);
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_LCTRL, 0.0f);
    frame();

    // Zoom: X in, Z out, a trigger half-pulled is part-way.
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_X, 1.0f);
    frame();
    EXPECT_FLOAT_EQ(in.axis("zoom"), 1.0f);
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_X, 0.0f);
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_Z, 1.0f);
    frame();
    EXPECT_FLOAT_EQ(in.axis("zoom"), -1.0f);
    keys.set(khy::SourceKind::Key, SDL_SCANCODE_Z, 0.0f);
    keys.set(khy::SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.55f);
    frame();
    EXPECT_NEAR(in.axis("zoom"), 0.5f, 0.01f); // (0.55 - 0.1 deadzone) / 0.9
}

#if KHY_ENABLE_JOLT
TEST(Cookbook, CrateLandsWhereTheRaySaysTheGroundIs) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld world(s);
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.motion = khy::RigidWorld::Motion::Static;
    floor.halfExtents = glm::vec3(10.0f, 0.5f, 10.0f);
    floor.position = glm::vec3(0.0f, 1.5f, 0.0f); // top at 2 m
    world.add(floor);

    float height = 0.0f;
    ASSERT_TRUE(cookbook::groundBelow(world, glm::vec3(0.0f, 10.0f, 0.0f), height));
    EXPECT_NEAR(height, 2.0f, 1e-3f);
    EXPECT_FALSE(cookbook::groundBelow(world, glm::vec3(50.0f, 10.0f, 0.0f), height));

    const auto crate = cookbook::dropCrate(world, glm::vec3(0.0f, 6.0f, 0.0f));
    for (int i = 0; i < 240; ++i) world.step(1.0f / 60.0f);
    EXPECT_NEAR(world.position(crate).y, 2.3f, 0.05f); // resting on the floor
}
#endif

// mist.lua in a game with a third-person camera and no player.position()
// (khy_demo before 2026-11-12): the recipe used to push the mist at the
// camera, which floats behind and above the character, over the mist's
// top, so the mist never moved. It pushes where the camera looks, on the
// mist's floor, and the mist parts there.
TEST(Cookbook, MistRecipePartsTheMistUnderAThirdPersonCamera) {
    const char* lua = recipe("mist.lua");
    ASSERT_NE(lua, nullptr);
    khy::ScriptVM vm;
    khy::GroundMistSettings settings;
    khy::GroundMist mist(settings);
    mist.follow(glm::vec3(0.0f));
    glm::vec3 character(-8.0f, 0.0f, 0.0f); // feet
    auto cameraAt = [&] { return character + glm::vec3(0.0f, 4.5f, 6.0f); }; // behind and above
    vm.registerFunction("mood", "set", [](lua_State*) { return 0; });
    vm.registerFunction("input", "define", [](lua_State*) { return 0; });
    vm.registerFunction("input", "pressed", [](lua_State* L) {
        lua_pushboolean(L, 0);
        return 1;
    });
    vm.registerFunction("camera", "position", [&](lua_State* L) {
        khy::ScriptVM::pushVec3(L, cameraAt());
        return 1;
    });
    vm.registerFunction("camera", "target", [&](lua_State* L) {
        khy::ScriptVM::pushVec3(L, character + glm::vec3(0.0f, 1.5f, 0.0f));
        return 1;
    });
    vm.registerFunction("mist", "set", [&](lua_State* L) {
        khy::GroundMistSettings s = mist.settings();
        s.coverage = 1.0f; // a blanket, so "less here" means a push did it
        s.thickness = khy::ScriptVM::fieldNumber(L, 1, "thickness", s.thickness);
        mist.configure(s);
        return 0;
    });
    vm.registerFunction("mist", "push", [&](lua_State* L) {
        mist.push(khy::ScriptVM::toVec3(L, 1), static_cast<float>(lua_tonumber(L, 2)), khy::ScriptVM::toVec3(L, 3));
        return 0;
    });
    vm.registerFunction("mist", "at", [&](lua_State* L) {
        const glm::vec3 p = khy::ScriptVM::toVec3(L, 1);
        lua_pushnumber(L, static_cast<lua_Number>(mist.mistAt(p.x, p.z)));
        return 1;
    });
    vm.registerFunction("mist", "info", [&](lua_State* L) {
        lua_createtable(L, 0, 2);
        lua_pushnumber(L, 0.0);
        lua_setfield(L, -2, "ms");
        lua_pushinteger(L, static_cast<lua_Integer>(mist.pushesLanded()));
        lua_setfield(L, -2, "pushes");
        return 1;
    });
    ASSERT_TRUE(vm.runString(lua, "mist.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    const float before = mist.mistAt(4.0f, 0.0f);
    ASSERT_GT(before, 0.4f);
    uint32_t landed = 0;
    for (int f = 0; f < 180; ++f) { // 3 s at 4 m/s along +x: ends at x = 4
        character.x += 4.0f / 60.0f;
        vm.callHook("Think", 1.0 / 60.0);
        mist.update(1.0f / 60.0f);
        landed += mist.pushesLanded();
    }
    EXPECT_TRUE(vm.errors().empty()) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_GT(landed, 150u);                               // nearly every frame's push reached the mist
    EXPECT_LT(mist.mistAt(4.0f, 0.0f), before * 0.25f);    // it parted where the character is
    EXPECT_GT(mist.mistAt(cameraAt().x, cameraAt().z), 0.4f); // 6 m to the side of the path, under the camera, nothing happened
}
