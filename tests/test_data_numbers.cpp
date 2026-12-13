// Numbers in data files (task 160): YAML keeps a number that wouldn't
// write back with the same spelling ("0.900000", "9e-1", "-.5") as text,
// so readers ask khy/DataFile.h for numbers instead of testing
// is_number(). Every spelling reads; a bad value is an error with the file
// and line, never a silent 0.

#include "TestEnv.h"
#include "khy/DataFile.h"
#include "khy/EngineSettings.h"
#include "khy/Mood.h"
#include "khy/ParticleLibrary.h"
#include "khy/PlayBlocks.h"
#include "khy/SceneFile.h"
#include "khy/SoundLibrary.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>

namespace datafile = khy::datafile;
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

// The number a value reads as, or NaN (which no expectation matches) when it reads as none.
double numberOrNaN(const json& v) {
    const auto n = datafile::numberOf(v);
    return n ? *n : std::nan("");
}

struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = khy_test::tempRoot() / ("khy_numbers_" + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    fs::path write(const std::string& name, const std::string& text) const {
        const fs::path p = path / name;
        std::ofstream(p, std::ios::binary) << text;
        return p;
    }
};

json yaml(const std::string& text) {
    json out;
    std::string error;
    EXPECT_TRUE(datafile::parse(text, datafile::Format::Yaml, out, &error)) << error;
    return out;
}

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

} // namespace

TEST(DataNumbers, EverySpellingReads) {
    // As the YAML reader hands them over: the first five stay text.
    const json j = yaml("a: 0.900000\nb: 9e-1\nc: -.5\nd: +2\ne: 5.\nf: 0x1F\ng: 0o17\nh: 1.5\ni: 7\nj: \" 3 \"\nk: 1E+2\n");
    EXPECT_TRUE(j["a"].is_string()); // the cause of the bug: not is_number()
    EXPECT_DOUBLE_EQ(numberOrNaN(j["a"]), 0.9);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["b"]), 0.9);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["c"]), -0.5);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["d"]), 2.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["e"]), 5.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["f"]), 31.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["g"]), 15.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["h"]), 1.5);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["i"]), 7.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["j"]), 3.0);
    EXPECT_DOUBLE_EQ(numberOrNaN(j["k"]), 100.0);
    // Text that only looks a bit like a number stays text: versions keep their spelling.
    EXPECT_EQ(yaml("version: 1.10")["version"], "1.10");
}

TEST(DataNumbers, NotNumbersAreRefused) {
    for (const char* bad : { "fast", "1,5", ".inf", "-.inf", ".nan", "1e999", "1.2.3", "0x", "--1", "1e", "" })
        EXPECT_FALSE(datafile::numberOf(json(bad)).has_value()) << bad;
    EXPECT_FALSE(datafile::numberOf(json(true)).has_value());
    EXPECT_FALSE(datafile::numberOf(json(nullptr)).has_value());
    EXPECT_FALSE(datafile::numberOf(json::array({ 1 })).has_value());
}

TEST(DataNumbers, TypedReads) {
    const json j = yaml("count: \"3\"\nhalf: 3.5\nbig: 1e10\nrate: fast\n");
    EXPECT_EQ(datafile::number<int>(j, "count", 0), 3);
    EXPECT_EQ(datafile::number<int>(j, "missing", 42), 42);
    EXPECT_FLOAT_EQ(datafile::number<float>(j, "half", 0.0f), 3.5f);
    EXPECT_THROW(datafile::number<int>(j, "half", 0), datafile::BadValue);  // not whole
    EXPECT_THROW(datafile::number<int>(j, "big", 0), datafile::BadValue);   // too big for an int
    EXPECT_NO_THROW(datafile::number<double>(j, "big", 0.0));
    try {
        datafile::number<float>(j, "rate", 0.0f);
        FAIL() << "a word where a number goes must not become the fallback";
    } catch (const datafile::BadValue& bad) {
        EXPECT_EQ(bad.node, &j["rate"]);
        EXPECT_EQ(datafile::describe(bad, j), "/rate: 'fast' is not a number");
    }
}

TEST(DataNumbers, PathAndLineOfAValue) {
    const std::string y = "# effects\nfire:\n  layers:\n    - kind: glow\n      rate: 30\n    - kind: smoke\n      opacity: lots\n";
    const json j = yaml(y);
    const json& bad = j["fire"]["layers"][1]["opacity"];
    EXPECT_EQ(datafile::pathOf(j, &bad), "/fire/layers/1/opacity");
    EXPECT_EQ(datafile::lineOf(y, "/fire/layers/1/opacity"), 7);
    EXPECT_EQ(datafile::lineOf(y, "/fire/layers/0/rate"), 5);
    EXPECT_EQ(datafile::lineOf(y, "/fire/nothing"), 0);
    // JSON, with the comments the engine allows, and keys that need escaping.
    const std::string js = "{\n  // a comment\n  \"a/b\": {\n    /* two\n       lines */\n    \"x\": [1,\n      \"two\"]\n  }\n}\n";
    json parsed;
    ASSERT_TRUE(datafile::parseAny(js, parsed));
    EXPECT_EQ(datafile::pathOf(parsed, &parsed["a/b"]["x"][1]), "/a~1b/x/1");
    EXPECT_EQ(datafile::lineOf(js, "/a~1b/x/1"), 7);
}

// The bug as found: opacity 0.900000 in an effect file became 0.
TEST(DataNumbers, EffectFileReadsEverySpelling) {
    TempDir dir;
    const fs::path file = dir.write("fx.yml", "flame:\n"
                                              "  description: test\n"
                                              "  layers:\n"
                                              "    - kind: glow\n"
                                              "      rate: 35\n"
                                              "      opacity: 0.900000\n"
                                              "      rise: 9e-1\n"
                                              "      growth: -.5\n"
                                              "      follow: 0.250000\n"
                                              "      life: [0.300000, 5e-1]\n"
                                              "      color: [1.000000, .5, 2.5e-1]\n"
                                              "      sizeOverLife: [1.000000, 0.500000]\n");
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    std::string error;
    ASSERT_TRUE(lib.load(file, &error)) << error;
    const khy::ParticleLibrary::Layer& l = lib.effect("flame")->layers[0];
    EXPECT_FLOAT_EQ(l.opacity, 0.9f);
    EXPECT_FLOAT_EQ(l.rise, 0.9f);
    EXPECT_FLOAT_EQ(l.growth, -0.5f);
    EXPECT_FLOAT_EQ(l.follow, 0.25f);
    EXPECT_FLOAT_EQ(l.life.min, 0.3f);
    EXPECT_FLOAT_EQ(l.life.max, 0.5f);
    EXPECT_FLOAT_EQ(l.colors[0].y, 0.5f);
    EXPECT_FLOAT_EQ(l.colors[0].z, 0.25f);
    ASSERT_EQ(l.sizeOverLife.size(), 2u);
    EXPECT_FLOAT_EQ(l.sizeOverLife[1], 0.5f);
}

TEST(DataNumbers, BadEffectValueNamesFileAndLine) {
    TempDir dir;
    const fs::path file = dir.write("fx.yml", "flame:\n  layers:\n    - kind: glow\n      rate: 35\n      opacity: lots\n");
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    std::string error;
    EXPECT_FALSE(lib.load(file, &error));
    EXPECT_EQ(error, file.string() + ":5: /flame/layers/0/opacity: 'lots' is not a number") << error;
    EXPECT_EQ(lib.effect("flame"), nullptr); // nothing from a broken file

    // The same in JSON; a wrong value inside a range too.
    const fs::path js = dir.write("fx.json", "{\n  \"flame\": { \"layers\": [\n    { \"kind\": \"glow\", \"rate\": 35,\n      \"life\": [0.3, \"long\"] }\n  ] }\n}\n");
    EXPECT_FALSE(lib.load(js, &error));
    EXPECT_TRUE(contains(error, js.string() + ":4: /flame/layers/0/life/1: 'long' is not a number")) << error;

    // Checks that aren't about a number's spelling get the layer's line too.
    const fs::path range = dir.write("range.yml", "flame:\n  layers:\n    - kind: glow\n      rate: 35\n      follow: 2\n");
    EXPECT_FALSE(lib.load(range, &error));
    EXPECT_TRUE(contains(error, range.string() + ":3: effect 'flame': follow must be 0 to 1")) << error;

    // Without a file (fx.define from Lua, a mod loader): the path still says where.
    EXPECT_FALSE(khy::ParticleLibrary::validate(yaml("flame: { layers: [ { kind: glow, rate: soon } ] }"), &error));
    EXPECT_EQ(error, "/flame/layers/0/rate: 'soon' is not a number");
}

// The same mistake in the other YAML readers.
TEST(DataNumbers, OtherReaders) {
    TempDir dir;
    { // scenes
        const std::string ok = "format: khy.scene\nversion: 1\nworldSeed: \"7\"\nobjects:\n  - asset: SM_Rock\n    yaw: 0.900000\n    scale: 2.000000\n";
        const khy::SceneFile s = khy::SceneFile::parse(ok, "rock.scene.yml");
        EXPECT_FLOAT_EQ(s.objects[0].yaw, 0.9f);
        EXPECT_FLOAT_EQ(s.objects[0].scale.x, 2.0f);
        EXPECT_EQ(s.worldSeed, 7u);
        try {
            khy::SceneFile::parse("format: khy.scene\nversion: 1\nobjects:\n  - asset: SM_Rock\n    yaw: left\n", "rock.scene.yml");
            FAIL() << "a bad yaw must not load as 0";
        } catch (const std::exception& e) {
            EXPECT_STREQ(e.what(), "rock.scene.yml:5: /objects/0/yaw: 'left' is not a number");
        }
    }
    { // sound mappings
        const fs::path f = dir.write("sound_events.yml", "events:\n  door:\n    files: [door.wav]\n    gain: 0.900000\n    pitchJitter: 5e-2\n");
        khy::SoundLibrary sounds;
        std::string error;
        ASSERT_TRUE(sounds.loadFile(f, &error)) << error;
        EXPECT_FLOAT_EQ(sounds.find("door")->gain, 0.9f);
        EXPECT_FLOAT_EQ(sounds.find("door")->pitchJitter, 0.05f);
        const fs::path bad = dir.write("bad_events.yml", "events:\n  door:\n    files: [door.wav]\n    gain: loud\n");
        EXPECT_FALSE(sounds.loadFile(bad, &error));
        EXPECT_EQ(error, bad.string() + ":4: /events/door/gain: 'loud' is not a number");
    }
    { // settings: a wrong value keeps the default (and says so); a right one in any spelling is used
        const khy::EngineSettings s = khy::settingsFromJson("graphics:\n  fieldOfView: 70.000000\n  windowWidth: \"1280\"\n  windowHeight: 7.2e2\n");
        EXPECT_FLOAT_EQ(s.graphics.fieldOfView, 70.0f);
        EXPECT_EQ(s.graphics.windowWidth, 1280);
        EXPECT_EQ(s.graphics.windowHeight, 720);
    }
    { // play blocks
        std::vector<khy::PlayBlock> blocks;
        std::string error;
        ASSERT_TRUE(khy::playBlocksFromText("id: rock\nlabel: Rock\nassets: [SM_Rock]\nscale: 1.500000\n", blocks, &error)) << error;
        EXPECT_FLOAT_EQ(blocks[0].scale, 1.5f);
        EXPECT_FALSE(khy::playBlocksFromText("id: rock\nlabel: Rock\nassets: [SM_Rock]\nscale: big\n", blocks, &error));
        EXPECT_EQ(error, "line 4: /scale: 'big' is not a number");
    }
    { // moods (these already refused a bad value; now every spelling reads)
        khy::Mood m;
        std::string error;
        EXPECT_TRUE(khy::parseMood(yaml("exposure: 1.100000\n"), dir.path, m, &error)) << error;
        EXPECT_FLOAT_EQ(m.exposure, 1.1f);
    }
}
