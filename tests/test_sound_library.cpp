#include "kke/SoundLibrary.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <string>

using namespace kke;

namespace {

nlohmann::json mapping() {
    return nlohmann::json::parse(R"({
        "version": 1,
        "packs": { "Shapeforms": { "licence": "Shapeforms Audio License Agreement.pdf", "ship": "yes" } },
        "events": {
            "impact": ["Shapeforms/thud.wav"],
            "impact.metal": { "files": ["Shapeforms/metal_1.wav", "Shapeforms/metal_2.wav", "Shapeforms/metal_3.wav"],
                              "heavy": ["Shapeforms/metal_big.wav"], "heavyFrom": 0.7, "gain": 0.5, "pitchJitter": 0.1 },
            "ui.focus": ["SILENT HILL SFX/menu.ogg", "UI/hover.wav"],
            "ambience.night": ["Silent_Hill/loop.ogg"],
            "empty": []
        }
    })");
}

} // namespace

TEST(SoundLibrary, ReadsListsAndObjects) {
    SoundLibrary lib;
    std::string error;
    ASSERT_TRUE(lib.load(mapping(), "/sounds", &error)) << error;
    ASSERT_NE(lib.find("impact.metal"), nullptr);
    EXPECT_EQ(lib.find("impact.metal")->files.size(), 3u);
    EXPECT_FLOAT_EQ(lib.find("impact.metal")->gain, 0.5f);
    EXPECT_EQ(lib.packs().at("Shapeforms").ship, "yes");
    EXPECT_EQ(lib.find("empty"), nullptr); // an event with no files is not there
}

TEST(SoundLibrary, AMoreSpecificEventFallsBackALevel) {
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(mapping(), "/sounds"));
    EXPECT_EQ(lib.find("impact.metal.big"), lib.find("impact.metal"));
    EXPECT_EQ(lib.find("impact.glass"), lib.find("impact"));
    EXPECT_EQ(lib.find("footstep.dirt"), nullptr);
    EXPECT_TRUE(lib.pick("footstep.dirt").path.empty());
}

TEST(SoundLibrary, NeverUsesTheRippedSilentHillSounds) {
    EXPECT_TRUE(SoundLibrary::isForbidden("SILENT HILL SFX/menu.ogg"));
    EXPECT_TRUE(SoundLibrary::isForbidden("packs/silent_hill/x.wav"));
    EXPECT_TRUE(SoundLibrary::isForbidden("Silent-Hill/x.wav"));
    EXPECT_FALSE(SoundLibrary::isForbidden("Horror SFX Complete/silent night.ogg"));
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(mapping(), "/sounds"));
    ASSERT_NE(lib.find("ui.focus"), nullptr);
    EXPECT_EQ(lib.find("ui.focus")->files, std::vector<std::string>{ "UI/hover.wav" });
    EXPECT_EQ(lib.find("ambience.night"), nullptr); // its only file was refused
    EXPECT_EQ(lib.refused().size(), 2u);
}

TEST(SoundLibrary, HardHitsUseTheHeavyFiles) {
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(mapping(), "/sounds"));
    for (uint32_t seed = 1; seed < 20; ++seed) {
        EXPECT_NE(lib.pick("impact.metal", 0.3f, seed).path.find("metal_"), std::string::npos);
        EXPECT_NE(lib.pick("impact.metal", 0.9f, seed).path.find("metal_big"), std::string::npos);
    }
}

TEST(SoundLibrary, SameSeedSameSoundAndPitchWithinTheJitter) {
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(mapping(), "/sounds"));
    std::set<std::string> seen;
    for (uint32_t seed = 1; seed < 64; ++seed) {
        const SoundLibrary::Pick a = lib.pick("impact.metal", 0.3f, seed);
        const SoundLibrary::Pick b = lib.pick("impact.metal", 0.3f, seed);
        EXPECT_EQ(a.path, b.path);
        EXPECT_FLOAT_EQ(a.pitch, b.pitch);
        EXPECT_GE(a.pitch, 0.9f);
        EXPECT_LE(a.pitch, 1.1f);
        EXPECT_FLOAT_EQ(a.gain, 0.5f);
        EXPECT_EQ(std::filesystem::path(a.path).parent_path().parent_path(), std::filesystem::path("/sounds"));
        seen.insert(a.path);
    }
    EXPECT_EQ(seen.size(), 3u); // every variation gets used
}

TEST(SoundLibrary, NeverTheSameFileTwiceRunning) {
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(mapping(), "/sounds"));
    std::string last;
    for (int i = 0; i < 200; ++i) {
        const std::string p = lib.pick("impact.metal", 0.3f).path;
        EXPECT_NE(p, last);
        last = p;
    }
}

TEST(SoundLibrary, EventPartsFromNames) {
    EXPECT_EQ(SoundLibrary::eventPart("Toggle on"), "toggle_on");
    EXPECT_EQ(SoundLibrary::eventPart("Default"), "default");
    EXPECT_EQ(SoundLibrary::eventPart("  Wet  Mud! "), "wet_mud");
}

TEST(SoundLibrary, LoadsAYamlFileWithPathsBesideIt) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_sound_library_test";
    std::filesystem::create_directories(dir);
    {
        std::ofstream f(dir / "sound_events.yaml");
        f << "version: 1\nevents:\n  gun.rifle:\n    files: [Guns/rifle_1.wav, Guns/rifle_2.wav]\n  ui.tick: [UI/tick.ogg]\n";
    }
    SoundLibrary lib;
    std::string error;
    ASSERT_TRUE(lib.loadFile(dir / "sound_events.yaml", &error)) << error;
    EXPECT_EQ(lib.events().size(), 2u);
    EXPECT_EQ(lib.root(), dir);
    EXPECT_EQ(std::filesystem::path(lib.pick("gun.rifle", 0.5f, 3).path).parent_path(), dir / "Guns");
    std::filesystem::remove_all(dir);
}

TEST(SoundLibrary, AMappingWithoutEventsIsAnError) {
    SoundLibrary lib;
    std::string error;
    EXPECT_FALSE(lib.load(nlohmann::json::parse(R"({"packs": {}})"), "/", &error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(lib.load(nlohmann::json::array(), "/", &error));
}
