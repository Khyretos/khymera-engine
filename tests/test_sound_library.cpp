#include "kke/CookedFile.h"
#include "kke/SoundLibrary.h"
#include "kke/WavFile.h"
#include "kke/modules/AudioModule.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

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

TEST(SoundLibrary, CreditsAndFilesForARelease) {
    const nlohmann::json data = nlohmann::json::parse(R"({
        "packs": {
            "lolurio Free Cozy Game UI SFX Pack": { "licence": "CC BY 4.0", "ship": "packed", "credit": "UI Sound Effects by lolurio" },
            "Essentials_Series_NOX_SOUND": { "licence": "CC0", "ship": "packed" },
            "Helton Yan's Old-School Shonen SFX": { "licence": "CC BY 4.0", "ship": "packed", "credit": "Old-School Shonen SFX by Helton Yan" }
        },
        "events": {
            "ui.focus": ["lolurio Free Cozy Game UI SFX Pack/WAV/UI SFX_MENU_Hover.wav"],
            "ui.tick": ["lolurio Free Cozy Game UI SFX Pack/WAV/UI SFX_MENU_Scroll.wav", "lolurio Free Cozy Game UI SFX Pack/WAV/UI SFX_MENU_Hover.wav"],
            "footstep": { "files": ["Essentials_Series_NOX_SOUND/Footsteps/walk_01.wav"], "heavy": ["Essentials_Series_NOX_SOUND/Footsteps/land_01.wav"] }
        }
    })");
    SoundLibrary lib;
    ASSERT_TRUE(lib.load(data, "/sounds"));
    // Helton Yan is in the packs but no event uses it: no credit line.
    EXPECT_EQ(lib.credits(), std::vector<std::string>{ "UI Sound Effects by lolurio" });
    EXPECT_EQ(lib.packs().at("lolurio Free Cozy Game UI SFX Pack").ship, "packed");
    const std::vector<std::string> all = lib.allFiles();
    EXPECT_EQ(all.size(), 4u); // the hover sound twice in the mapping, once here; heavy files too
    EXPECT_EQ(SoundLibrary::packOf("Essentials_Series_NOX_SOUND/Footsteps/walk_01.wav"), "Essentials_Series_NOX_SOUND");
    EXPECT_EQ(SoundLibrary::packOf("loose.wav"), "");
}

// A release ships the packs cooked (their licences: inside a game only,
// never files anyone can lift out; Shapeforms says so in as many words).
// The engine must play a cooked sound like a plain one.
TEST(SoundLibrary, ACookedSoundPlaysLikeAPlainOne) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_cooked_sound_test";
    std::filesystem::create_directories(dir);
    std::vector<float> tone(4800);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin(static_cast<float>(i) * 0.06f);
    const std::filesystem::path plain = dir / "plain.wav";
    std::string error;
    ASSERT_TRUE(writeWav(plain.string(), tone.data(), tone.size(), 1, 48000, &error)) << error;
    std::vector<uint8_t> bytes, cookedBytes;
    {
        std::ifstream in(plain, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    ASSERT_TRUE(cooked::cook(bytes, cookedBytes, &error)) << error;
    const std::filesystem::path cookedPath = dir / "cooked.wav";
    std::ofstream(cookedPath, std::ios::binary).write(reinterpret_cast<const char*>(cookedBytes.data()), static_cast<std::streamsize>(cookedBytes.size()));
    ASSERT_TRUE(cooked::isCookedFile(cookedPath.string()));

    AudioModule audio;
    audio.settings.sampleRate = 48000;
    const SoundHandle a = audio.loadSound(plain.string());
    const SoundHandle b = audio.loadSound(cookedPath.string());
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    EXPECT_EQ(a->samples.size(), tone.size());
    EXPECT_EQ(a->samples, b->samples);
    EXPECT_FALSE(audio.loadSound((dir / "missing.wav").string()));
    std::filesystem::remove_all(dir);
}
