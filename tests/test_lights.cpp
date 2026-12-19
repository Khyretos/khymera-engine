// More than 4 lights (ENG-G07): how far a point light reaches, which lights
// get the point-shadow slots, and the slots Lua scripts place lights in
// (light.* in docs/SCRIPTING.md).
#include "khy/Application.h"
#include "khy/LightingBlock.h"
#include "khy/ScriptLights.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using khy::Light;
using khy::Lighting;
using khy::ScriptLights;

namespace {

Light pointAt(const glm::vec3& p, float range) {
    Light l;
    l.enabled = true;
    l.isDirectional = false;
    l.position = p;
    l.range = range;
    return l;
}

} // namespace

TEST(Lights, SixteenSlots) {
    EXPECT_EQ(Lighting::kMaxLights, 16);
    // A new light reaches everywhere, like every light before ranges existed.
    EXPECT_EQ(Light{}.range, 0.0f);
}

// G420 forward+ lamps: with cluster-first on, a lamp without shadows takes a many-lights slot (16 and up, walked per cell),
// a lamp with shadows still a key slot; off (or never set), lamps fill the key slots first as before.
TEST(ScriptLights, ClusterFirstSendsShadowlessLampsToTheManyLights) {
    khy::ScriptLights::Desc lamp;
    lamp.range = 6.0f;
    khy::ScriptLights::Desc shadowed = lamp;
    shadowed.shadows = true;
    {
        khy::Lighting lighting;
        khy::ScriptLights script;
        EXPECT_LT(script.add(lighting, "t", lamp), khy::Lighting::kMaxLights) << "unset: a key slot";
        script.setClusterFirst([] { return false; });
        EXPECT_LT(script.add(lighting, "t", lamp), khy::Lighting::kMaxLights) << "off: a key slot";
    }
    khy::Lighting lighting;
    khy::ScriptLights script;
    script.setClusterFirst([] { return true; });
    const int a = script.add(lighting, "t", lamp);
    EXPECT_GE(a, khy::Lighting::kMaxLights);
    ASSERT_EQ(lighting.manyLights.size(), 1u);
    EXPECT_TRUE(lighting.manyLights[0].enabled);
    EXPECT_FLOAT_EQ(lighting.manyLights[0].range, 6.0f);
    const int s = script.add(lighting, "t", shadowed);
    EXPECT_GE(s, 2);
    EXPECT_LT(s, khy::Lighting::kMaxLights) << "shadows need a key slot";
    EXPECT_TRUE(lighting.lights[static_cast<size_t>(s)].castsShadows);
    // A freed many slot is taken again.
    script.remove(lighting, a);
    EXPECT_EQ(script.add(lighting, "t", lamp), a);
    EXPECT_EQ(script.count("t"), 2u);
}

TEST(Lights, WithoutAManyLightsPassTheNearestTakeTheKeySlots) {
    khy::Lighting lighting;
    khy::ScriptLights script;
    khy::ScriptLights::Desc desc;
    desc.range = 5.0f;
    // Twenty lamps in a row, the far ones made first: the key slots fill with those.
    for (int i = 19; i >= 0; --i) {
        desc.position = glm::vec3(0.0f, 1.0f, 10.0f * static_cast<float>(i));
        ASSERT_GE(script.add(lighting, "t", desc), 0);
    }
    const khy::Light sun = lighting.lights[0];
    khy::foldManyLights(lighting, glm::vec3(0.0f));
    EXPECT_TRUE(lighting.manyLights.empty());
    EXPECT_EQ(lighting.lights[0].enabled, sun.enabled);
    float furthest = 0.0f;
    for (size_t i = 2; i < lighting.lights.size(); ++i) {
        ASSERT_TRUE(lighting.lights[i].enabled);
        furthest = std::max(furthest, lighting.lights[i].position.z);
    }
    EXPECT_FLOAT_EQ(furthest, 130.0f); // the 14 nearest of the 20
}

TEST(Lights, FalloffIsOneAtTheLightAndZeroAtRange) {
    const Light l = pointAt(glm::vec3(1.0f, 2.0f, 3.0f), 10.0f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(1.0f, 2.0f, 3.0f)), 1.0f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(6.0f, 2.0f, 3.0f)), 0.87890625f); // (1 - 0.5^4)^2
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(1.0f, 12.0f, 3.0f)), 0.0f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(1.0f, 2.0f, 40.0f)), 0.0f);
}

TEST(Lights, NoRangeAndDirectionalReachEverywhere) {
    EXPECT_FLOAT_EQ(pointAt(glm::vec3(0.0f), 0.0f).falloffAt(glm::vec3(500.0f, 0.0f, 0.0f)), 1.0f);
    Light sun = pointAt(glm::vec3(0.0f), 5.0f);
    sun.isDirectional = true;
    EXPECT_FLOAT_EQ(sun.falloffAt(glm::vec3(500.0f, 0.0f, 0.0f)), 1.0f);
}

// Task 133c round 2: a lamp can thin out with the square of the distance as well, 1 / (1 + d^2),
// for a torch in the dark; off, the old even pool stays (every other game's look).
TEST(Lights, InverseSquareFallsOffWithDistance) {
    Light l = pointAt(glm::vec3(0.0f), 0.0f);
    l.inverseSquare = true;
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(0.0f)), 1.0f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(1.0f, 0.0f, 0.0f)), 0.5f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(0.0f, 3.0f, 0.0f)), 0.1f);
    l.range = 10.0f; // with a range: both fades together
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(5.0f, 0.0f, 0.0f)), 0.87890625f / 26.0f);
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(12.0f, 0.0f, 0.0f)), 0.0f);
    l.inverseSquare = false;
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(5.0f, 0.0f, 0.0f)), 0.87890625f);
    EXPECT_FLOAT_EQ(khy::lampFalloff(3.0f, 0.0f, true), 0.1f); // the probes' lamps use the same
    l.isDirectional = true;
    l.inverseSquare = true;
    EXPECT_FLOAT_EQ(l.falloffAt(glm::vec3(500.0f, 0.0f, 0.0f)), 1.0f); // never the sun
}

TEST(ScriptLights, InverseSquareReachesTheLight) {
    Lighting lighting;
    ScriptLights sl;
    ScriptLights::Desc d;
    d.inverseSquare = true;
    const int s = sl.add(lighting, "torch.lua", d);
    ASSERT_GE(s, 0);
    EXPECT_TRUE(lighting.lights[static_cast<size_t>(s)].inverseSquare);
}

TEST(Lights, PointShadowSlotsGoToTheFirstCastingLights) {
    Lighting lighting;
    for (int i : {2, 5, 7, 9, 11}) {
        lighting.lights[static_cast<size_t>(i)] = pointAt(glm::vec3(float(i), 0.0f, 0.0f), 0.0f);
        lighting.lights[static_cast<size_t>(i)].castsShadows = true;
    }
    lighting.lights[3] = pointAt(glm::vec3(0.0f), 0.0f); // no shadows
    lighting.lights[0].castsShadows = true;              // the sun: cascades, never a point slot
    const auto slots = lighting.pointShadowSlots();
    for (int i = 0; i < Lighting::kMaxLights; ++i) {
        const int want = i == 2 ? 0 : i == 5 ? 1 : i == 7 ? 2 : i == 9 ? 3 : -1; // 11 is the fifth: no slot left
        EXPECT_EQ(slots[static_cast<size_t>(i)], want) << "light " << i;
    }
    lighting.shadowsEnabled = false;
    for (int s : lighting.pointShadowSlots()) EXPECT_EQ(s, -1);
}

// Task 133c: one point light's shadows can be ray-traced (a carried torch): the first enabled
// light that casts point shadows with rayShadows set, none while shadows are off.
TEST(Lights, RayShadowLightIsTheFirstCastingLightWithRays) {
    Lighting lighting;
    EXPECT_EQ(lighting.rayShadowLight(), -1);
    lighting.lights[3] = pointAt(glm::vec3(1.0f), 8.0f);
    lighting.lights[3].rayShadows = true; // rays, but no shadows: not it
    lighting.lights[5] = pointAt(glm::vec3(2.0f), 8.0f);
    lighting.lights[5].castsShadows = true; // shadows, no rays: not it
    EXPECT_EQ(lighting.rayShadowLight(), -1);
    lighting.lights[7] = pointAt(glm::vec3(3.0f), 8.0f);
    lighting.lights[7].castsShadows = lighting.lights[7].rayShadows = true;
    lighting.lights[9] = lighting.lights[7];
    EXPECT_EQ(lighting.rayShadowLight(), 7);
    lighting.lights[7].enabled = false; // switched off: the next one
    EXPECT_EQ(lighting.rayShadowLight(), 9);
    lighting.lights[0].castsShadows = lighting.lights[0].rayShadows = true; // the sun is never it
    lighting.lights[0].isDirectional = true;
    EXPECT_EQ(lighting.rayShadowLight(), 9);
    lighting.shadowsEnabled = false;
    EXPECT_EQ(lighting.rayShadowLight(), -1);
}

TEST(ScriptLights, RaysAskForRayTracedShadows) {
    Lighting lighting;
    ScriptLights sl;
    ScriptLights::Desc d;
    d.shadows = true;
    d.rays = true;
    const int s = sl.add(lighting, "torch.lua", d);
    ASSERT_GE(s, 0);
    EXPECT_TRUE(lighting.lights[static_cast<size_t>(s)].rayShadows);
    EXPECT_EQ(lighting.rayShadowLight(), s);
    d.rays = false;
    const int plain = sl.add(lighting, "torch.lua", d);
    ASSERT_GE(plain, 0);
    EXPECT_FALSE(lighting.lights[static_cast<size_t>(plain)].rayShadows);
}

TEST(ScriptLights, AddTakesTheFirstFreeSlotAfterTheSun) {
    Lighting lighting;
    lighting.lights[1].enabled = true; // a game's own lamp
    ScriptLights sl;
    ScriptLights::Desc d;
    d.position = glm::vec3(1.0f, 2.0f, 3.0f);
    d.color = glm::vec3(1.0f, 0.5f, 0.25f);
    d.intensity = 3.0f;
    d.range = 8.0f;
    d.shadows = true;
    const int s = sl.add(lighting, "a.lua", d);
    ASSERT_EQ(s, 2);
    const Light& l = lighting.lights[2];
    EXPECT_TRUE(l.enabled);
    EXPECT_FALSE(l.isDirectional);
    EXPECT_EQ(l.position, d.position);
    EXPECT_EQ(l.color, d.color);
    EXPECT_FLOAT_EQ(l.intensity, 3.0f);
    EXPECT_FLOAT_EQ(l.range, 8.0f);
    EXPECT_TRUE(l.castsShadows);
    EXPECT_TRUE(sl.owns(2, "a.lua"));
    EXPECT_FALSE(sl.owns(2, "b.lua"));
    EXPECT_FALSE(sl.owns(1, "a.lua"));
}

TEST(ScriptLights, ASwitchedOffLightKeepsItsSlot) {
    Lighting lighting;
    ScriptLights sl;
    const int a = sl.add(lighting, "a.lua", {});
    lighting.lights[static_cast<size_t>(a)].enabled = false; // light.set(id, {on = false})
    const int b = sl.add(lighting, "a.lua", {});
    EXPECT_NE(a, b);
    EXPECT_EQ(sl.count("a.lua"), 2u);
}

TEST(ScriptLights, FullThenFreedByRemove) {
    Lighting lighting;
    ScriptLights sl;
    // From slot 2: 0 is the sun and 1 the mood's fill light, which the mood and the clock switch every frame.
    for (int i = 2; i < Lighting::kMaxLights; ++i) EXPECT_EQ(sl.add(lighting, "a.lua", {}), i);
    ScriptLights::Desc shadowed;
    shadowed.shadows = true;
    EXPECT_EQ(sl.add(lighting, "a.lua", shadowed), -1); // the key slots are full: no room for a light with shadows
    EXPECT_TRUE(lighting.lights[0].enabled); // the sun stays
    sl.remove(lighting, 7);
    EXPECT_FALSE(lighting.lights[7].enabled);
    EXPECT_FALSE(sl.owns(7, "a.lua"));
    EXPECT_EQ(sl.count("a.lua"), size_t(Lighting::kMaxLights - 3));
    EXPECT_EQ(sl.add(lighting, "b.lua", {}), 7);
}

TEST(ScriptLights, PastTheKeySlotsLightsGoToTheManyLights) {
    // ENG-F08: with the 16 key slots full, a light without shadows becomes one of the many lights (slot 16 and up).
    Lighting lighting;
    ScriptLights sl;
    for (int i = 2; i < Lighting::kMaxLights; ++i) sl.add(lighting, "a.lua", {});
    ScriptLights::Desc lamp;
    lamp.position = glm::vec3(1.0f, 2.0f, 3.0f);
    lamp.range = 0.0f; // everywhere: many lights need a reach, so they get the default
    const int slot = sl.add(lighting, "a.lua", lamp);
    EXPECT_EQ(slot, Lighting::kMaxLights);
    ASSERT_EQ(lighting.manyLights.size(), 1u);
    EXPECT_TRUE(lighting.manyLights[0].enabled);
    EXPECT_FLOAT_EQ(lighting.manyLights[0].range, Lighting::kDefaultManyRange);
    EXPECT_EQ(lighting.at(slot).position, glm::vec3(1.0f, 2.0f, 3.0f));
    EXPECT_TRUE(sl.owns(slot, "a.lua"));
    sl.remove(lighting, slot);
    EXPECT_FALSE(lighting.manyLights[0].enabled);
    EXPECT_EQ(sl.add(lighting, "b.lua", {}), Lighting::kMaxLights); // a freed many light is reused
    EXPECT_EQ(lighting.manyLights.size(), 1u);
}

TEST(ScriptLights, AManyLightKeepsItsInverseSquareFalloff) {
    // G593 r5 (Windows 4e75014fb): street lamps past the key slots lit flat disks; inverse square was dropped there.
    Lighting lighting;
    ScriptLights sl;
    for (int i = 2; i < Lighting::kMaxLights; ++i) sl.add(lighting, "a.lua", {});
    ScriptLights::Desc lamp;
    lamp.inverseSquare = true;
    lamp.range = 11.0f;
    const int slot = sl.add(lighting, "town.lua", lamp);
    ASSERT_GE(slot, Lighting::kMaxLights);
    EXPECT_TRUE(lighting.at(slot).inverseSquare);
    EXPECT_FALSE(lighting.at(sl.add(lighting, "town.lua", {})).inverseSquare); // and a plain one stays plain
}

TEST(ScriptLights, ReleaseAllTakesOnlyThatScriptsLights) {
    Lighting lighting;
    ScriptLights sl;
    const int a1 = sl.add(lighting, "a.lua", {});
    const int b1 = sl.add(lighting, "b.lua", {});
    const int a2 = sl.add(lighting, "a.lua", {});
    sl.releaseAll(lighting, "a.lua");
    EXPECT_FALSE(lighting.lights[static_cast<size_t>(a1)].enabled);
    EXPECT_FALSE(lighting.lights[static_cast<size_t>(a2)].enabled);
    EXPECT_TRUE(lighting.lights[static_cast<size_t>(b1)].enabled);
    EXPECT_EQ(sl.count("a.lua"), 0u);
    EXPECT_EQ(sl.count("b.lua"), 1u);
    EXPECT_TRUE(sl.owns(b1, "b.lua"));
}

TEST(ScriptLights, ClearTakesEveryScriptsLights) {
    Lighting lighting;
    lighting.lights[3].enabled = true; // a game's own lamp stays
    ScriptLights sl;
    const int a = sl.add(lighting, "a.lua", {});
    const int b = sl.add(lighting, "b.lua", {});
    sl.clear(lighting);
    EXPECT_FALSE(lighting.lights[static_cast<size_t>(a)].enabled);
    EXPECT_FALSE(lighting.lights[static_cast<size_t>(b)].enabled);
    EXPECT_TRUE(lighting.lights[3].enabled);
    EXPECT_TRUE(lighting.lights[0].enabled);
    EXPECT_EQ(sl.count("a.lua") + sl.count("b.lua"), 0u);
}

TEST(ScriptLights, AnotherScriptNeverTakesASwitchedOffLight) {
    Lighting lighting;
    ScriptLights sl;
    const int a = sl.add(lighting, "a.lua", {});
    lighting.lights[static_cast<size_t>(a)].enabled = false; // a.lua switched it off; it is still a.lua's
    const int b = sl.add(lighting, "b.lua", {});
    EXPECT_NE(a, b);
    EXPECT_TRUE(sl.owns(a, "a.lua"));
    EXPECT_FALSE(sl.owns(a, "b.lua"));
}

// Shaders that declare their own copy of the lighting UBO's start must keep
// the light count of engine/shaders/lighting_ubo.glsl, or every field after the
// lights (viewProj above all) is read from the wrong offset. ENG-G07 first
// missed model_instanced.vert this way: instanced models vanished.
TEST(Lights, EveryShaderCopyOfTheUboHasAllLights) {
    const std::filesystem::path dir = std::filesystem::path(KHY_SOURCE_DIR) / "engine" / "shaders";
    const std::string want = "GPULight lights[" + std::to_string(Lighting::kMaxLights) + "];";
    int copies = 0;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        std::ifstream f(e.path());
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string text = ss.str();
        if (text.find("uniform LightingUBO") == std::string::npos || e.path().filename() == "lighting_ubo.glsl") continue;
        ++copies;
        EXPECT_NE(text.find(want), std::string::npos) << e.path().filename() << " must declare " << want;
        EXPECT_NE(text.find("vec4 params;"), std::string::npos) << e.path().filename() << ": GPULight needs its third vec4, params";
    }
    EXPECT_GE(copies, 6);
}
