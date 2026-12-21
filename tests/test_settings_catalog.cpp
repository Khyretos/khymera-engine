// The settings catalog (khy/SettingsCatalog.h): every saved player setting is in it, each one reads
// and writes back by key, the presets are what they say, every word has its Dutch and Spanish, and the
// player's feel reaches the input maps. Plus the game's own settings through the shared menu.
#include "khy/EngineSettings.h"
#include "khy/InputMap.h"
#include "khy/SettingsCatalog.h"
#include "khy/HardwareTarget.h"
#include "khy/ResourceGovernor.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

using khy::EngineSettings;
using khy::SettingInfo;

// Saved settings that are deliberately not a row of their own, and why.
const std::set<std::string> kNotARow = {
    "graphics.fullscreen",          // graphics.windowMode
    "graphics.exclusiveFullscreen", // graphics.windowMode
    "graphics.windowWidth",         // graphics.resolution
    "graphics.windowHeight",        // graphics.resolution
    "graphics.showDebugOverlay",    // the developer's F1 panels, not a player's setting
    "controls.keyBindings",         // the Controls page (Change buttons)
    "gameplay.difficulty",          // each game's own (GameShellModule::settings / settings.add)
    "gameplay.catchUpSteps",        // the game's own (game.json "physics"), G694
    "gameplay.showDamageNumbers",
};

std::vector<std::string> savedKeys() {
    const nlohmann::json j = nlohmann::json::parse(khy::settingsToJson(EngineSettings{}));
    std::vector<std::string> keys;
    for (const auto& [section, fields] : j.items()) {
        if (!fields.is_object() || section == "custom") continue;
        for (const auto& [field, value] : fields.items()) keys.push_back(section + "." + field);
    }
    return keys;
}

nlohmann::json localeStrings(const char* code) {
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/assets/locales/" + code + ".json");
    EXPECT_TRUE(in.good()) << code;
    std::stringstream ss;
    ss << in.rdbuf();
    return nlohmann::json::parse(ss.str()).at("strings");
}

TEST(SettingsCatalog, EverySavedSettingHasARow) {
    for (const std::string& key : savedKeys()) {
        if (kNotARow.count(key)) continue;
        EXPECT_NE(khy::findSetting(key), nullptr) << key << " is saved but has no row: add it to SettingsCatalog.cpp (or to kNotARow, with why)";
    }
}

TEST(SettingsCatalog, EveryRowIsWhole) {
    std::set<std::string> keys;
    for (const SettingInfo& i : khy::settingsCatalog()) {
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
    for (int k = 0; k < khy::kSettingsTabCount; ++k) {
        const auto tab = static_cast<khy::SettingsTab>(k);
        const bool any = std::any_of(khy::settingsCatalog().begin(), khy::settingsCatalog().end(), [&](const SettingInfo& i) { return i.tab == tab; });
        EXPECT_EQ(any, tab != khy::SettingsTab::Game) << khy::settingsTabName(tab);
    }
}

// Every value a row offers reads back the same, survives settings.json, and sanitize() leaves it alone
// (a menu range wider than sanitize's would jump back after a restart).
TEST(SettingsCatalog, EveryValueRoundTrips) {
    for (const SettingInfo& i : khy::settingsCatalog()) {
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
            ASSERT_TRUE(khy::setSettingValue(i, s, v, &why)) << i.key << " = " << v << ": " << why;
            EngineSettings sane = s;
            sane.sanitize();
            const EngineSettings back = khy::settingsFromJson(khy::settingsToJson(s));
            if (i.kind == SettingInfo::Kind::Slider) {
                const float want = std::stof(v);
                EXPECT_NEAR(std::stof(khy::settingValue(i, s)), want, 1e-4f) << i.key;
                EXPECT_NEAR(std::stof(khy::settingValue(i, sane)), want, 1e-4f) << i.key << ": sanitize() moves " << v;
                EXPECT_NEAR(std::stof(khy::settingValue(i, back)), want, 1e-4f) << i.key << ": lost in settings.json";
            } else {
                EXPECT_EQ(khy::settingValue(i, s), v) << i.key;
                EXPECT_EQ(khy::settingValue(i, sane), v) << i.key << ": sanitize() moves " << v;
                EXPECT_EQ(khy::settingValue(i, back), v) << i.key << ": lost in settings.json";
            }
        }
    }
}

TEST(SettingsCatalog, BadValuesAreRefusedAndNumbersClamped) {
    EngineSettings s;
    std::string why;
    EXPECT_FALSE(khy::setSettingValue(*khy::findSetting("graphics.bloom"), s, "maybe", &why));
    EXPECT_NE(why.find("graphics.bloom"), std::string::npos);
    EXPECT_FALSE(khy::setSettingValue(*khy::findSetting("graphics.upscaler"), s, "dlss", &why));
    EXPECT_NE(why.find("fsr2"), std::string::npos) << "the error lists what it can be";
    EXPECT_FALSE(khy::setSettingValue(*khy::findSetting("audio.music"), s, "loud", &why));
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("audio.music"), s, "250"));
    EXPECT_EQ(s.audio.music, 100);
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.upscaler"), s, "FSR2"));
    EXPECT_EQ(s.graphics.upscaler, "fsr2");
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.windowMode"), s, "exclusive"));
    EXPECT_TRUE(s.graphics.fullscreen);
    EXPECT_TRUE(s.graphics.exclusiveFullscreen);
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.windowMode"), s, "windowed"));
    EXPECT_FALSE(s.graphics.fullscreen);
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.resolution"), s, "1600x900"));
    EXPECT_EQ(s.graphics.windowWidth, 1600);
    EXPECT_EQ(s.graphics.windowHeight, 900);
    EXPECT_FALSE(khy::setSettingValue(*khy::findSetting("graphics.resolution"), s, "huge"));
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.frameRateLimit"), s, "144"));
    EXPECT_EQ(s.graphics.frameRateLimit, 144.0f);
}

TEST(SettingsCatalog, PresetsMatchThemselvesAndHighIsTheDefault) {
    EXPECT_EQ(khy::matchingQualityPreset(EngineSettings{}), static_cast<int>(khy::QualityPreset::High));
    for (int k = 0; k < khy::kQualityPresetCount; ++k) {
        EngineSettings s;
        s.graphics.motionBlur = true; // taste settings don't make it Custom
        s.graphics.weatherParticles = 0.25f;
        khy::applyQualityPreset(s, static_cast<khy::QualityPreset>(k));
        EXPECT_EQ(khy::matchingQualityPreset(s), k);
        EXPECT_TRUE(s.graphics.motionBlur) << "a preset leaves taste settings alone";
        EXPECT_EQ(s.graphics.weatherParticles, 0.25f);
        EngineSettings sane = s;
        sane.sanitize();
        EXPECT_TRUE(sane == s) << "preset " << k << " is inside sanitize's ranges";
    }
    EngineSettings s;
    khy::applyQualityPreset(s, khy::QualityPreset::Low);
    s.graphics.bloom = true; // changed by hand
    EXPECT_EQ(khy::matchingQualityPreset(s), -1);
    const SettingInfo& quality = *khy::findSetting("graphics.quality");
    EXPECT_EQ(khy::settingValue(quality, s), "custom");
    ASSERT_TRUE(khy::setSettingValue(quality, s, "ultra"));
    EXPECT_TRUE(s.graphics.globalIllumination);
    EXPECT_EQ(s.graphics.reflections, "khy");
    EXPECT_EQ(khy::settingValue(quality, s), "ultra");
    // Low is cheaper than Medium, Medium than High, in what costs the most.
    EngineSettings low, medium, high;
    khy::applyQualityPreset(low, khy::QualityPreset::Low);
    khy::applyQualityPreset(medium, khy::QualityPreset::Medium);
    khy::applyQualityPreset(high, khy::QualityPreset::High);
    EXPECT_LT(low.performance.renderScale, medium.performance.renderScale);
    // G849: Low on a phone must not draw more pixels than the phone's own default (it kept 1080x2400 where the default is 720p).
    EngineSettings onPhone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GT(onPhone.performance.pixelBudgetMpx, 0.0f);
    const float phoneBudget = onPhone.performance.pixelBudgetMpx;
    khy::applyQualityPreset(onPhone, khy::QualityPreset::Low);
    EXPECT_FLOAT_EQ(onPhone.performance.pixelBudgetMpx, phoneBudget);
    EXPECT_FLOAT_EQ(low.performance.pixelBudgetMpx, 0.0f) << "a desktop has no cap, Low adds none";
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
    for (int k = 0; k < khy::kSettingsTabCount; ++k) words.insert(khy::settingsTabName(static_cast<khy::SettingsTab>(k)));
    for (const SettingInfo& i : khy::settingsCatalog()) {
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
        for (int k = 0; k < khy::kSettingsTabCount; ++k) {
            const std::string tab = khy::settingsTabName(static_cast<khy::SettingsTab>(k));
            ASSERT_TRUE(strings.contains(tab)) << code << ".json has no \"" << tab << "\"";
            EXPECT_NE(strings.at(tab).get<std::string>(), tab) << code << ".json leaves the \"" << tab << "\" tab in English";
        }
    }
}

TEST(SettingsCatalog, ResolutionsParse) {
    int w = 0, h = 0;
    EXPECT_TRUE(khy::parseResolution("1920x1080", w, h));
    EXPECT_EQ(w, 1920);
    EXPECT_EQ(h, 1080);
    EXPECT_TRUE(khy::parseResolution("auto", w, h));
    EXPECT_EQ(w, 0);
    EXPECT_FALSE(khy::parseResolution("1920 x 1080", w, h));
    EXPECT_FALSE(khy::parseResolution("10x10", w, h));
    EXPECT_FALSE(khy::parseResolution("x1080", w, h));
    EXPECT_EQ(khy::resolutionText(2560, 1440), "2560x1440");
    EXPECT_EQ(khy::resolutionText(0, 0), "auto");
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
    EXPECT_TRUE(khy::settingsFromJson(khy::settingsToJson(s)) == s);
    s.controls.stickDeadzone = 3.0f;
    s.controls.triggerPoint = -1.0f;
    s.audio.voice = 400;
    s.sanitize();
    EXPECT_EQ(s.controls.stickDeadzone, 0.5f);
    EXPECT_EQ(s.controls.triggerPoint, 0.0f);
    EXPECT_EQ(s.audio.voice, 100);
}

TEST(SettingsCatalog, VoiceAndMenuVolumesHaveTheirOwnSliders) {
    khy::AudioMixer m(48000, 8);
    EngineSettings::Audio v;
    v.effects = 70;
    v.voice = 50;
    v.ui = 20;
    khy::AudioModule::applyVolumes(m, v, true);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(khy::SoundCategory::Impact)], 0.7f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(khy::SoundCategory::Voice)], 0.5f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(khy::SoundCategory::Ui)], 0.2f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(khy::SoundCategory::Alert)], 0.2f);
}

// ---- the player's feel on the input maps

class FakeState : public khy::InputState {
public:
    std::map<std::tuple<int, int>, float> values;
    void set(khy::SourceKind k, int code, float v) { values[{ int(k), code }] = v; }
    float value(const khy::InputSource& s, const std::vector<uint32_t>*) const override {
        auto it = values.find({ int(s.kind), s.code });
        return it == values.end() ? 0.0f : it->second;
    }
};

khy::InputSource padAxis(int a) { return { khy::SourceKind::GamepadAxis, 0, a, 0 }; }

TEST(SettingsCatalog, PlayerFeelReachesEveryBinding) {
    khy::InputMap map;
    map.defineAction({ "look.rate", "Look", "Movement", "game", khy::ActionType::Axis2D, false });
    map.defineAction({ "look", "Look (mouse)", "Movement", "game", khy::ActionType::Axis2D, false });
    map.defineAction({ "fire", "Fire", "Combat" });
    map.defineAction({ "steer", "Steer", "Driving", "game", khy::ActionType::Axis1D });
    khy::Binding stick;
    stick.action = "look.rate";
    stick.source = padAxis(2); // right stick x
    stick.sourceY = padAxis(3);
    stick.trigger = khy::Trigger::Continuous;
    stick.deadzone = 0.1f;
    map.addBinding(stick);
    khy::Binding mouse;
    mouse.action = "look";
    mouse.source = { khy::SourceKind::MouseMotion, 0, 0, 0 };
    mouse.trigger = khy::Trigger::Continuous;
    map.addBinding(mouse);
    khy::Binding trigger;
    trigger.action = "fire";
    trigger.source = padAxis(5); // right trigger
    trigger.threshold = 0.5f;
    map.addBinding(trigger);
    khy::Binding steer;
    steer.action = "steer";
    steer.source = padAxis(0);
    steer.trigger = khy::Trigger::Continuous;
    map.addBinding(steer);

    FakeState state;
    double t = 0.0;
    auto step = [&] { map.update(state, t += 1.0 / 60.0); };

    // As the game made them.
    state.set(khy::SourceKind::GamepadAxis, 2, 0.25f);
    state.set(khy::SourceKind::GamepadAxis, 5, 0.3f);
    state.set(khy::SourceKind::GamepadAxis, 0, 0.25f);
    state.set(khy::SourceKind::MouseMotion, 0, 10.0f);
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
    map.setPlayerFeel(khy::playerFeelFrom(s));
    step();
    EXPECT_EQ(map.axis2("look.rate").x, 0.0f) << "0.25 is inside a 0.3 dead zone";
    EXPECT_EQ(map.axis("steer"), 0.0f) << "every stick, not only look";
    EXPECT_TRUE(map.held("fire")) << "0.3 is past a 0.2 press point";
    EXPECT_NEAR(map.axis2("look").x, -20.0f, 1e-4f) << "mouse look x2, turned around";
    state.set(khy::SourceKind::GamepadAxis, 2, 1.0f);
    step();
    EXPECT_NEAR(map.axis2("look.rate").x, -1.5f, 1e-3f) << "stick look x1.5, turned around";
    // 0 keeps the game's own.
    map.setPlayerFeel(khy::playerFeelFrom(EngineSettings{}));
    state.set(khy::SourceKind::GamepadAxis, 2, 0.25f);
    step();
    EXPECT_GT(map.axis2("look.rate").x, 0.0f);
    EXPECT_FALSE(map.held("fire"));
}

// G544: gyro aim, off by default; "aim" only while the aim action is held, "always" always.
TEST(SettingsCatalog, GyroAimTurnsTheViewOnlyWhenTheSettingSaysSo) {
    EngineSettings s;
    EXPECT_EQ(s.controls.gyroAim, "off") << "off by default";
    EXPECT_EQ(khy::playerFeelFrom(s).gyroAim, khy::InputMap::GyroAim::Off);
    s.controls.gyroAim = "aim";
    s.controls.gyroSpeed = 2.0f;
    EXPECT_TRUE(khy::settingsFromJson(khy::settingsToJson(s)) == s) << "kept in the settings file";
    s.controls.gyroAim = "sideways";
    s.controls.gyroSpeed = 99.0f;
    s.sanitize();
    EXPECT_EQ(s.controls.gyroAim, "off");
    EXPECT_EQ(s.controls.gyroSpeed, 5.0f);

    khy::InputMap map;
    map.defineAction({ "look.rate", "Look", "Movement", "game", khy::ActionType::Axis2D, false });
    map.defineAction({ "aim", "Aim", "Combat" });
    khy::Binding lt;
    lt.action = "aim";
    lt.source = padAxis(4); // left trigger
    lt.trigger = khy::Trigger::Continuous;
    map.addBinding(lt);
    FakeState state;
    double t = 0.0;
    auto step = [&] { map.update(state, t += 1.0 / 60.0); };
    // the controller turns left at 60 degrees a second and tips up at 30
    state.set(khy::SourceKind::Gyro, 1, 60.0f);
    state.set(khy::SourceKind::Gyro, 0, 30.0f);
    step();
    EXPECT_EQ(map.axis2("look.rate"), glm::vec2(0.0f)) << "off: the gyro does nothing";

    EngineSettings aimOnly;
    aimOnly.controls.gyroAim = "aim";
    map.setPlayerFeel(khy::playerFeelFrom(aimOnly));
    step();
    EXPECT_EQ(map.axis2("look.rate"), glm::vec2(0.0f)) << "while aiming: not aiming yet";
    state.set(khy::SourceKind::GamepadAxis, 4, 1.0f);
    step();
    step(); // (aim is read as it stood)
    EXPECT_NEAR(map.axis2("look.rate").x, -0.5f, 1e-4f) << "60 of 120 degrees a second: half a stick, to the left";
    EXPECT_NEAR(map.axis2("look.rate").y, 0.25f, 1e-4f) << "tipped up: looks up";
    state.set(khy::SourceKind::GamepadAxis, 4, 0.0f);
    step();
    step();
    EXPECT_EQ(map.axis2("look.rate"), glm::vec2(0.0f)) << "let go of aim: the gyro stops";

    EngineSettings always;
    always.controls.gyroAim = "always";
    always.controls.gyroSpeed = 2.0f;
    always.controls.invertY = true;
    map.setPlayerFeel(khy::playerFeelFrom(always));
    step();
    EXPECT_NEAR(map.axis2("look.rate").x, -1.0f, 1e-4f) << "always, at twice the speed";
    EXPECT_NEAR(map.axis2("look.rate").y, -0.5f, 1e-4f) << "and the player's invert";
    state.set(khy::SourceKind::Gyro, 1, 0.4f); // a controller lying on the table drifts a little
    state.set(khy::SourceKind::Gyro, 0, -0.3f);
    step();
    EXPECT_EQ(map.axis2("look.rate"), glm::vec2(0.0f)) << "drift under 0.75 degrees a second is still";
}

// 229a (Kees 2026-11-24): Settings > Controls "Crouch": Toggle (the default) or Hold. The engine binds crouch
// as a Toggle trigger; with Hold it is held only while the button is down.
TEST(SettingsCatalog, CrouchTogglesOrHoldsAsTheSettingSays) {
    EngineSettings s;
    EXPECT_EQ(s.controls.crouchMode, "toggle") << "toggle by default";
    EXPECT_TRUE(khy::playerFeelFrom(s).holdToggles.empty());
    s.controls.crouchMode = "sideways";
    s.sanitize();
    EXPECT_EQ(s.controls.crouchMode, "toggle");
    s.controls.crouchMode = "hold";
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)).controls.crouchMode, "hold") << "saved and read back";

    khy::InputMap map;
    map.defineAction({ "crouch", "Crouch", "Movement" });
    khy::Binding c;
    c.action = "crouch";
    c.source = { khy::SourceKind::Key, 0, 6, 0 };
    c.trigger = khy::Trigger::Toggle;
    map.addBinding(c);
    FakeState state;
    double t = 0.0;
    auto press = [&](bool down) {
        state.set(khy::SourceKind::Key, 6, down ? 1.0f : 0.0f);
        map.update(state, t += 1.0 / 60.0);
    };
    // Toggle: a press and let go crouches, the next stands.
    press(true);
    press(false);
    EXPECT_TRUE(map.held("crouch")) << "toggle: crouched after one press";
    press(true);
    press(false);
    EXPECT_FALSE(map.held("crouch")) << "toggle: standing after the second";

    map.setPlayerFeel(khy::playerFeelFrom(s));
    EXPECT_TRUE(map.holdsToggle("crouch"));
    EXPECT_FALSE(map.holdsToggle("jump"));
    press(true);
    EXPECT_TRUE(map.held("crouch")) << "hold: crouched while down";
    EXPECT_TRUE(map.pressed("crouch"));
    press(true);
    EXPECT_TRUE(map.held("crouch"));
    press(false);
    EXPECT_FALSE(map.held("crouch")) << "hold: standing once let go";
    press(true);
    press(false);
    EXPECT_FALSE(map.held("crouch")) << "hold: a tap leaves no crouch behind";
}

// ---- the game's own settings, through the shared menu (no window needed)

TEST(SettingsCatalog, GamesAddTheirOwnSettings) {
    khy::GameShellModule shell("Racing");
    khy::GameShellModule::GameSetting ghost;
    ghost.key = "racing.ghost";
    ghost.label = "Ghost car";
    ghost.hint = "Race against your best lap.";
    ghost.defaultValue = "true";
    ASSERT_TRUE(shell.addGameSetting(ghost));
    khy::GameShellModule::GameSetting laps;
    laps.key = "racing.laps";
    laps.label = "Laps";
    laps.kind = SettingInfo::Kind::Slider;
    laps.min = 1;
    laps.max = 10;
    laps.step = 1;
    laps.defaultValue = "3";
    ASSERT_TRUE(shell.addGameSetting(laps));
    khy::GameShellModule::GameSetting camera;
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
    khy::GameShellModule::GameSetting bad;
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

// G149, the menu template: every engine setting is on the page unless the game hides its row; the setting still works.
TEST(SettingsCatalog, AGameHidesTheRowsItHasNoUseFor) {
    khy::GameShellModule shell("Flat");
    std::string why;
    EXPECT_FALSE(shell.hideSetting("graphics.nope", &why)) << "a typo must not hide nothing quietly";
    EXPECT_NE(why.find("SETTINGS_REFERENCE"), std::string::npos);
    EXPECT_FALSE(shell.hideSetting("nothing.*", &why));

    ASSERT_TRUE(shell.hideSetting("graphics.cloud*"));
    ASSERT_TRUE(shell.hideSetting("graphics.shadowRays"));
    EXPECT_FALSE(shell.settingShown("graphics.cloudDetail"));
    EXPECT_FALSE(shell.settingShown("graphics.cloudShadows"));
    EXPECT_FALSE(shell.settingShown("graphics.shadowRays"));
    EXPECT_TRUE(shell.settingShown("graphics.shadows")) << "a key hides only itself, not every key it starts";
    EXPECT_TRUE(shell.settingShown("graphics.bloom"));
    std::string v;
    ASSERT_TRUE(shell.settingText("graphics.shadowRays", v)) << "a hidden setting still reads by key";
    EXPECT_TRUE(shell.setSetting("graphics.shadowRays", v)) << "and changes by key";

    // Every row of a tab hidden: the tab goes too; shown again, it's back.
    EXPECT_TRUE(shell.settingsTabShown(khy::SettingsTab::Sound));
    std::vector<std::string> soundKeys;
    for (const SettingInfo& i : khy::settingsCatalog())
        if (i.tab == khy::SettingsTab::Sound) soundKeys.push_back(i.key);
    ASSERT_FALSE(soundKeys.empty());
    for (const std::string& k : soundKeys) ASSERT_TRUE(shell.hideSetting(k));
    EXPECT_FALSE(shell.settingsTabShown(khy::SettingsTab::Sound));
    shell.showSetting(soundKeys.front());
    EXPECT_TRUE(shell.settingsTabShown(khy::SettingsTab::Sound));

    // The game's own rows hide the same way.
    khy::GameShellModule::GameSetting laps;
    laps.key = "flat.laps";
    laps.label = "Laps";
    laps.kind = SettingInfo::Kind::Slider;
    laps.max = 10;
    ASSERT_TRUE(shell.addGameSetting(laps));
    EXPECT_TRUE(shell.settingsTabShown(khy::SettingsTab::Game));
    ASSERT_TRUE(shell.hideSetting("flat.*"));
    EXPECT_FALSE(shell.settingsTabShown(khy::SettingsTab::Game));
    shell.showSetting("graphics.cloud*");
    EXPECT_TRUE(shell.settingShown("graphics.cloudDetail"));
}

} // namespace

// G149: what this machine can't run is greyed out with why: a whole row (Vulkan only, VRS strength without VRS) or a
// choice's options (ray-traced shadows without ray query, more worker threads than the processor has).
TEST(SettingsCatalog, WhatThisMachineCantRunIsLockedWithAReason) {
    for (const khy::SettingInfo& i : khy::settingsCatalog()) {
        if (!i.optionNeeds.empty()) {
            EXPECT_EQ(i.optionNeeds.size(), i.options.size()) << i.key << ": one need per option";
        }
    }
    khy::MachineCaps all;
    all.rayQuery = all.softwareRays = all.shadingRate = true;
    all.cpuThreads = 64;
    for (const khy::SettingInfo& i : khy::settingsCatalog()) {
        EXPECT_EQ(khy::settingLockedBy(i, all), "") << i.key;
        for (size_t k = 0; k < i.options.size(); ++k) EXPECT_EQ(khy::settingOptionLockedBy(i, k, all), "") << i.key << " " << k;
    }
    khy::MachineCaps small; // Vulkan, no ray query, no VRS, 4 threads
    small.softwareRays = true;
    small.cpuThreads = 4;
    const khy::SettingInfo* rays = khy::findSetting("graphics.shadowRays");
    ASSERT_NE(rays, nullptr);
    EXPECT_EQ(khy::settingLockedBy(*rays, small), "") << "off and the software kinds still run";
    EXPECT_EQ(khy::settingOptionLockedBy(*rays, 1, small), "Needs ray tracing hardware") << "khy";
    EXPECT_EQ(khy::settingOptionLockedBy(*rays, 3, small), "") << "khy_software";
    EXPECT_FALSE(khy::settingLockedBy(*khy::findSetting("graphics.shadingRateStrength"), small).empty());
    const khy::SettingInfo* threads = khy::findSetting("performance.workerThreads");
    ASSERT_NE(threads, nullptr);
    EXPECT_EQ(khy::settingOptionLockedBy(*threads, 2, small), "") << "4 threads";
    EXPECT_FALSE(khy::settingOptionLockedBy(*threads, 3, small).empty()) << "6 threads on a 4-thread processor";
    khy::MachineCaps gl = all;
    gl.vulkan = false;
    EXPECT_EQ(khy::settingLockedBy(*khy::findSetting("graphics.vsync"), gl), "Vulkan only");
    // PF9: the GL renderer draws the scene at the render scale and the picture-size limit, so the GL tier may set them.
    EXPECT_EQ(khy::settingLockedBy(*khy::findSetting("performance.renderScale"), gl), "");
    EXPECT_EQ(khy::settingLockedBy(*khy::findSetting("performance.pixelBudgetMpx"), gl), "");
}

// G149: docs/SETTINGS_REFERENCE.md is the catalog written out (settingsReferenceMarkdown); it may never drift from it.
// KHY_UPDATE_DOCS=1 writes it anew.
TEST(SettingsCatalog, TheReferencePageIsCurrent) {
    const std::string want = khy::settingsReferenceMarkdown();
    const std::string path = std::string(KHY_SOURCE_DIR) + "/docs/SETTINGS_REFERENCE.md";
    if (std::getenv("KHY_UPDATE_DOCS")) {
        std::ofstream(path, std::ios::binary) << want;
        SUCCEED() << "wrote " << path;
        return;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream have;
    have << in.rdbuf();
    EXPECT_TRUE(have.str() == want) << path << " is not the catalog's: KHY_UPDATE_DOCS=1 khy_tests --gtest_filter=SettingsCatalog.TheReferencePageIsCurrent";
    for (const khy::SettingInfo& i : khy::settingsCatalog()) {
        if (i.tab != khy::SettingsTab::Game) {
            EXPECT_NE(want.find("`" + i.key + "`"), std::string::npos) << i.key;
        }
    }
}

// A phone's Settings menu leaves out what only a desktop has (G413: it showed "Borderless sits over the desktop").
TEST(SettingsCatalog, DesktopOnlyRowsAreTheWindowOnes) {
    for (const char* key : { "graphics.windowMode", "graphics.display", "graphics.resolution", "graphics.vsync" }) {
        EXPECT_TRUE(khy::desktopOnlySetting(key)) << key;
        EXPECT_NE(khy::findSetting(key), nullptr) << key; // a renamed key must not silently stay in the phone's menu
    }
    for (const char* key : { "graphics.frameRateLimit", "performance.renderScale", "graphics.brightness", "graphics.uiScale" })
        EXPECT_FALSE(khy::desktopOnlySetting(key)) << key;
}

// G494: the Phone-like preset puts the phone profile's costly settings on a desktop, and the others take them off again.
TEST(SettingsCatalog, ThePhoneLikePresetIsThePhoneProfilesCostlySettings) {
    EngineSettings s;
    s.graphics.motionBlur = true; // taste
    khy::applyQualityPreset(s, khy::QualityPreset::PhoneLike);
    const EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    EXPECT_EQ(s.graphics.shadows, phone.graphics.shadows);
    EXPECT_EQ(s.graphics.liteShading, true);
    EXPECT_EQ(s.graphics.leanShading, true);
    EXPECT_FLOAT_EQ(s.performance.pixelBudgetMpx, 0.93f);
    EXPECT_FLOAT_EQ(s.performance.maxLivePieces, 250.0f);
    EXPECT_FALSE(s.graphics.contactShadows);
    EXPECT_TRUE(s.graphics.motionBlur);
    EXPECT_EQ(khy::matchingQualityPreset(s), static_cast<int>(khy::QualityPreset::PhoneLike));
    EXPECT_EQ(khy::settingValue(*khy::findSetting("graphics.quality"), s), "phone");
    // Back to High: everything the preset moved is the default again.
    ASSERT_TRUE(khy::setSettingValue(*khy::findSetting("graphics.quality"), s, "high"));
    EXPECT_FALSE(s.graphics.leanShading);
    EXPECT_FLOAT_EQ(s.performance.pixelBudgetMpx, 0.0f);
    EXPECT_FLOAT_EQ(s.performance.maxLivePieces, 0.0f);
    EXPECT_EQ(khy::matchingQualityPreset(s), static_cast<int>(khy::QualityPreset::High));
}

// G849 r4 (phone 61bc88178: Low kept 647x1438 but still ran slower than the default, CB 20.8 vs 28.0 fps, KD 42.7 vs
// 59.9): Low was rebuilt from the desktop defaults, so on a phone it turned the sun's shadows, decals, lamp highlights,
// mist, cloud shadows and 8x anisotropy back on. On a device Low is never costlier than the device's own profile.
TEST(SettingsCatalog, LowOnAPhoneTurnsNothingOnThatThePhoneHasOff) {
    const EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    for (const EngineSettings& start : { phone, EngineSettings{} }) { // from the phone's default, and from High (the menu route)
        EngineSettings low = start;
        khy::applyQualityPreset(low, khy::QualityPreset::Low, &phone);
        const auto& g = low.graphics;
        const auto& p = phone.graphics;
        EXPECT_TRUE(!g.shadows || p.shadows) << "sun shadows";
        EXPECT_TRUE(!g.contactShadows || p.contactShadows);
        EXPECT_TRUE(!g.instantBounce || p.instantBounce);
        EXPECT_TRUE(!g.globalIllumination || p.globalIllumination);
        EXPECT_TRUE(!g.volumetricFog || p.volumetricFog);
        EXPECT_TRUE(!g.smaa || p.smaa);
        EXPECT_TRUE(!g.taa || p.taa);
        EXPECT_TRUE(!g.bloom || p.bloom);
        EXPECT_TRUE(!g.surfaceDecals || p.surfaceDecals) << "decals";
        EXPECT_TRUE(!g.lampHighlights || p.lampHighlights) << "lamp highlights";
        EXPECT_TRUE(g.liteShading || !p.liteShading) << "lite shading kept";
        EXPECT_TRUE(g.leanShading || !p.leanShading) << "lean shading kept";
        EXPECT_LE(g.msaa, p.msaa);
        EXPECT_LE(g.shadowResolution, p.shadowResolution);
        EXPECT_LE(g.anisotropy, p.anisotropy) << "anisotropy (8 on desktop, 2 on the phone)";
        EXPECT_LE(g.lodBias, p.lodBias);
        EXPECT_LE(g.textureDetail, p.textureDetail);
        EXPECT_LE(g.groundMist, p.groundMist);
        EXPECT_LE(g.weatherSurfaces, p.weatherSurfaces);
        EXPECT_LE(g.cloudVolume, p.cloudVolume);
        EXPECT_LE(g.cloudShadows, p.cloudShadows);
        EXPECT_EQ(g.upscaler, p.upscaler);
        EXPECT_GT(low.performance.pixelBudgetMpx, 0.0f);
        EXPECT_LE(low.performance.pixelBudgetMpx, phone.performance.pixelBudgetMpx) << "the phone's 720p limit, whatever came before";
        EXPECT_LE(low.performance.renderScale, phone.performance.renderScale);
        // And it is still Low: what Low lowers stays lowered.
        EXPECT_EQ(g.msaa, 1);
        EXPECT_FALSE(g.bloom);
        EXPECT_FLOAT_EQ(low.performance.renderScale, 0.75f);
    }
    // Every other preset keeps the phone's picture limit too (High from the menu used to clear it).
    for (khy::QualityPreset preset : { khy::QualityPreset::Medium, khy::QualityPreset::High, khy::QualityPreset::Ultra }) {
        EngineSettings s = phone;
        khy::applyQualityPreset(s, preset, &phone);
        EXPECT_FLOAT_EQ(s.performance.pixelBudgetMpx, phone.performance.pixelBudgetMpx) << static_cast<int>(preset);
    }
    // A desktop (no device): the presets as before, no limit.
    EngineSettings desktop;
    khy::applyQualityPreset(desktop, khy::QualityPreset::Low, nullptr);
    EXPECT_FLOAT_EQ(desktop.performance.pixelBudgetMpx, 0.0f);
    EXPECT_TRUE(desktop.graphics.shadows);
}

// G849 r5 (phone 89c8dd72c: default and Low both drew 647 x 1438): the renderer takes the smaller of the render scale and
// the picture limit, so under the phone's limit Low's 0.75 counted for nothing. Low's own limit is the device's at 0.75 a
// side, and pressing Low again changes nothing.
TEST(SettingsCatalog, LowOnAPhoneDrawsAQuarterFewerPixelsASideThanThePhonesLimit) {
    const EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    ASSERT_GT(phone.performance.pixelBudgetMpx, 0.0f) << "the phone profile has a picture limit";
    for (const EngineSettings& start : { phone, EngineSettings{} }) {
        EngineSettings low = start;
        khy::applyQualityPreset(low, khy::QualityPreset::Low, &phone);
        EXPECT_NEAR(low.performance.pixelBudgetMpx, phone.performance.pixelBudgetMpx * 0.5625f, 1e-4f);
        // What the renderer will draw on the phone's 1080 x 2400 screen: 0.75 of the default's size a side.
        const float atDefault = khy::scaleForPixelBudget(phone.performance.renderScale, phone.performance.pixelBudgetMpx, 1080.0f, 2400.0f);
        const float atLow = khy::scaleForPixelBudget(low.performance.renderScale, low.performance.pixelBudgetMpx, 1080.0f, 2400.0f);
        EXPECT_NEAR(atLow / atDefault, 0.75f, 0.01f) << "default " << atDefault << ", Low " << atLow;
        EngineSettings again = low;
        khy::applyQualityPreset(again, khy::QualityPreset::Low, &phone);
        EXPECT_TRUE(again == low) << "Low twice is Low (the menu shows Low, not Custom)";
    }
    // The other presets keep the phone's own limit (Low's smaller one goes when the player picks High again).
    EngineSettings high = phone;
    khy::applyQualityPreset(high, khy::QualityPreset::Low, &phone);
    khy::applyQualityPreset(high, khy::QualityPreset::High, &phone);
    EXPECT_FLOAT_EQ(high.performance.pixelBudgetMpx, phone.performance.pixelBudgetMpx);
}

// G849 r5: KHY_QUALITY names the presets for the settings module and for the renderer's start-up alike.
TEST(SettingsCatalog, KhyQualityNamesThePresets) {
    EXPECT_EQ(khy::qualityPresetNamed("low"), static_cast<int>(khy::QualityPreset::Low));
    EXPECT_EQ(khy::qualityPresetNamed("medium"), static_cast<int>(khy::QualityPreset::Medium));
    EXPECT_EQ(khy::qualityPresetNamed("high"), static_cast<int>(khy::QualityPreset::High));
    EXPECT_EQ(khy::qualityPresetNamed("ultra"), static_cast<int>(khy::QualityPreset::Ultra));
    EXPECT_EQ(khy::qualityPresetNamed("phone"), static_cast<int>(khy::QualityPreset::PhoneLike));
    EXPECT_EQ(khy::qualityPresetNamed("Low"), -1) << "names as written, lower case";
    EXPECT_EQ(khy::qualityPresetNamed(""), -1);
    EXPECT_EQ(khy::qualityPresetNamed(nullptr), -1);
}

// G849 r5 (phone 89c8dd72c: a KHY_QUALITY=low bench still said "msaa 2"): MSAA is baked into the scene pipelines at start-up
// from the settings file, before any module runs, so the run's preset must be applied there too, ahead of setMsaaSamples.
TEST(SettingsCatalog, TheRunsPresetIsAppliedBeforeMsaaIsChosen) {
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/engine/src/backends/render/vulkan/ApplicationVulkan.cpp", std::ios::binary);
    ASSERT_TRUE(in.good());
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const size_t preset = src.find("qualityPresetNamed(");
    const size_t msaa = src.find("setMsaaSamples(");
    ASSERT_NE(preset, std::string::npos) << "start-up reads KHY_QUALITY";
    ASSERT_NE(msaa, std::string::npos);
    EXPECT_LT(preset, msaa) << "the preset is applied before MSAA is chosen";
}
