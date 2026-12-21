#include "TestEnv.h"
#include "khy/Application.h"
#include "khy/ContactShadows.h"
#include "khy/DevTools.h"
#include "khy/EngineSettings.h"
#include "khy/HardwareTarget.h"
#include "khy/LightingBlock.h"
#include "khy/SettingsCatalog.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

using khy::EngineSettings;

TEST(EngineSettings, DefaultsRoundTripThroughJson) {
    EngineSettings defaults;
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(defaults)), defaults);
}

TEST(EngineSettings, ModifiedValuesRoundTrip) {
    EngineSettings s;
    s.graphics.fullscreen = true;
    s.graphics.vsync = false;
    s.graphics.frameRateLimit = 144.0f;
    s.graphics.fieldOfView = 90.0f;
    s.graphics.shadows = false;
    s.graphics.shadowResolution = 1024;
    s.graphics.msaa = 2;
    s.graphics.brightness = 1.5f;
    s.graphics.uiScale = 1.25f;
    s.graphics.showDebugOverlay = false;
    s.graphics.autoLod = false;
    s.graphics.lodBias = 1.75f;
    s.graphics.lodFade = 0.5f;
    s.graphics.lodBusyCopies = 20000;
    s.graphics.impostors = false;
    s.graphics.frameGeneration = true;
    s.graphics.textureStreaming = false;
    s.graphics.textureDetail = 0.5f;
    s.graphics.textureMemoryMb = 2048;
    s.audio.master = 10;
    s.audio.music = 0;
    s.audio.effects = 100;
    s.audio.muteWhenUnfocused = false;
    s.controls.mouseSensitivity = 2.5f;
    s.controls.invertY = true;
    s.controls.keyBindings["jump"] = "J";
    s.gameplay.difficulty = "hard";
    s.gameplay.maxPhysicsStepsPerFrame = 4;
    s.gameplay.showDamageNumbers = false;
    s.custom["favoriteColor"] = "teal";
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)), s);
}

// FSR 3 frame generation (ENG-F14): off unless the player turns it on.
TEST(EngineSettings, FrameGenerationIsOffByDefaultAndKept) {
    EXPECT_FALSE(EngineSettings{}.graphics.frameGeneration);
    EngineSettings s;
    s.graphics.frameGeneration = true;
    EXPECT_TRUE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.frameGeneration);
}

TEST(EngineSettings, CmaaIsOffByDefaultAndKept) {
    EXPECT_FALSE(EngineSettings{}.graphics.cmaa);
    EngineSettings s;
    s.graphics.cmaa = true;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_TRUE(back.graphics.cmaa);
    EXPECT_FALSE(back == EngineSettings{});
}

TEST(EngineSettings, LiteShadingIsOffByDefaultKeptAndLeavesOnlyOffFeaturesOut) {
    constexpr uint32_t kFogGrid = 512u; // the volumetric fog grid is left out while volumetricFog is off (its default)
    EngineSettings s;
    EXPECT_FALSE(s.graphics.liteShading);
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 0u); // off: every lighting part stays
    s.graphics.liteShading = true;
    EXPECT_TRUE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.liteShading);
    EXPECT_FALSE(s == EngineSettings{});
    // Clouds shadows on (default 1) and contact shadows on (default): nothing may be left out.
    s.graphics.cloudShadows = 1.0f;
    s.graphics.contactShadows = true;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), kFogGrid);
    s.graphics.cloudShadows = 0.0f;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 2u | kFogGrid);
    s.graphics.contactShadows = false;
    s.graphics.shadowRays = "khy";
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 2u | kFogGrid); // ray shadows still use the lookup
    s.graphics.shadowRays = "off";
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 6u | kFogGrid);
    // Decals and weather: only when the decals are off AND the weather on surfaces is 0.
    EXPECT_TRUE(s.graphics.surfaceDecals);
    s.graphics.surfaceDecals = false;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 6u | kFogGrid); // weather on surfaces still 1
    s.graphics.weatherSurfaces = 0.0f;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 14u | kFogGrid);
    s.graphics.liteShading = false;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 0u);
    EXPECT_FALSE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.surfaceDecals);
    // Lamp highlights: the point lights' GGX highlight is left out (bit 1024) only while they are off.
    s.graphics.liteShading = true;
    EXPECT_TRUE(s.graphics.lampHighlights);
    const uint32_t withHighlights = khy::liteShadingBits(s.graphics);
    s.graphics.lampHighlights = false;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), withHighlights | 1024u);
    EXPECT_FALSE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.lampHighlights);
    s.graphics.lampHighlights = true;
    // G420 clustered lamps: on by default (20 Dec), an off kept by the saved file, and no lite bit of its own.
    EXPECT_TRUE(s.graphics.clusteredLamps);
    const uint32_t beforeClustered = khy::liteShadingBits(s.graphics);
    s.graphics.clusteredLamps = false;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), beforeClustered);
    EXPECT_FALSE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.clusteredLamps);
    s.graphics.clusteredLamps = true;
    // Lean surfaces (G462): bit 2048, on its own (lite shading on or off), off by default, kept by the saved file.
    EXPECT_FALSE(s.graphics.leanShading);
    const uint32_t withoutLean = khy::liteShadingBits(s.graphics);
    s.graphics.leanShading = true;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), withoutLean | 2048u) << "3D clouds on: no lean sky, it would wipe them out (G495)";
    s.graphics.cloudVolume = 0.0f;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), withoutLean | 2048u | 4096u); // flat clouds: the lean sky (4096) comes too
    EXPECT_TRUE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.leanShading);
    s.graphics.liteShading = false;
    EXPECT_EQ(khy::liteShadingBits(s.graphics), 2048u | 4096u) << "lean surfaces stand without lite shading";
    s.graphics.cloudVolume = 1.0f;
    s.graphics.leanShading = false;
    s.graphics.liteShading = true;
    // Fog: the ground mist code is left out only at groundMist 0, the volumetric grid only while volumetricFog is off.
    s.graphics.liteShading = true;
    s.graphics.groundMist = 0.0f;
    EXPECT_NE(khy::liteShadingBits(s.graphics) & 256u, 0u);
    s.graphics.groundMist = 0.5f;
    EXPECT_EQ(khy::liteShadingBits(s.graphics) & 256u, 0u);
    s.graphics.volumetricFog = true;
    EXPECT_EQ(khy::liteShadingBits(s.graphics) & 512u, 0u);
}

TEST(EngineSettings, ShadowLodBiasIsTwoByDefaultKeptAndClamped) {
    EXPECT_EQ(EngineSettings{}.graphics.shadowLodBias, 2);
    EngineSettings s;
    s.graphics.shadowLodBias = 0;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back.graphics.shadowLodBias, 0);
    EXPECT_FALSE(back == EngineSettings{});
    s.graphics.shadowLodBias = 9;
    s.sanitize();
    EXPECT_EQ(s.graphics.shadowLodBias, 2);
}

TEST(EngineSettings, HashedAlphaIsOffByDefaultAndKept) {
    EXPECT_FALSE(EngineSettings{}.graphics.hashedAlpha);
    EngineSettings s;
    s.graphics.hashedAlpha = true;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_TRUE(back.graphics.hashedAlpha);
    EXPECT_FALSE(back == EngineSettings{});
}

TEST(EngineSettings, ContactHalfRateIsOnByDefaultAndKept) {
    // PF10 (21 Dec): half the contact-shadow pixels a frame is the default (0.088 -> 0.076 ms, same picture).
    EXPECT_TRUE(EngineSettings{}.graphics.contactHalfRate);
    EXPECT_TRUE(khy::ContactShadowSettings{}.halfRate);
    EngineSettings s;
    s.graphics.contactHalfRate = false;
    EXPECT_FALSE(khy::settingsFromJson(khy::settingsToJson(s)).graphics.contactHalfRate);
    EXPECT_FALSE(s == EngineSettings{});
}

// PF10: fast edge smoothing (FXAA) is an option beside SMAA: off unless picked, kept, and part of "same settings".
TEST(EngineSettings, FxaaIsOffByDefaultAndKept) {
    EXPECT_FALSE(EngineSettings{}.graphics.fxaa);
    EngineSettings s;
    s.graphics.fxaa = true;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_TRUE(back.graphics.fxaa);
    EXPECT_FALSE(back == EngineSettings{}) << "a changed FXAA row counts as a changed setting";
}

// PF6: hair shadow detail is Fast by default (PC n106: a third of Full's cost, the same up close), kept through the file,
// clamped to Full .. Fast; the Low and High presets are Fast too.
TEST(EngineSettings, HairShadowDetailIsFastByDefaultKeptAndClamped) {
    EXPECT_EQ(EngineSettings{}.graphics.hairShadowDetail, 2);
    EngineSettings s;
    s.graphics.hairShadowDetail = 0;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back.graphics.hairShadowDetail, 0);
    EXPECT_FALSE(back == EngineSettings{}) << "a changed row counts as a changed setting";
    EXPECT_EQ(khy::settingsFromJson(R"({"graphics": {"hairShadowDetail": 9}})").graphics.hairShadowDetail, 2);
    EXPECT_EQ(khy::settingsFromJson(R"({"graphics": {"hairShadowDetail": -3}})").graphics.hairShadowDetail, 0);
    EngineSettings low;
    khy::applyQualityPreset(low, khy::QualityPreset::Low);
    EXPECT_EQ(low.graphics.hairShadowDetail, 2);
    EngineSettings high;
    high.graphics.hairShadowDetail = 0;
    khy::applyQualityPreset(high, khy::QualityPreset::High);
    EXPECT_EQ(high.graphics.hairShadowDetail, 2);
}

TEST(EngineSettings, LevelOfDetailDefaultsToOnAndTheBiasIsClamped) {
    EngineSettings s;
    EXPECT_TRUE(s.graphics.autoLod);
    EXPECT_FLOAT_EQ(s.graphics.lodBias, 2.0f); // task 194: the higher-detail default
    EXPECT_EQ(s.graphics.lodBusyCopies, 10000); // task 194b: busy scenes draw full detail less far
    EngineSettings busy = khy::settingsFromJson(R"({"graphics": {"lodBusyCopies": -5}})");
    busy.sanitize();
    EXPECT_EQ(busy.graphics.lodBusyCopies, 0);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"lodBias": 99}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.lodBias, 4.0f);
    wild.graphics.lodBias = 0.0f;
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.lodBias, 0.25f);
    EXPECT_FLOAT_EQ(s.graphics.lodFade, 0.0f); // TD-19: no dither by default
    EngineSettings fade = khy::settingsFromJson(R"({"graphics": {"lodFade": 5}})");
    fade.sanitize();
    EXPECT_FLOAT_EQ(fade.graphics.lodFade, 1.0f);
    fade.graphics.lodFade = -1.0f;
    fade.sanitize();
    EXPECT_FLOAT_EQ(fade.graphics.lodFade, 0.0f);
}

// ENG-F61: the player can turn texture detail down, cap its memory, or stream nothing.
TEST(EngineSettings, TextureStreamingCanBeTurnedDownOrOff) {
    EngineSettings s;
    EXPECT_TRUE(s.graphics.textureStreaming);
    EXPECT_FLOAT_EQ(s.graphics.textureDetail, 1.0f);
    EXPECT_EQ(s.graphics.textureMemoryMb, 0);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"textureDetail": 0.01, "textureMemoryMb": -5}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.textureDetail, 0.25f);
    EXPECT_EQ(wild.graphics.textureMemoryMb, 0);
    wild.graphics.textureDetail = 7.0f;
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.textureDetail, 1.0f);
}

TEST(EngineSettings, MissingKeysKeepDefaults) {
    EngineSettings s = khy::settingsFromJson(R"({"graphics": {"fieldOfView": 75}})");
    EXPECT_FLOAT_EQ(s.graphics.fieldOfView, 75.0f);
    EXPECT_TRUE(s.graphics.vsync);
    EXPECT_EQ(s.audio.master, 80);
    EXPECT_EQ(s.controls.keyBindings.at("jump"), "Space");
}

TEST(EngineSettings, WrongTypesAreIgnoredNotFatal) {
    EngineSettings s = khy::settingsFromJson(R"({"graphics": {"vsync": "yes", "uiScale": [1]}, "audio": "loud"})");
    EXPECT_TRUE(s.graphics.vsync);
    EXPECT_FLOAT_EQ(s.graphics.uiScale, 1.0f);
    EXPECT_EQ(s.audio.master, 80);
}

TEST(EngineSettings, OutOfRangeValuesAreClamped) {
    EngineSettings s = khy::settingsFromJson(R"({
        "graphics": {"fieldOfView": 5, "uiScale": 50, "brightness": -1, "frameRateLimit": 3, "msaa": 6},
        "audio": {"master": 400, "music": -3},
        "controls": {"mouseSensitivity": 0},
        "gameplay": {"difficulty": "nightmare", "catchUpSteps": 99}
    })");
    EXPECT_FLOAT_EQ(s.graphics.fieldOfView, 30.0f);
    EXPECT_FLOAT_EQ(s.graphics.uiScale, 2.5f);
    EXPECT_FLOAT_EQ(s.graphics.brightness, 0.0f);
    EXPECT_FLOAT_EQ(s.graphics.frameRateLimit, 15.0f);
    EXPECT_EQ(s.graphics.msaa, 4); // rounded down to a supported count
    EXPECT_EQ(s.audio.master, 100);
    EXPECT_EQ(s.audio.music, 0);
    EXPECT_FLOAT_EQ(s.controls.mouseSensitivity, 0.1f);
    EXPECT_EQ(s.gameplay.difficulty, "normal");
    EXPECT_EQ(s.gameplay.maxPhysicsStepsPerFrame, 8);
}

TEST(EngineSettings, ShadowResolutionIsOneOfTheSupportedSizes) {
    EXPECT_EQ(EngineSettings{}.graphics.shadowResolution, 2048);
    auto read = [](int v) { return khy::settingsFromJson("{\"graphics\": {\"shadowResolution\": " + std::to_string(v) + "}}").graphics.shadowResolution; };
    EXPECT_EQ(read(1024), 1024);
    EXPECT_EQ(read(2048), 2048);
    EXPECT_EQ(read(100), 1024);   // too small: the smallest size
    EXPECT_EQ(read(1500), 1024);  // between: rounded down
    EXPECT_EQ(read(99999), 2048); // too big: the largest
}

TEST(EngineSettings, ZeroFrameRateLimitMeansUnlimited) {
    EngineSettings s = khy::settingsFromJson(R"({"graphics": {"frameRateLimit": 0}})");
    EXPECT_FLOAT_EQ(s.graphics.frameRateLimit, 0.0f);
}

TEST(EngineSettings, KeyBindingsMergeWithDefaults) {
    EngineSettings s = khy::settingsFromJson(R"({"controls": {"keyBindings": {"jump": "J", "sprint": "Left Shift"}}})");
    EXPECT_EQ(s.controls.keyBindings.at("jump"), "J");
    EXPECT_EQ(s.controls.keyBindings.at("sprint"), "Left Shift");
    EXPECT_EQ(s.controls.keyBindings.at("move_forward"), "W"); // default kept
}

TEST(EngineSettings, InvalidJsonThrows) {
    EXPECT_THROW(khy::settingsFromJson("{not json"), std::runtime_error);
    EXPECT_THROW(khy::settingsFromJson("[1, 2, 3]"), std::runtime_error);
}

TEST(EngineSettings, InequalityOperator) {
    EngineSettings a, b;
    EXPECT_FALSE(a != b);
    b.audio.music = 1;
    EXPECT_TRUE(a != b);
}

TEST(EngineSettings, FileRoundTripAndMissingFile) {
    auto path = (khy_test::tempRoot() / "khy_settings_test.json").string();
    EngineSettings s;
    s.graphics.fieldOfView = 100.0f;
    ASSERT_TRUE(khy::saveSettingsFile(s, path));
    std::string error;
    EXPECT_EQ(khy::loadSettingsFile(path, &error), s);
    EXPECT_TRUE(error.empty());
    std::remove(path.c_str());

    EngineSettings missing = khy::loadSettingsFile(path, &error);
    EXPECT_EQ(missing, EngineSettings{});
    EXPECT_FALSE(error.empty());
}

TEST(EngineSettings, CorruptFileFallsBackToDefaults) {
    auto path = (khy_test::tempRoot() / "khy_settings_corrupt.json").string();
    { std::ofstream(path) << "{{{"; }
    std::string error;
    EXPECT_EQ(khy::loadSettingsFile(path, &error), EngineSettings{});
    EXPECT_NE(error.find("invalid JSON"), std::string::npos);
    std::remove(path.c_str());
}

TEST(EngineSettings, SaveToUnwritablePathFails) {
    EXPECT_FALSE(khy::saveSettingsFile(EngineSettings{}, "/nonexistent-dir/definitely/settings.json"));
}

TEST(EngineSettings, LanguageAndAccessibilityRoundTrip) {
    EngineSettings s;
    EXPECT_EQ(s.text.language, "auto");
    EXPECT_TRUE(s.text.subtitles);
    EXPECT_EQ(s.accessibility.colorBlind, "off");
    s.text.language = "pt-BR";
    s.text.subtitles = false;
    s.text.subtitleSize = 1.5f;
    s.text.subtitleBackground = 0.25f;
    s.accessibility.colorBlind = "deuteranopia";
    s.accessibility.colorBlindStrength = 0.5f;
    s.accessibility.highContrast = true;
    s.accessibility.reduceMotion = true;
    s.accessibility.screenReader = true;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_EQ(back.text.language, "pt-BR");
    EXPECT_EQ(back.accessibility.colorBlind, "deuteranopia");
    EXPECT_TRUE(back.accessibility.screenReader);
    EngineSettings other = s;
    other.accessibility.reduceMotion = false;
    EXPECT_NE(other, s); // each one counts in the comparison
    other = s;
    other.text.language = "nl";
    EXPECT_NE(other, s);
}

TEST(EngineSettings, LanguageAndAccessibilityAreSanitised) {
    const EngineSettings s = khy::settingsFromJson(R"({"text": {"language": "", "subtitleSize": 9, "subtitleBackground": -1},
        "accessibility": {"colorBlind": "rainbow", "colorBlindStrength": 7}})");
    EXPECT_EQ(s.text.language, "auto");
    EXPECT_FLOAT_EQ(s.text.subtitleSize, 2.5f);
    EXPECT_FLOAT_EQ(s.text.subtitleBackground, 0.0f);
    EXPECT_EQ(s.accessibility.colorBlind, "off");
    EXPECT_FLOAT_EQ(s.accessibility.colorBlindStrength, 1.0f);
    // An old file without them keeps the defaults.
    const EngineSettings old = khy::settingsFromJson(R"({"graphics": {"vsync": false}})");
    EXPECT_EQ(old.text.language, "auto");
    EXPECT_TRUE(old.text.subtitles);
}

TEST(EngineSettings, CrashReportsAreNeverSentUnlessThePlayerSaysSo) {
    EngineSettings s;
    EXPECT_FALSE(s.privacy.sendCrashReports); // off by default
    EXPECT_FALSE(khy::settingsFromJson(R"({"graphics": {"vsync": false}})").privacy.sendCrashReports); // and an old file keeps it off
    s.privacy.sendCrashReports = true;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_TRUE(back.privacy.sendCrashReports);
    EXPECT_EQ(back, s);
    EngineSettings other = s;
    other.privacy.sendCrashReports = false;
    EXPECT_NE(other, s);
}

// ENG-F81: the player's weather settings, each 0 (off) .. 1, kept and clamped.
TEST(EngineSettings, WeatherCanBeTurnedDownOrOff) {
    EngineSettings s;
    EXPECT_FLOAT_EQ(s.graphics.weatherParticles, 1.0f);
    EXPECT_FLOAT_EQ(s.graphics.weatherSurfaces, 1.0f);
    EXPECT_FLOAT_EQ(s.graphics.weatherClouds, 1.0f);
    s.graphics.weatherParticles = 0.25f;
    s.graphics.weatherSurfaces = 0.0f;
    s.graphics.weatherClouds = 0.5f;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_FLOAT_EQ(back.graphics.weatherSurfaces, 0.0f);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"weatherParticles": 7, "weatherSurfaces": -1}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.weatherParticles, 1.0f);
    EXPECT_FLOAT_EQ(wild.graphics.weatherSurfaces, 0.0f);
}

TEST(EngineSettings, TheSkyCanBeCalmedOrTurnedOff) {
    khy::EngineSettings s;
    EXPECT_FLOAT_EQ(s.graphics.skyTwinkle, 1.0f);
    EXPECT_FLOAT_EQ(s.graphics.cloudDetail, 1.0f);
    EXPECT_FLOAT_EQ(s.graphics.cloudShadows, 1.0f);
    s.graphics.skyTwinkle = 0.0f; // bothered by flicker
    s.graphics.cloudDetail = 0.5f;
    s.graphics.cloudShadows = 7.0f;
    s.sanitize();
    EXPECT_FLOAT_EQ(s.graphics.cloudShadows, 1.0f) << "0..1";
    const khy::EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_FLOAT_EQ(back.graphics.skyTwinkle, 0.0f);
    EXPECT_FLOAT_EQ(back.graphics.cloudDetail, 0.5f);
    EXPECT_TRUE(back == s);
    s.graphics.cloudVolume = 0.0f; // flat clouds, even where a game uses 3D ones
    const khy::EngineSettings flat = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_FLOAT_EQ(flat.graphics.cloudVolume, 0.0f);
    EXPECT_FALSE(flat == back);
    EXPECT_FLOAT_EQ(s.graphics.cloudGlow, 1.0f) << "the sunset glow is on by default";
    s.graphics.cloudGlow = 0.0f;
    const khy::EngineSettings noGlow = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_FLOAT_EQ(noGlow.graphics.cloudGlow, 0.0f);
    EXPECT_FALSE(noGlow == flat);
}

TEST(EngineSettings, VirtualTexturesCanBeTurnedOffOrGivenLessMemory) {
    EngineSettings s;
    EXPECT_TRUE(s.graphics.virtualTexturing);
    EXPECT_EQ(s.graphics.virtualTextureMb, 64);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"virtualTexturing": false, "virtualTextureMb": 3}})");
    wild.sanitize();
    EXPECT_FALSE(wild.graphics.virtualTexturing);
    EXPECT_EQ(wild.graphics.virtualTextureMb, 16);
    wild.graphics.virtualTextureMb = 100000;
    wild.sanitize();
    EXPECT_EQ(wild.graphics.virtualTextureMb, 512);
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(wild));
    EXPECT_FALSE(back.graphics.virtualTexturing);
    EXPECT_EQ(back.graphics.virtualTextureMb, 512);
}

TEST(EngineSettings, RendererChoiceIsKeptAndUnknownNamesAreAutomatic) {
    EngineSettings s;
    EXPECT_EQ(s.graphics.renderer, "auto");
    s.graphics.renderer = "gl";
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)).graphics.renderer, "gl");
    s.graphics.renderer = "directx";
    s.sanitize();
    EXPECT_EQ(s.graphics.renderer, "auto");
}

// ENG-F87: the water's edge (shore foam; wet banks and shallows), each 0 (off) .. 1, kept and clamped.
TEST(EngineSettings, TheWatersEdgeCanBeTurnedDownOrOff) {
    EngineSettings s;
    EXPECT_FLOAT_EQ(s.graphics.waterFoam, 1.0f);
    EXPECT_FLOAT_EQ(s.graphics.waterShore, 1.0f);
    s.graphics.waterFoam = 0.0f;
    s.graphics.waterShore = 0.5f;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_FLOAT_EQ(back.graphics.waterShore, 0.5f);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"waterFoam": 3, "waterShore": -2}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.waterFoam, 1.0f);
    EXPECT_FLOAT_EQ(wild.graphics.waterShore, 0.0f);
}

// River flow speed (Kees, 2026-11-07): 0 (still) .. 2 (twice the game's), 1 by default, kept and clamped.
TEST(EngineSettings, RiverFlowSpeedIsKeptAndClamped) {
    EngineSettings s;
    EXPECT_FLOAT_EQ(s.graphics.waterFlow, 1.0f);
    s.graphics.waterFlow = 0.5f;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_FLOAT_EQ(back.graphics.waterFlow, 0.5f);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"waterFlow": 7}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.waterFlow, 2.0f);
    wild = khy::settingsFromJson(R"({"graphics": {"waterFlow": -1}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.waterFlow, 0.0f);
    s.graphics.waterFlow = 1.5f;
    EXPECT_NE(back, s);
}

// Task 140: the splash spray (khy::FluidSprayRenderer) is a player setting, 0 (none) .. 1, kept and clamped.
TEST(EngineSettings, SplashSprayCanBeTurnedDownOrOff) {
    EngineSettings s;
    EXPECT_FLOAT_EQ(s.graphics.waterSpray, 1.0f);
    s.graphics.waterSpray = 0.25f;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_FLOAT_EQ(back.graphics.waterSpray, 0.25f);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"waterSpray": 4}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.waterSpray, 1.0f);
    wild = khy::settingsFromJson(R"({"graphics": {"waterSpray": -1}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.waterSpray, 0.0f);
    s.graphics.waterSpray = 0.0f;
    EXPECT_NE(back, s);
}

// The sliders reach the shaders: the lighting block's cloudGlow (the vec4 before the ground
// mist's four and the toon light's at its end) carries foam in y and the wet banks and shallows in z (ocean.frag, terrain.frag).
TEST(EngineSettings, TheWatersEdgeSlidersReachTheLightingBlock) {
    EngineSettings s = khy::settingsFromJson(R"({"graphics": {"waterFoam": 0, "waterShore": 0.25}})");
    s.sanitize();
    khy::Lighting lighting;
    lighting.water = { s.graphics.waterFoam, s.graphics.waterShore }; // as SettingsModule::apply does
    const std::vector<uint8_t> block = khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f));
    // cloudGlow, then mistGrid, mistShape, cutout, mistSlab, cutoutView, toon, then (G837) the 16 spot cones
    constexpr size_t kGlowFromEnd = size_t(7 + khy::Lighting::kMaxLights) * sizeof(glm::vec4);
    ASSERT_GE(block.size(), kGlowFromEnd);
    glm::vec4 glow;
    std::memcpy(&glow, block.data() + block.size() - kGlowFromEnd, sizeof(glow));
    EXPECT_FLOAT_EQ(glow.y, 0.0f);
    EXPECT_FLOAT_EQ(glow.z, 0.25f);
    lighting.water = {};
    std::memcpy(&glow, khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f)).data() + block.size() - kGlowFromEnd, sizeof(glow));
    EXPECT_FLOAT_EQ(glow.y, 1.0f);
    EXPECT_FLOAT_EQ(glow.z, 1.0f);
}

// ENG-F01: keeping probe light out of walls, and the glow that lights the probes, can be turned off.
TEST(EngineSettings, ProbeVisibilityAndGlowLightCanBeTurnedOff) {
    EngineSettings s;
    EXPECT_TRUE(s.graphics.probeVisibility);
    EXPECT_FLOAT_EQ(s.graphics.glowLight, 1.0f);
    s.graphics.probeVisibility = false;
    s.graphics.glowLight = 0.25f;
    const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
    EXPECT_EQ(back, s);
    EXPECT_FALSE(back.graphics.probeVisibility);
    EXPECT_FLOAT_EQ(back.graphics.glowLight, 0.25f);
    EngineSettings wild = khy::settingsFromJson(R"({"graphics": {"glowLight": 7}})");
    wild.sanitize();
    EXPECT_FLOAT_EQ(wild.graphics.glowLight, 1.0f);
}

// G455: the phone's recommended defaults changed (720p cap, bilinear). A settings file saved before keeps the old recommendation written
// down for every key, so the values that still equal it move to the new one; what the player chose by hand stays.
TEST(EngineSettings, ASavedOldPhoneDefaultMovesToTheNewOneButAChoiceStays) {
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_EQ(phone.profile, "android");
    ASSERT_GE(phone.profileRevision, 2);
    // A file from revision 1 (no profileRevision): the old recommendation 0.7 + auto.
    const khy::EngineSettings moved = khy::settingsFromJson(R"({"performance": {"renderScale": 0.7}, "graphics": {"upscaler": "auto", "msaa": 2}})", phone);
    EXPECT_FLOAT_EQ(moved.performance.renderScale, phone.performance.renderScale);
    EXPECT_EQ(moved.graphics.upscaler, "bilinear");
    EXPECT_FLOAT_EQ(moved.performance.pixelBudgetMpx, phone.performance.pixelBudgetMpx);
    // Chosen by hand: any other value is kept.
    const khy::EngineSettings kept = khy::settingsFromJson(R"({"performance": {"renderScale": 0.55}, "graphics": {"upscaler": "fsr1"}})", phone);
    EXPECT_FLOAT_EQ(kept.performance.renderScale, 0.55f);
    EXPECT_EQ(kept.graphics.upscaler, "fsr1");
    // A file saved on the current revision is not touched, even when it says 0.7 / auto.
    const khy::EngineSettings current =
        khy::settingsFromJson(R"({"profileRevision": 2, "performance": {"renderScale": 0.7}, "graphics": {"upscaler": "auto"}})", phone);
    EXPECT_FLOAT_EQ(current.performance.renderScale, 0.7f);
    EXPECT_EQ(current.graphics.upscaler, "auto");
    // Saving writes the revision down, so the next start does not move anything again.
    const khy::EngineSettings again = khy::settingsFromJson(khy::settingsToJson(moved), phone);
    EXPECT_EQ(again, moved);
    // Another device's profile is not moved by the phone's rules.
    const khy::EngineSettings pc = khy::settingsFromJson(R"({"performance": {"renderScale": 0.7}})", khy::settingsForTarget(*khy::findHardwareTarget("desktop")));
    EXPECT_FLOAT_EQ(pc.performance.renderScale, 0.7f);
}

// Revision 3: the phone's frame cap starts at 60 (Kees 8 Dec 18:27). A file saved on revision 2 with the old 30 moves; a cap chosen by hand stays.
TEST(EngineSettings, TheOldPhoneFrameCapOf30MovesTo60ButAChosenCapStays) {
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_FLOAT_EQ(phone.graphics.frameRateLimit, 60.0f);
    ASSERT_GE(phone.profileRevision, 3);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"profileRevision": 2, "graphics": {"frameRateLimit": 30}})", phone).graphics.frameRateLimit, 60.0f);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"graphics": {"frameRateLimit": 30}})", phone).graphics.frameRateLimit, 60.0f); // a revision 1 file too
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"profileRevision": 2, "graphics": {"frameRateLimit": 45}})", phone).graphics.frameRateLimit, 45.0f);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"profileRevision": 3, "graphics": {"frameRateLimit": 30}})", phone).graphics.frameRateLimit, 30.0f); // chosen on revision 3
}

// Revision 4 (G462): lean surfaces start on in the phone profiles and the integrated GPU one, off on the desktop; a file that says off explicitly on an
// older revision moves, a file saved on the new revision keeps the choice.
TEST(EngineSettings, LeanSurfacesStartOnForThePhoneAndTheIntegratedGpuNotTheDesktop) {
    for (const char* name : { "android", "ios", "integrated-gpu" }) {
        const khy::EngineSettings s = khy::settingsForTarget(*khy::findHardwareTarget(name));
        EXPECT_TRUE(s.graphics.leanShading) << name;
        EXPECT_NE(khy::liteShadingBits(s.graphics) & 2048u, 0u) << name;
    }
    EXPECT_FALSE(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).graphics.leanShading);
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GE(phone.profileRevision, 4);
    EXPECT_TRUE(khy::settingsFromJson(R"({"profileRevision": 3, "graphics": {"leanShading": false}})", phone).graphics.leanShading);
    EXPECT_FALSE(khy::settingsFromJson(R"({"profileRevision": 4, "graphics": {"leanShading": false}})", phone).graphics.leanShading);
    const khy::EngineSettings igpu = khy::settingsForTarget(*khy::findHardwareTarget("integrated-gpu"));
    EXPECT_TRUE(khy::settingsFromJson(R"({"graphics": {"leanShading": false}})", igpu).graphics.leanShading); // revision 1 file
}

// Revision 5 (G450): a phone keeps at most 250 loose broken bits; the desktop and the integrated GPU keep the engine default (0).
TEST(EngineSettings, ThePhoneCapsLooseBrokenPiecesTheDesktopDoesNot) {
    for (const char* name : { "android", "ios" })
        EXPECT_FLOAT_EQ(khy::settingsForTarget(*khy::findHardwareTarget(name)).performance.maxLivePieces, 250.0f) << name;
    EXPECT_FLOAT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).performance.maxLivePieces, 0.0f);
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GE(phone.profileRevision, 5);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"profileRevision": 4, "performance": {"maxLivePieces": 0}})", phone).performance.maxLivePieces, 250.0f);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"profileRevision": 5, "performance": {"maxLivePieces": 0}})", phone).performance.maxLivePieces, 0.0f);
    khy::EngineSettings s;
    s.performance.maxLivePieces = 320.0f;
    EXPECT_FLOAT_EQ(khy::settingsFromJson(khy::settingsToJson(s)).performance.maxLivePieces, 320.0f);
    s.performance.maxLivePieces = 10.0f; // below 50 is clamped up (0 stays 0)
    s.sanitize();
    EXPECT_FLOAT_EQ(s.performance.maxLivePieces, 50.0f);
}

// Revision 6 (G461): the phone filters textures at 2x, the desktop at 8x; a saved choice on the new revision stays; sanitize snaps to 1, 2, 4, 8, 16.
TEST(EngineSettings, ThePhoneStartsTextureFilteringAtTwoTheDesktopAtEight) {
    for (const char* name : { "android", "ios" })
        EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget(name)).graphics.anisotropy, 2) << name;
    EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).graphics.anisotropy, 8);
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GE(phone.profileRevision, 6);
    EXPECT_EQ(khy::settingsFromJson(R"({"profileRevision": 5, "graphics": {"anisotropy": 8}})", phone).graphics.anisotropy, 2);
    EXPECT_EQ(khy::settingsFromJson(R"({"profileRevision": 6, "graphics": {"anisotropy": 8}})", phone).graphics.anisotropy, 8);
    khy::EngineSettings s;
    s.graphics.anisotropy = 5;
    s.sanitize();
    EXPECT_EQ(s.graphics.anisotropy, 4);
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)).graphics.anisotropy, 4);
}

// G694: the catch-up cap is the game's own unless the player chose one. The old key was always saved as 2 (the old
// default), so a 2 there is "not chosen"; another number there, or the new key, is the player's.
TEST(EngineSettings, CatchUpStepsAreTheGamesUnlessChosen) {
    EXPECT_EQ(EngineSettings{}.gameplay.maxPhysicsStepsPerFrame, 0);
    EXPECT_EQ(khy::settingsFromJson(R"({"gameplay": {"maxPhysicsStepsPerFrame": 2}})").gameplay.maxPhysicsStepsPerFrame, 0);
    EXPECT_EQ(khy::settingsFromJson(R"({"gameplay": {"maxPhysicsStepsPerFrame": 3}})").gameplay.maxPhysicsStepsPerFrame, 3);
    EXPECT_EQ(khy::settingsFromJson(R"({"gameplay": {"catchUpSteps": 2}})").gameplay.maxPhysicsStepsPerFrame, 2);
    EXPECT_NE(khy::settingsToJson(EngineSettings{}).find("\"catchUpSteps\""), std::string::npos);
}

// G640: "Local players" is split screen or separate windows, saved with the rest; anything else is split screen.
TEST(EngineSettings, LocalPlayersAreSplitOrWindows) {
    EXPECT_EQ(EngineSettings{}.gameplay.localPlayers, "split");
    EngineSettings s;
    s.gameplay.localPlayers = "windows";
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)).gameplay.localPlayers, "windows");
    EngineSettings odd = khy::settingsFromJson(R"({"gameplay": {"localPlayers": "tabs"}})");
    odd.sanitize();
    EXPECT_EQ(odd.gameplay.localPlayers, "split");
    EXPECT_TRUE(khy::desktopOnlySetting("gameplay.localPlayers")); // a phone has one screen
}

// Revision 7: a phone test build (developer tools in) starts with the frame-rate readout on; a release build (KHY_SHIPPING)
// starts it off. A file still off as written moves to the build's default; one turned off on revision 7 stays off.
TEST(EngineSettings, PhoneTestBuildsShowTheFrameRate) {
    const bool test = khy::dev::kEnabled;
    for (const char* name : { "android", "ios" }) {
        EXPECT_EQ(khy::phoneTestBuildShowsFps(*khy::findHardwareTarget(name)), test) << name;
        EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget(name)).graphics.fpsCounter, test ? 1 : 0) << name;
    }
    EXPECT_FALSE(khy::phoneTestBuildShowsFps(*khy::findHardwareTarget("desktop")));
    EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).graphics.fpsCounter, 0);
    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GE(phone.profileRevision, 7);
    EXPECT_EQ(khy::settingsFromJson(R"({"profileRevision": 6, "graphics": {"fpsCounter": 0}})", phone).graphics.fpsCounter, test ? 1 : 0);
    EXPECT_EQ(khy::settingsFromJson(R"({"profileRevision": 7, "graphics": {"fpsCounter": 0}})", phone).graphics.fpsCounter, 0); // chosen
    EXPECT_EQ(khy::settingsFromJson(R"({"profileRevision": 6, "graphics": {"fpsCounter": 2}})", phone).graphics.fpsCounter, 2);
    // A game's own phone tier that names fpsCounter keeps its value.
    khy::HardwareTarget own = *khy::findHardwareTarget("android");
    own.settings = R"({ "graphics": { "fpsCounter": 0 } })";
    EXPECT_FALSE(khy::phoneTestBuildShowsFps(own));
    EXPECT_EQ(khy::settingsForTarget(own).graphics.fpsCounter, 0);
}

// G420 (Kees 20 Dec: any gain counts when the picture holds): clustered lamps start on in every profile. A file saved before the
// bump with them off as written moves on; one turned off after the bump stays off.
TEST(EngineSettings, ClusteredLampsStartOnInEveryProfile) {
    for (const char* name : { "desktop", "desktop-low", "software-gpu", "integrated-gpu", "steam-deck", "handheld-pc", "android", "ios", "web" }) {
        const khy::HardwareTarget* target = khy::findHardwareTarget(name);
        ASSERT_NE(target, nullptr) << name;
        const khy::EngineSettings p = khy::settingsForTarget(*target);
        EXPECT_TRUE(p.graphics.clusteredLamps) << name;
        const std::string old = "{\"profileRevision\": " + std::to_string(p.profileRevision - 1) + ", \"graphics\": {\"clusteredLamps\": false}}";
        const std::string now = "{\"profileRevision\": " + std::to_string(p.profileRevision) + ", \"graphics\": {\"clusteredLamps\": false}}";
        EXPECT_TRUE(khy::settingsFromJson(old, p).graphics.clusteredLamps) << name << ": an old file moves on";
        EXPECT_FALSE(khy::settingsFromJson(now, p).graphics.clusteredLamps) << name << ": turned off by hand stays off";
    }
    EXPECT_TRUE(khy::settingsFromJson(R"({"graphics": {"clusteredLamps": false}})",
                                      khy::settingsForTarget(*khy::findHardwareTarget("desktop"))).graphics.clusteredLamps)
        << "a revision 1 desktop file (no profileRevision) moves on";
}

// G858: an automated run (a proof's KHY_QUIT_AT_FRAME or KHY_SHOTS) never writes the player's settings file, so settings a
// software GPU lowered for one run don't stay behind for the next; KHY_SETTINGS_SAVE=1 lets it.
TEST(EngineSettings, AutomatedRunsNeverWriteTheSettingsFile) {
    khy_test::ScopedEnv quit("KHY_QUIT_AT_FRAME", "");
    khy_test::ScopedEnv shots("KHY_SHOTS", "");
    khy_test::ScopedEnv readOnly("KHY_SETTINGS_READONLY", "");
    khy_test::ScopedEnv save("KHY_SETTINGS_SAVE", "");
    EXPECT_FALSE(khy::settingsSaveBlocked()) << "a player's run saves";
    {
        khy_test::ScopedEnv q("KHY_QUIT_AT_FRAME", "650");
        std::string why;
        EXPECT_TRUE(khy::settingsSaveBlocked(&why));
        EXPECT_NE(why.find("KHY_QUIT_AT_FRAME"), std::string::npos);
        khy_test::ScopedEnv s("KHY_SETTINGS_SAVE", "1");
        EXPECT_FALSE(khy::settingsSaveBlocked()) << "unless asked to";
    }
    {
        khy_test::ScopedEnv s("KHY_SHOTS", "@shots.txt");
        EXPECT_TRUE(khy::settingsSaveBlocked());
    }
    {
        khy_test::ScopedEnv r("KHY_SETTINGS_READONLY", "1");
        EXPECT_TRUE(khy::settingsSaveBlocked());
    }
}
