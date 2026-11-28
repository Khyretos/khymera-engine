// The settings catalog (kke/SettingsCatalog.h): every saved player setting is in it, each one reads
// and writes back by key, the presets are what they say, every word has its Dutch and Spanish, and the
// player's feel reaches the input maps. Plus the game's own settings through the shared menu.
#include "kke/EngineSettings.h"
#include "kke/InputMap.h"
#include "kke/SettingsCatalog.h"
#include "kke/modules/AudioModule.h"
#include "kke/modules/GameShellModule.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

using kke::EngineSettings;
using kke::SettingInfo;

// Saved settings that are deliberately not a row of their own, and why.
const std::set<std::string> kNotARow = {
    "graphics.fullscreen",          // graphics.windowMode
    "graphics.exclusiveFullscreen", // graphics.windowMode
    "graphics.windowWidth",         // graphics.resolution
    "graphics.windowHeight",        // graphics.resolution
    "graphics.showDebugOverlay",    // the developer's F1 panels, not a player's setting
    "controls.keyBindings",         // the Controls page (Change buttons)
    "gameplay.difficulty",          // each game's own (GameShellModule::settings / settings.add)
    "gameplay.maxPhysicsStepsPerFrame",
    "gameplay.showDamageNumbers",
};

std::vector<std::string> savedKeys() {
    const nlohmann::json j = nlohmann::json::parse(kke::settingsToJson(EngineSettings{}));
    std::vector<std::string> keys;
    for (const auto& [section, fields] : j.items()) {
        if (!fields.is_object() || section == "custom") continue;
        for (const auto& [field, value] : fields.items()) keys.push_back(section + "." + field);
    }
    return keys;
}

nlohmann::json localeStrings(const char* code) {
    std::ifstream in(std::string(KKE_SOURCE_DIR) + "/assets/locales/" + code + ".json");
    EXPECT_TRUE(in.good()) << code;
    std::stringstream ss;
    ss << in.rdbuf();
    return nlohmann::json::parse(ss.str()).at("strings");
}

TEST(SettingsCatalog, EverySavedSettingHasARow) {
    for (const std::string& key : savedKeys()) {
        if (kNotARow.count(key)) continue;
        EXPECT_NE(kke::findSetting(key), nullptr) << key << " is saved but has no row: add it to SettingsCatalog.cpp (or to kNotARow, with why)";
    }
}

TEST(SettingsCatalog, EveryRowIsWhole) {
    std::set<std::string> keys;
    for (const SettingInfo& i : kke::settingsCatalog()) {
        EXPECT_TRUE(keys.insert(i.key).second) << i.key << " twice";
        EXPECT_FALSE(i.label.empty()) << i.key;
        EXPECT_FALSE(i.group.empty()) << i.key;
        ASSERT_FALSE(i.hint.empty()) << i.key << " needs a hint";
        EXPECT_EQ(i.hint.back(), '.') << i.key << ": a hint is a sentence";
        EXPECT_LE(i.hint.size(), 140u) << i.key << ": a hint fits on one or two lines";
        switch (i.kind) {
        case SettingInfo::Kind::Toggle: EXPECT_TRUE(i.toggle) << i.key; break;
        case SettingInfo::Kind::Slider:
            EXPECT_TRUE(i.number || i.whole) << i.key;
            EXPECT_LT(i.min, i.max) << i.key;
            EXPECT_GT(i.step, 0.0f) << i.key;
            EXPECT_FALSE(i.format.empty()) << i.key;
            break;
        case SettingInfo::Kind::Choice:
            if (i.dynamic) {
                EXPECT_TRUE(i.getText && i.setText) << i.key;
            } else {
                EXPECT_TRUE(i.getIndex && i.setIndex) << i.key;
                EXPECT_FALSE(i.options.empty()) << i.key;
                EXPECT_EQ(i.options.size(), i.values.size()) << i.key;
            }
            break;
        }
    }
    // Every tab but the game's has rows of the engine.
    for (int k = 0; k < kke::kSettingsTabCount; ++k) {
        const auto tab = static_cast<kke::SettingsTab>(k);
        const bool any = std::any_of(kke::settingsCatalog().begin(), kke::settingsCatalog().end(), [&](const SettingInfo& i) { return i.tab == tab; });
        EXPECT_EQ(any, tab != kke::SettingsTab::Game) << kke::settingsTabName(tab);
    }
}

// Every value a row offers reads back the same, survives settings.json, and sanitize() leaves it alone
// (a menu range wider than sanitize's would jump back after a restart).
TEST(SettingsCatalog, EveryValueRoundTrips) {
    for (const SettingInfo& i : kke::settingsCatalog()) {
        if (i.dynamic || i.key == "graphics.quality") continue; // machine lists; the preset has its own test
        std::vector<std::string> values;
        if (i.kind == SettingInfo::Kind::Toggle) values = { "true", "false" };
        else if (i.kind == SettingInfo::Kind::Choice) values = i.values;
        else {
            char buf[32];
            for (float v : { i.min, i.max, i.min + i.step }) {
                std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
                values.push_back(buf);
            }
        }
        for (const std::string& v : values) {
            EngineSettings s;
            std::string why;
            ASSERT_TRUE(kke::setSettingValue(i, s, v, &why)) << i.key << " = " << v << ": " << why;
            EngineSettings sane = s;
            sane.sanitize();
            const EngineSettings back = kke::settingsFromJson(kke::settingsToJson(s));
            if (i.kind == SettingInfo::Kind::Slider) {
                const float want = std::stof(v);
                EXPECT_NEAR(std::stof(kke::settingValue(i, s)), want, 1e-4f) << i.key;
                EXPECT_NEAR(std::stof(kke::settingValue(i, sane)), want, 1e-4f) << i.key << ": sanitize() moves " << v;
                EXPECT_NEAR(std::stof(kke::settingValue(i, back)), want, 1e-4f) << i.key << ": lost in settings.json";
            } else {
                EXPECT_EQ(kke::settingValue(i, s), v) << i.key;
                EXPECT_EQ(kke::settingValue(i, sane), v) << i.key << ": sanitize() moves " << v;
                EXPECT_EQ(kke::settingValue(i, back), v) << i.key << ": lost in settings.json";
            }
        }
    }
}

TEST(SettingsCatalog, BadValuesAreRefusedAndNumbersClamped) {
    EngineSettings s;
    std::string why;
    EXPECT_FALSE(kke::setSettingValue(*kke::findSetting("graphics.bloom"), s, "maybe", &why));
    EXPECT_NE(why.find("graphics.bloom"), std::string::npos);
    EXPECT_FALSE(kke::setSettingValue(*kke::findSetting("graphics.upscaler"), s, "dlss", &why));
    EXPECT_NE(why.find("fsr2"), std::string::npos) << "the error lists what it can be";
    EXPECT_FALSE(kke::setSettingValue(*kke::findSetting("audio.music"), s, "loud", &why));
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("audio.music"), s, "250"));
    EXPECT_EQ(s.audio.music, 100);
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("graphics.upscaler"), s, "FSR2"));
    EXPECT_EQ(s.graphics.upscaler, "fsr2");
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("graphics.windowMode"), s, "exclusive"));
    EXPECT_TRUE(s.graphics.fullscreen);
    EXPECT_TRUE(s.graphics.exclusiveFullscreen);
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("graphics.windowMode"), s, "windowed"));
    EXPECT_FALSE(s.graphics.fullscreen);
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("graphics.resolution"), s, "1600x900"));
    EXPECT_EQ(s.graphics.windowWidth, 1600);
    EXPECT_EQ(s.graphics.windowHeight, 900);
    EXPECT_FALSE(kke::setSettingValue(*kke::findSetting("graphics.resolution"), s, "huge"));
    ASSERT_TRUE(kke::setSettingValue(*kke::findSetting("graphics.frameRateLimit"), s, "144"));
    EXPECT_EQ(s.graphics.frameRateLimit, 144.0f);
}

TEST(SettingsCatalog, PresetsMatchThemselvesAndHighIsTheDefault) {
    EXPECT_EQ(kke::matchingQualityPreset(EngineSettings{}), static_cast<int>(kke::QualityPreset::High));
    for (int k = 0; k < kke::kQualityPresetCount; ++k) {
        EngineSettings s;
        s.graphics.motionBlur = true; // taste settings don't make it Custom
        s.graphics.weatherParticles = 0.25f;
        kke::applyQualityPreset(s, static_cast<kke::QualityPreset>(k));
        EXPECT_EQ(kke::matchingQualityPreset(s), k);
        EXPECT_TRUE(s.graphics.motionBlur) << "a preset leaves taste settings alone";
        EXPECT_EQ(s.graphics.weatherParticles, 0.25f);
        EngineSettings sane = s;
        sane.sanitize();
        EXPECT_TRUE(sane == s) << "preset " << k << " is inside sanitize's ranges";
    }
    EngineSettings s;
    kke::applyQualityPreset(s, kke::QualityPreset::Low);
    s.graphics.bloom = true; // changed by hand
    EXPECT_EQ(kke::matchingQualityPreset(s), -1);
    const SettingInfo& quality = *kke::findSetting("graphics.quality");
    EXPECT_EQ(kke::settingValue(quality, s), "custom");
    ASSERT_TRUE(kke::setSettingValue(quality, s, "ultra"));
    EXPECT_TRUE(s.graphics.globalIllumination);
    EXPECT_EQ(s.graphics.reflections, "kke");
    EXPECT_EQ(kke::settingValue(quality, s), "ultra");
    // Low is cheaper than Medium, Medium than High, in what costs the most.
    EngineSettings low, medium, high;
    kke::applyQualityPreset(low, kke::QualityPreset::Low);
    kke::applyQualityPreset(medium, kke::QualityPreset::Medium);
    kke::applyQualityPreset(high, kke::QualityPreset::High);
    EXPECT_LT(low.performance.renderScale, medium.performance.renderScale);
    EXPECT_LE(medium.graphics.shadowResolution, high.graphics.shadowResolution);
    EXPECT_LT(low.graphics.msaa, medium.graphics.msaa);
    EXPECT_LT(medium.graphics.msaa, high.graphics.msaa);
    EXPECT_LT(low.graphics.cloudVolume, medium.graphics.cloudVolume);
}

// Kees: EN, ES and NL. The English words are the keys (the menu translates what it shows).
TEST(SettingsCatalog, EveryWordIsInDutchAndSpanish) {
    std::set<std::string> words = { "Changes after a restart.", "Keep these display settings?", "Going back in", "Keep", "Go back", "tab",
                                    "Not on this renderer.", "Change buttons", "Which key or button does what, for the keyboard and mouse or a controller.",
                                    "Every setting back to how this device starts.", "Desktop", "As the game opened", "Automatic" };
    for (int k = 0; k < kke::kSettingsTabCount; ++k) words.insert(kke::settingsTabName(static_cast<kke::SettingsTab>(k)));
    for (const SettingInfo& i : kke::settingsCatalog()) {
        words.insert(i.label);
        words.insert(i.hint);
        words.insert(i.group);
        for (const std::string& o : i.options) words.insert(o);
    }
    for (const char* code : { "nl", "es" }) {
        const nlohmann::json strings = localeStrings(code);
        for (const std::string& w : words) {
            // Plain numbers and sizes ("2x", "512 MB", "60 fps") read the same everywhere.
            if (w.find_first_not_of("0123456789x MBfps.") == std::string::npos) continue;
            EXPECT_TRUE(strings.contains(w)) << code << ".json has no \"" << w << "\"";
        }
    }
}

// Task 15e: nl.json had "Graphics": "Graphics", so the Dutch menu showed an English tab.
// A tab name is a word every language has its own word for: never the English one.
TEST(SettingsCatalog, EveryTabNameIsTranslated) {
    for (const char* code : { "nl", "es" }) {
        const nlohmann::json strings = localeStrings(code);
        for (int k = 0; k < kke::kSettingsTabCount; ++k) {
            const std::string tab = kke::settingsTabName(static_cast<kke::SettingsTab>(k));
            ASSERT_TRUE(strings.contains(tab)) << code << ".json has no \"" << tab << "\"";
            EXPECT_NE(strings.at(tab).get<std::string>(), tab) << code << ".json leaves the \"" << tab << "\" tab in English";
        }
    }
}

TEST(SettingsCatalog, ResolutionsParse) {
    int w = 0, h = 0;
    EXPECT_TRUE(kke::parseResolution("1920x1080", w, h));
    EXPECT_EQ(w, 1920);
    EXPECT_EQ(h, 1080);
    EXPECT_TRUE(kke::parseResolution("auto", w, h));
    EXPECT_EQ(w, 0);
    EXPECT_FALSE(kke::parseResolution("1920 x 1080", w, h));
    EXPECT_FALSE(kke::parseResolution("10x10", w, h));
    EXPECT_FALSE(kke::parseResolution("x1080", w, h));
    EXPECT_EQ(kke::resolutionText(2560, 1440), "2560x1440");
    EXPECT_EQ(kke::resolutionText(0, 0), "auto");
    EngineSettings s;
    s.graphics.windowWidth = 1280; // half a size is no size
    s.sanitize();
    EXPECT_EQ(s.graphics.windowWidth, 0);
}

TEST(SettingsCatalog, NewSettingsRoundTripAndClamp) {
    EngineSettings s;
    s.graphics.exclusiveFullscreen = true;
    s.graphics.windowWidth = 1600;
    s.graphics.windowHeight = 900;
    s.audio.voice = 40;
    s.audio.ui = 30;
    s.controls.controllerLookSpeed = 2.0f;
    s.controls.invertX = true;
    s.controls.stickDeadzone = 0.2f;
    s.controls.triggerPoint = 0.3f;
    EXPECT_TRUE(kke::settingsFromJson(kke::settingsToJson(s)) == s);
    s.controls.stickDeadzone = 3.0f;
    s.controls.triggerPoint = -1.0f;
    s.audio.voice = 400;
    s.sanitize();
    EXPECT_EQ(s.controls.stickDeadzone, 0.5f);
    EXPECT_EQ(s.controls.triggerPoint, 0.0f);
    EXPECT_EQ(s.audio.voice, 100);
}

TEST(SettingsCatalog, VoiceAndMenuVolumesHaveTheirOwnSliders) {
    kke::AudioMixer m(48000, 8);
    EngineSettings::Audio v;
    v.effects = 70;
    v.voice = 50;
    v.ui = 20;
    kke::AudioModule::applyVolumes(m, v, true);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(kke::SoundCategory::Impact)], 0.7f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(kke::SoundCategory::Voice)], 0.5f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(kke::SoundCategory::Ui)], 0.2f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(kke::SoundCategory::Alert)], 0.2f);
}

// ---- the player's feel on the input maps

class FakeState : public kke::InputState {
public:
    std::map<std::tuple<int, int>, float> values;
    void set(kke::SourceKind k, int code, float v) { values[{ int(k), code }] = v; }
    float value(const kke::InputSource& s, const std::vector<uint32_t>*) const override {
        auto it = values.find({ int(s.kind), s.code });
        return it == values.end() ? 0.0f : it->second;
    }
};

kke::InputSource padAxis(int a) { return { kke::SourceKind::GamepadAxis, 0, a, 0 }; }

TEST(SettingsCatalog, PlayerFeelReachesEveryBinding) {
    kke::InputMap map;
    map.defineAction({ "look.rate", "Look", "Movement", "game", kke::ActionType::Axis2D, false });
    map.defineAction({ "look", "Look (mouse)", "Movement", "game", kke::ActionType::Axis2D, false });
    map.defineAction({ "fire", "Fire", "Combat" });
    map.defineAction({ "steer", "Steer", "Driving", "game", kke::ActionType::Axis1D });
    kke::Binding stick;
    stick.action = "look.rate";
    stick.source = padAxis(2); // right stick x
    stick.sourceY = padAxis(3);
    stick.trigger = kke::Trigger::Continuous;
    stick.deadzone = 0.1f;
    map.addBinding(stick);
    kke::Binding mouse;
    mouse.action = "look";
    mouse.source = { kke::SourceKind::MouseMotion, 0, 0, 0 };
    mouse.trigger = kke::Trigger::Continuous;
    map.addBinding(mouse);
    kke::Binding trigger;
    trigger.action = "fire";
    trigger.source = padAxis(5); // right trigger
    trigger.threshold = 0.5f;
    map.addBinding(trigger);
    kke::Binding steer;
    steer.action = "steer";
    steer.source = padAxis(0);
    steer.trigger = kke::Trigger::Continuous;
    map.addBinding(steer);

    FakeState state;
    double t = 0.0;
    auto step = [&] { map.update(state, t += 1.0 / 60.0); };

    // As the game made them.
    state.set(kke::SourceKind::GamepadAxis, 2, 0.25f);
    state.set(kke::SourceKind::GamepadAxis, 5, 0.3f);
    state.set(kke::SourceKind::GamepadAxis, 0, 0.25f);
    state.set(kke::SourceKind::MouseMotion, 0, 10.0f);
    step();
    EXPECT_GT(map.axis2("look.rate").x, 0.0f);
    EXPECT_FALSE(map.held("fire"));
    EXPECT_NEAR(map.axis2("look").x, 10.0f, 1e-4f);

    // The player's: a bigger dead zone swallows the drift, the trigger presses sooner, look is faster and turned around.
    EngineSettings s;
    s.controls.stickDeadzone = 0.3f;
    s.controls.triggerPoint = 0.2f;
    s.controls.mouseSensitivity = 2.0f;
    s.controls.controllerLookSpeed = 1.5f;
    s.controls.invertX = true;
    map.setPlayerFeel(kke::playerFeelFrom(s));
    step();
    EXPECT_EQ(map.axis2("look.rate").x, 0.0f) << "0.25 is inside a 0.3 dead zone";
    EXPECT_EQ(map.axis("steer"), 0.0f) << "every stick, not only look";
    EXPECT_TRUE(map.held("fire")) << "0.3 is past a 0.2 press point";
    EXPECT_NEAR(map.axis2("look").x, -20.0f, 1e-4f) << "mouse look x2, turned around";
    state.set(kke::SourceKind::GamepadAxis, 2, 1.0f);
    step();
    EXPECT_NEAR(map.axis2("look.rate").x, -1.5f, 1e-3f) << "stick look x1.5, turned around";
    // 0 keeps the game's own.
    map.setPlayerFeel(kke::playerFeelFrom(EngineSettings{}));
    state.set(kke::SourceKind::GamepadAxis, 2, 0.25f);
    step();
    EXPECT_GT(map.axis2("look.rate").x, 0.0f);
    EXPECT_FALSE(map.held("fire"));
}

// ---- the game's own settings, through the shared menu (no window needed)

TEST(SettingsCatalog, GamesAddTheirOwnSettings) {
    kke::GameShellModule shell("Racing");
    kke::GameShellModule::GameSetting ghost;
    ghost.key = "racing.ghost";
    ghost.label = "Ghost car";
    ghost.hint = "Race against your best lap.";
    ghost.defaultValue = "true";
    ASSERT_TRUE(shell.addGameSetting(ghost));
    kke::GameShellModule::GameSetting laps;
    laps.key = "racing.laps";
    laps.label = "Laps";
    laps.kind = SettingInfo::Kind::Slider;
    laps.min = 1;
    laps.max = 10;
    laps.step = 1;
    laps.defaultValue = "3";
    ASSERT_TRUE(shell.addGameSetting(laps));
    kke::GameShellModule::GameSetting camera;
    camera.key = "racing.camera";
    camera.label = "Camera";
    camera.kind = SettingInfo::Kind::Choice;
    camera.options = { "Behind", "Bonnet" };
    camera.values = { "behind", "bonnet" };
    ASSERT_TRUE(shell.addGameSetting(camera));

    std::string v;
    ASSERT_TRUE(shell.settingText("racing.ghost", v));
    EXPECT_EQ(v, "true");
    ASSERT_TRUE(shell.settingText("racing.camera", v));
    EXPECT_EQ(v, "behind") << "a choice starts on its first value";
    ASSERT_TRUE(shell.setSetting("racing.laps", "25"));
    ASSERT_TRUE(shell.settingText("racing.laps", v));
    EXPECT_EQ(v, "10") << "clamped to max";
    EXPECT_EQ(shell.engineSettings().custom.at("racing.laps"), "10") << "saved with the player's settings";
    std::string why;
    EXPECT_FALSE(shell.setSetting("racing.camera", "roof", &why));
    EXPECT_FALSE(shell.setSetting("racing.nope", "1", &why));
    EXPECT_NE(why.find("settings.keys"), std::string::npos);

    // The engine's settings by key through the same calls.
    ASSERT_TRUE(shell.setSetting("graphics.quality", "low"));
    ASSERT_TRUE(shell.settingText("performance.renderScale", v));
    EXPECT_EQ(v, "0.75");
    std::string changed;
    shell.onSettingChanged = [&](const std::string& key) { changed = key; };
    ASSERT_TRUE(shell.setSetting("audio.voice", "35"));
    EXPECT_EQ(changed, "audio.voice");
    EXPECT_EQ(shell.engineSettings().audio.voice, 35);

    // Bad definitions.
    kke::GameShellModule::GameSetting bad;
    bad.key = "graphics.bloom"; // the engine's
    bad.label = "Bloom";
    EXPECT_FALSE(shell.addGameSetting(bad, &why));
    bad.key = "my key";
    EXPECT_FALSE(shell.addGameSetting(bad, &why));
    bad.key = "racing.mode";
    bad.kind = SettingInfo::Kind::Choice;
    bad.options = { "A", "B" };
    bad.values = { "a" };
    EXPECT_FALSE(shell.addGameSetting(bad, &why));
    bad.values = { "a", "b" };
    bad.defaultValue = "c";
    EXPECT_FALSE(shell.addGameSetting(bad, &why));
}

} // namespace

// G149: what this machine can't run is greyed out with why: a whole row (Vulkan only, VRS strength without VRS) or a
// choice's options (ray-traced shadows without ray query, more worker threads than the processor has).
TEST(SettingsCatalog, WhatThisMachineCantRunIsLockedWithAReason) {
    for (const kke::SettingInfo& i : kke::settingsCatalog()) {
        if (!i.optionNeeds.empty()) {
            EXPECT_EQ(i.optionNeeds.size(), i.options.size()) << i.key << ": one need per option";
        }
    }
    kke::MachineCaps all;
    all.rayQuery = all.softwareRays = all.shadingRate = true;
    all.cpuThreads = 64;
    for (const kke::SettingInfo& i : kke::settingsCatalog()) {
        EXPECT_EQ(kke::settingLockedBy(i, all), "") << i.key;
        for (size_t k = 0; k < i.options.size(); ++k) EXPECT_EQ(kke::settingOptionLockedBy(i, k, all), "") << i.key << " " << k;
    }
    kke::MachineCaps small; // Vulkan, no ray query, no VRS, 4 threads
    small.softwareRays = true;
    small.cpuThreads = 4;
    const kke::SettingInfo* rays = kke::findSetting("graphics.shadowRays");
    ASSERT_NE(rays, nullptr);
    EXPECT_EQ(kke::settingLockedBy(*rays, small), "") << "off and the software kinds still run";
    EXPECT_EQ(kke::settingOptionLockedBy(*rays, 1, small), "Needs ray tracing hardware") << "kke";
    EXPECT_EQ(kke::settingOptionLockedBy(*rays, 3, small), "") << "kke_software";
    EXPECT_FALSE(kke::settingLockedBy(*kke::findSetting("graphics.shadingRateStrength"), small).empty());
    const kke::SettingInfo* threads = kke::findSetting("performance.workerThreads");
    ASSERT_NE(threads, nullptr);
    EXPECT_EQ(kke::settingOptionLockedBy(*threads, 2, small), "") << "4 threads";
    EXPECT_FALSE(kke::settingOptionLockedBy(*threads, 3, small).empty()) << "6 threads on a 4-thread processor";
    kke::MachineCaps gl = all;
    gl.vulkan = false;
    EXPECT_EQ(kke::settingLockedBy(*kke::findSetting("graphics.vsync"), gl), "Vulkan only");
}

// G149: docs/SETTINGS_REFERENCE.md is the catalog written out (settingsReferenceMarkdown); it may never drift from it.
// KKE_UPDATE_DOCS=1 writes it anew.
TEST(SettingsCatalog, TheReferencePageIsCurrent) {
    const std::string want = kke::settingsReferenceMarkdown();
    const std::string path = std::string(KKE_SOURCE_DIR) + "/docs/SETTINGS_REFERENCE.md";
    if (std::getenv("KKE_UPDATE_DOCS")) {
        std::ofstream(path, std::ios::binary) << want;
        SUCCEED() << "wrote " << path;
        return;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream have;
    have << in.rdbuf();
    EXPECT_TRUE(have.str() == want) << path << " is not the catalog's: KKE_UPDATE_DOCS=1 kke_tests --gtest_filter=SettingsCatalog.TheReferencePageIsCurrent";
    for (const kke::SettingInfo& i : kke::settingsCatalog()) {
        if (i.tab != kke::SettingsTab::Game) {
            EXPECT_NE(want.find("`" + i.key + "`"), std::string::npos) << i.key;
        }
    }
}
