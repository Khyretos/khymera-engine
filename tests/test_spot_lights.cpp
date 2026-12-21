// G837 step 1: spot lights. A point light with a cone (khy/SpotLight.h, Light::spotInner/spotOuter), the same on the
// CPU (Light::falloffAt, the light probes) and in the lighting block the shaders read, kept by the editor's saved
// edits and by a prefab's light part.

#include "TestEnv.h"
#include "khy/Application.h"
#include "khy/EditorEdits.h"
#include "khy/LightingBlock.h"
#include "khy/Prefab.h"
#include "khy/ScriptLights.h"
#include "khy/SpotLight.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

// A street lamp 6 m up, pointing straight down: full light within 30 degrees, nothing past 45, 20 m of range.
khy::Light streetLamp() {
    khy::Light l;
    l.enabled = true;
    l.isDirectional = false;
    l.position = glm::vec3(0.0f, 6.0f, 0.0f);
    l.direction = glm::vec3(0.0f, -1.0f, 0.0f);
    l.range = 20.0f;
    l.spotInner = 30.0f;
    l.spotOuter = 45.0f;
    return l;
}

// The point on the ground `degrees` from the lamp's axis.
glm::vec3 groundAt(float degrees) { return glm::vec3(6.0f * std::tan(glm::radians(degrees)), 0.0f, 0.0f); }

} // namespace

TEST(SpotLights, TheConeIsFullInsideNothingOutsideAndSmoothBetween) {
    const glm::vec4 cone = khy::spotCone(glm::vec3(0.0f, -2.0f, 0.0f), 30.0f, 45.0f); // the axis need not be unit length
    auto at = [&](float degrees) {
        const float a = glm::radians(degrees);
        return khy::spotShare(cone, glm::vec3(std::sin(a), -std::cos(a), 0.0f));
    };
    EXPECT_FLOAT_EQ(at(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(at(29.0f), 1.0f);
    EXPECT_FLOAT_EQ(at(46.0f), 0.0f);
    EXPECT_FLOAT_EQ(at(120.0f), 0.0f) << "behind the lamp";
    const float mid = at(37.5f);
    EXPECT_GT(mid, 0.05f);
    EXPECT_LT(mid, 0.95f);
    EXPECT_GT(at(33.0f), at(40.0f)) << "it fades the farther from the axis";
    // No cone: everything passes, and the many lights' and key lights' "no spot" record is that.
    EXPECT_EQ(khy::spotCone(glm::vec3(0.0f, -1.0f, 0.0f), 10.0f, 0.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    EXPECT_FLOAT_EQ(khy::spotShare(glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f);
    // An inner past the outer is a hard edge just inside it, never a division by zero; the widest cone is 89 degrees.
    const glm::vec4 hard = khy::spotCone(glm::vec3(0.0f, -1.0f, 0.0f), 50.0f, 40.0f);
    EXPECT_TRUE(std::isfinite(hard.x) && std::isfinite(hard.y) && std::isfinite(hard.w));
    EXPECT_FLOAT_EQ(khy::spotShare(hard, glm::vec3(0.0f, -1.0f, 0.0f)), 1.0f);
    const glm::vec4 wide = khy::spotCone(glm::vec3(0.0f, -1.0f, 0.0f), 0.0f, 170.0f);
    EXPECT_FLOAT_EQ(khy::spotShare(wide, glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f) << "a spot never shines backwards";
}

TEST(SpotLights, ASpotLightsItsPoolAndLeavesTheRestOfTheStreetDark) {
    khy::Light lamp = streetLamp();
    EXPECT_TRUE(lamp.isSpot());
    khy::Light point = lamp;
    point.spotOuter = 0.0f;
    EXPECT_FALSE(point.isSpot());
    EXPECT_EQ(point.spotCone(), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    khy::Light sun = lamp;
    sun.isDirectional = true;
    EXPECT_FALSE(sun.isSpot()) << "a directional light has no cone";

    // Under the lamp and inside its inner cone: as bright as the point light (the cone takes nothing there).
    EXPECT_FLOAT_EQ(lamp.falloffAt(groundAt(0.0f)), point.falloffAt(groundAt(0.0f)));
    EXPECT_FLOAT_EQ(lamp.falloffAt(groundAt(25.0f)), point.falloffAt(groundAt(25.0f)));
    // Past the outer cone the spot leaves the ground dark, where the point light still reaches.
    EXPECT_GT(point.falloffAt(groundAt(55.0f)), 0.1f);
    EXPECT_FLOAT_EQ(lamp.falloffAt(groundAt(55.0f)), 0.0f);
    // Between them, a soft edge.
    const float edge = lamp.falloffAt(groundAt(38.0f));
    EXPECT_GT(edge, 0.0f);
    EXPECT_LT(edge, point.falloffAt(groundAt(38.0f)));
    // The range and the inverse square still apply on top of the cone.
    khy::Light shortReach = lamp;
    shortReach.range = 4.0f;
    EXPECT_FLOAT_EQ(shortReach.falloffAt(groundAt(0.0f)), 0.0f) << "6 m down, 4 m of range";
    khy::Light square = lamp;
    square.inverseSquare = true;
    EXPECT_LT(square.falloffAt(groundAt(0.0f)), lamp.falloffAt(groundAt(0.0f)));
    // Turned to point along +x, the ground right under it goes dark and the wall it faces lights.
    khy::Light turned = lamp;
    turned.direction = glm::vec3(1.0f, 0.0f, 0.0f);
    EXPECT_FLOAT_EQ(turned.falloffAt(groundAt(0.0f)), 0.0f);
    EXPECT_GT(turned.falloffAt(glm::vec3(5.0f, 6.0f, 0.0f)), 0.5f);
}

// The shaders read each key light's cone from the end of the lighting block (LightingBlockData.h spotCones); every
// light that is no spot, on or off, carries (0, 0, 0, 1) so the cone test lets it through.
TEST(SpotLights, TheLightingBlockCarriesEachKeyLightsConeAtItsEnd) {
    khy::Lighting lighting;
    lighting.lights[3] = streetLamp();
    khy::Light point = streetLamp();
    point.spotOuter = 0.0f;
    lighting.lights[4] = point;
    const std::vector<uint8_t> block = khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f));
    const size_t cones = size_t(khy::Lighting::kMaxLights) * sizeof(glm::vec4);
    ASSERT_GE(block.size(), cones);
    std::vector<glm::vec4> read(static_cast<size_t>(khy::Lighting::kMaxLights));
    std::memcpy(read.data(), block.data() + block.size() - cones, cones);
    const glm::vec4 want = lighting.lights[3].spotCone();
    for (int c = 0; c < 4; ++c) EXPECT_FLOAT_EQ(read[3][c], want[c]) << "component " << c;
    EXPECT_LT(read[3].y, 0.0f) << "it points down";
    for (size_t i = 0; i < read.size(); ++i)
        if (i != 3) { EXPECT_EQ(read[i], glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)) << "light " << i << " is no spot"; }
}

TEST(SpotLights, AScriptsSpotKeepsItsConeInAKeySlotAndAsAManyLight) {
    khy::Lighting lighting;
    khy::ScriptLights lights;
    khy::ScriptLights::Desc d;
    d.position = glm::vec3(1.0f, 5.0f, 2.0f);
    d.direction = glm::vec3(0.0f, -1.0f, 0.5f);
    d.spotInner = 20.0f;
    d.spotOuter = 32.0f;
    const int key = lights.add(lighting, "street.lua", d);
    ASSERT_GE(key, 0);
    ASSERT_LT(key, khy::Lighting::kMaxLights);
    const khy::Light& k = lighting.at(key);
    EXPECT_TRUE(k.isSpot());
    EXPECT_EQ(k.direction, d.direction);
    EXPECT_FLOAT_EQ(k.spotInner, 20.0f);
    EXPECT_FLOAT_EQ(k.spotOuter, 32.0f);
    // The key slots full: the next one without shadows is a many light, cone and all.
    lights.setClusterFirst([] { return true; });
    const int many = lights.add(lighting, "street.lua", d);
    ASSERT_GE(many, khy::Lighting::kMaxLights);
    EXPECT_TRUE(lighting.at(many).isSpot());
    EXPECT_EQ(lighting.at(many).spotCone(), k.spotCone());
}

TEST(SpotLights, TheEditorKeepsAScriptSpotsConeAndAPointLightWritesNone) {
    khy::Light lamp = streetLamp();
    lamp.direction = glm::vec3(0.0f, -1.0f, 0.25f);
    const khy::LightOverride o = khy::LightOverride::of(lamp);
    khy::Light back;
    back.isDirectional = false;
    o.applyTo(back);
    EXPECT_EQ(back.position, lamp.position);
    EXPECT_EQ(back.direction, lamp.direction);
    EXPECT_FLOAT_EQ(back.spotInner, 30.0f);
    EXPECT_FLOAT_EQ(back.spotOuter, 45.0f);
    EXPECT_TRUE(back.enabled);

    const std::filesystem::path dir = khy_test::tempRoot() / "khy_spot_edits_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = khy::EditorOverrides::fileIn(dir);
    khy::EditorOverrides out;
    out.lights["street.lua light#1"] = o;
    khy::Light point = lamp;
    point.spotOuter = 0.0f;
    out.lights["street.lua light#2"] = khy::LightOverride::of(point);
    std::string why;
    ASSERT_TRUE(out.save(file, &why)) << why;
    nlohmann::json j;
    {
        std::ifstream in(file); // closed before the folder goes (Windows)
        j = nlohmann::json::parse(in);
    }
    ASSERT_TRUE(j["lights"]["street.lua light#1"].contains("spot"));
    EXPECT_FALSE(j["lights"]["street.lua light#2"].contains("spot")) << "a point light's file stays as it was";
    khy::EditorOverrides read;
    ASSERT_TRUE(read.load(file, &why)) << why;
    const khy::LightOverride& r = read.lights["street.lua light#1"];
    EXPECT_NEAR(r.spotInner, 30.0f, 1e-3f);
    EXPECT_NEAR(r.spotOuter, 45.0f, 1e-3f);
    EXPECT_NEAR(r.travels.z, 0.25f, 1e-3f);
    EXPECT_FLOAT_EQ(read.lights["street.lua light#2"].spotOuter, 0.0f);
    std::filesystem::remove_all(dir);
}

// A prefab's light part shines down its own -y: its Turn aims it, and the copy's turn too. Move into Scene turns a
// script's spot into such a part with rotationForTravels.
TEST(SpotLights, APrefabLightPartAimsByItsTurnAndKeepsItsConeInTheFile) {
    for (const glm::vec3& want : { glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(-1.0f, 0.0f, 0.0f),
                                   glm::normalize(glm::vec3(0.3f, -0.8f, -0.5f)), glm::vec3(0.0f, 1.0f, 0.0f) }) {
        khy::prefab::Part part;
        part.kind = khy::prefab::PartKind::Light;
        part.rotationDegrees = khy::prefab::rotationForTravels(want);
        const glm::vec3 got = khy::prefab::lightTravels(khy::prefab::partWorld(glm::mat4(1.0f), part));
        EXPECT_NEAR(glm::dot(got, want), 1.0f, 1e-4f) << want.x << " " << want.y << " " << want.z;
    }
    // A copy turned a quarter round +z: a lamp pointing down now points along +x.
    khy::prefab::Part down;
    down.kind = khy::prefab::PartKind::Light;
    const glm::mat4 copy = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 turned = khy::prefab::lightTravels(khy::prefab::partWorld(copy, down));
    EXPECT_NEAR(turned.x, 1.0f, 1e-4f);

    khy::prefab::Prefab p;
    p.name = "street_lamp";
    p.model = "assets/shapes/marker.obj";
    khy::prefab::Part lampPart;
    lampPart.name = "light";
    lampPart.kind = khy::prefab::PartKind::Light;
    lampPart.spotInner = 28.0f;
    lampPart.spotOuter = 40.0f;
    p.parts.push_back(lampPart);
    khy::prefab::Part plain = lampPart;
    plain.name = "glow";
    plain.spotInner = plain.spotOuter = 0.0f;
    p.parts.push_back(plain);
    const std::string text = khy::prefab::toJson(p);
    khy::prefab::Prefab back;
    std::string why;
    ASSERT_TRUE(khy::prefab::fromJson(text, back, &why)) << why;
    ASSERT_EQ(back.parts.size(), 2u);
    EXPECT_FLOAT_EQ(back.parts[0].spotInner, 28.0f);
    EXPECT_FLOAT_EQ(back.parts[0].spotOuter, 40.0f);
    EXPECT_FLOAT_EQ(back.parts[1].spotOuter, 0.0f);
    const nlohmann::json j = nlohmann::json::parse(text);
    EXPECT_FALSE(j["parts"][1].contains("spotOuter")) << "a point light part's file stays as it was";
}

// G837 step 2: a spot's shadow draws only the faces of the lamp's cube its cone can reach (bit f = ShadowMap::pointFace's
// face f: 0 +X, 1 -X, 2 +Y, 3 -Y, 4 +Z, 5 -Z).
TEST(SpotLights, ASpotsShadowDrawsOnlyTheCubeFacesItsConeReaches) {
    using khy::ShadowMap;
    const uint32_t down = 1u << 3;
    EXPECT_EQ(ShadowMap::spotFaces({ 0.0f, -1.0f, 0.0f }, 35.0f), down) << "a street lamp: one face";
    EXPECT_EQ(ShadowMap::spotFaces({ 0.0f, -1.0f, 0.0f }, 42.0f), down) << "the side faces start 45 degrees off, less the slack";
    EXPECT_EQ(ShadowMap::spotFaces({ 0.0f, -1.0f, 0.0f }, 50.0f), ShadowMap::kAllPointFaces & ~(1u << 2)) << "wide: every face but up";
    EXPECT_EQ(ShadowMap::spotFaces({ 0.0f, -1.0f, 0.0f }, 0.0f), ShadowMap::kAllPointFaces) << "no cone: a point light";
    EXPECT_EQ(ShadowMap::spotFaces({ 0.0f, 0.0f, 0.0f }, 30.0f), ShadowMap::kAllPointFaces) << "no axis: all, never none";
    // Aimed down and out along +x by 45 degrees: the -Y and +X faces meet under the axis, so both; a narrow cone no more.
    EXPECT_EQ(ShadowMap::spotFaces(glm::normalize(glm::vec3(1.0f, -1.0f, 0.0f)), 10.0f), down | (1u << 0));
    // Every face drawn is one the cone touches: directions inside the cone land only on faces in the mask.
    const glm::vec3 axis = glm::normalize(glm::vec3(0.3f, -1.0f, 0.5f));
    const float outer = 38.0f;
    const uint32_t faces = ShadowMap::spotFaces(axis, outer);
    const glm::vec3 side = glm::normalize(glm::cross(axis, glm::vec3(1.0f, 0.0f, 0.0f)));
    for (int a = 0; a < 36; ++a)
        for (int r = 0; r <= 4; ++r) {
            const float off = glm::radians(outer * float(r) / 4.0f);
            const glm::vec3 ring = glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(10.0f * float(a)), axis) * glm::vec4(side, 0.0f));
            const glm::vec3 d = std::cos(off) * axis + std::sin(off) * ring;
            EXPECT_NE(faces & (1u << ShadowMap::pointFace(d)), 0u) << "a lit direction on a face not drawn, ring " << r << " step " << a;
        }
}

TEST(SpotLights, TheLampShadowPassesAreCountedPerFaceDrawn) {
    khy::Lighting l;
    for (auto& li : l.lights) li.enabled = false;
    khy::Light lamp = streetLamp(); // made a 34 degree spot below: one face
    lamp.castsShadows = true;
    lamp.spotOuter = 34.0f;
    lamp.spotInner = 24.0f;
    l.lights[2] = lamp;
    khy::Light bulb = lamp;
    bulb.spotOuter = 0.0f; // a point light
    l.lights[3] = bulb;
    EXPECT_EQ(lamp.shadowFaces(), 1u << 3);
    EXPECT_EQ(bulb.shadowFaces(), khy::ShadowMap::kAllPointFaces);
    EXPECT_EQ(l.shadowFacesDrawn(), 1 + 6);
    l.shadowsEnabled = false;
    EXPECT_EQ(l.shadowFacesDrawn(), 0) << "shadows off (the phone profiles): none drawn";
}

TEST(SpotLights, TheEditorKeepsAScriptLightsShadowsAndAnOldFileKeepsTheScriptsChoice) {
    khy::Light lamp = streetLamp();
    lamp.castsShadows = true;
    lamp.shadowRange = 12.5f;
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_spot_shadow_edits_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = khy::EditorOverrides::fileIn(dir);
    khy::EditorOverrides out;
    out.lights["street.lua light#1"] = khy::LightOverride::of(lamp);
    std::string why;
    ASSERT_TRUE(out.save(file, &why)) << why;
    khy::EditorOverrides read;
    ASSERT_TRUE(read.load(file, &why)) << why;
    const khy::LightOverride& r = read.lights["street.lua light#1"];
    if (!r.shadows) FAIL() << "nothing there";
    EXPECT_TRUE(*r.shadows);
    EXPECT_NEAR(r.shadowRange, 12.5f, 1e-3f);
    khy::Light back;
    back.isDirectional = false;
    r.applyTo(back);
    EXPECT_TRUE(back.castsShadows);
    EXPECT_NEAR(back.shadowRange, 12.5f, 1e-3f);
    // A file from before step 2 has no "shadows": the script's own choice stays.
    khy::LightOverride old = r;
    old.shadows.reset();
    khy::Light scripted;
    scripted.isDirectional = false;
    scripted.castsShadows = true;
    old.applyTo(scripted);
    EXPECT_TRUE(scripted.castsShadows);
    std::filesystem::remove_all(dir);
}
