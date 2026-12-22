// JSON and YAML data files, interchangeably (khy/DataFile.h): the same
// value from either, and the newest file winning when both exist.

#include "TestEnv.h"
#include "khy/ContentPacks.h"
#include "khy/DataFile.h"
#include "khy/EngineSettings.h"
#include "khy/GameManifest.h"
#include "khy/SceneFile.h"
#include "khy/server/ServerAccess.h"
#include "khy/server/ServerConfig.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>

namespace datafile = khy::datafile;
namespace fs = std::filesystem;
using nlohmann::json;
using datafile::Format;

namespace {

struct TempDir {
    fs::path path;
    TempDir() {
        std::random_device rd;
        path = khy_test::tempRoot() / ("khy_datafile_" + std::to_string(rd()) + std::to_string(rd()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// Sets a file's modification time `seconds` from now, so "newest" doesn't
// depend on how fast the test writes.
void age(const fs::path& file, int seconds) {
    fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::seconds(seconds));
}

json yaml(const std::string& text) {
    json out;
    std::string error;
    EXPECT_TRUE(datafile::parse(text, Format::Yaml, out, &error)) << error;
    return out;
}

} // namespace

TEST(DataFile, YamlReadsLikeTheSameJson) {
    const json fromYaml = yaml(R"(
id: com.example.frost
title: Frost
version: 1.10        # stays "1.10": 1.1 would be another version
build: 7
ratio: 0.5
code: "007"
zip: 007
enabled: true
norway: no           # YAML 1.2: text, not false
nothing: ~
empty:
quoted: "true"
dependencies:
  - lib >= 1.2
  - "? hd_textures"
nested: {a: [1, 2], b: {c: x}}
)");
    const json expected = json::parse(R"({
        "id": "com.example.frost", "title": "Frost", "version": "1.10", "build": 7, "ratio": 0.5,
        "code": "007", "zip": "007", "enabled": true, "norway": "no", "nothing": null, "empty": null,
        "quoted": "true", "dependencies": ["lib >= 1.2", "? hd_textures"], "nested": {"a": [1, 2], "b": {"c": "x"}} })");
    EXPECT_EQ(fromYaml, expected) << fromYaml.dump(2);
}

// Decimal numbers in YAML: a number only when it reads back as written. The
// same answers on every platform: Android's C++ library reads them through
// another path (DataFile.cpp, no floating-point from_chars there).
TEST(DataFile, YamlDecimalNumbersAreTheSameOnEveryPlatform) {
    const json fromYaml = yaml(R"(
half: 0.5
negative: -0.25
gravity: 9.81
tiny: 1e-05
big: 1e+30
pi: 3.141592653589793
padded: 2.50         # text: 2.5 would not write back as "2.50"
bare: .5             # text for the same reason
thousand: 1e3        # text: written back it would be 1000.0
version: 1.10.2      # not a number at all
huge: 1e999          # too big for a double: text
)");
    const json expected = json::parse(R"({
        "half": 0.5, "negative": -0.25, "gravity": 9.81, "tiny": 1e-05, "big": 1e+30, "pi": 3.141592653589793,
        "padded": "2.50", "bare": ".5", "thousand": "1e3", "version": "1.10.2", "huge": "1e999" })");
    EXPECT_EQ(fromYaml, expected) << fromYaml.dump(2);
    EXPECT_TRUE(fromYaml["gravity"].is_number_float());
    EXPECT_TRUE(fromYaml["huge"].is_string());
}

TEST(DataFile, RoundTripsThroughBothFormats) {
    const json data = json::parse(R"({"s": "1.2", "t": "true", "e": "", "n": null, "i": -3, "d": 2.5, "b": false,
                                      "a": ["x: y", "- dash", "#hash"], "o": {"123": "key that looks like a number"}})");
    for (Format f : { Format::Json, Format::Yaml }) {
        json back;
        std::string error;
        ASSERT_TRUE(datafile::parse(datafile::dump(data, f), f, back, &error)) << error << "\n" << datafile::dump(data, f);
        EXPECT_EQ(back, data) << datafile::dump(data, f);
    }
}

TEST(DataFile, BadFilesSayWhy) {
    json out;
    std::string error;
    EXPECT_FALSE(datafile::parse("a: [1, 2", Format::Yaml, out, &error));
    EXPECT_NE(error.find("YAML"), std::string::npos);
    EXPECT_FALSE(datafile::parse("{", Format::Json, out, &error));
    EXPECT_NE(error.find("JSON"), std::string::npos);
    EXPECT_FALSE(datafile::parse("? [a]\n: b\n", Format::Yaml, out, &error)) << "non-text keys";
    EXPECT_FALSE(datafile::loadFile("pack.toml", out, &error));
    EXPECT_EQ(datafile::formatOf("A.YAML"), Format::Yaml);
    EXPECT_FALSE(datafile::formatOf("a.txt"));
}

TEST(DataFile, NewestWinsWhenBothExistAndDiffer) {
    TempDir t;
    datafile::Loaded loaded;
    std::string error;
    EXPECT_FALSE(datafile::load(t.path, "pack", loaded, &error));
    EXPECT_EQ(datafile::saveTarget(t.path, "pack"), t.path / "pack.json");

    write(t.path / "pack.json", R"({"id": "a", "title": "From JSON"})");
    write(t.path / "pack.yml", "id: a\ntitle: From YAML\n");
    age(t.path / "pack.json", -60);
    ASSERT_TRUE(datafile::load(t.path, "pack", loaded, &error)) << error;
    EXPECT_EQ(loaded.data["title"], "From YAML");
    EXPECT_EQ(loaded.file, t.path / "pack.yml");
    EXPECT_NE(loaded.warning.find("pack.json"), std::string::npos) << loaded.warning;
    EXPECT_NE(loaded.warning.find("pack.yml"), std::string::npos);
    EXPECT_EQ(datafile::saveTarget(t.path, "pack"), t.path / "pack.yml");

    // Edit the JSON one: now it's the newest and wins.
    age(t.path / "pack.json", 60);
    ASSERT_TRUE(datafile::load(t.path, "pack", loaded, &error));
    EXPECT_EQ(loaded.data["title"], "From JSON");

    // The same content in both: no warning.
    write(t.path / "pack.yml", "id: a\ntitle: From JSON\n");
    ASSERT_TRUE(datafile::load(t.path, "pack", loaded, &error));
    EXPECT_TRUE(loaded.warning.empty()) << loaded.warning;

    // The newest is broken: an error, not the older file behind the author's back.
    write(t.path / "pack.yml", "id: [\n");
    age(t.path / "pack.yml", 120);
    EXPECT_FALSE(datafile::load(t.path, "pack", loaded, &error));
    EXPECT_NE(error.find("pack.yml"), std::string::npos) << error;
}

TEST(DataFile, SaveWritesTheFormatOfTheName) {
    TempDir t;
    const json data = { { "id", "x" }, { "version", "1.10" } };
    ASSERT_TRUE(datafile::saveFile(t.path / "mods.yaml", data));
    json back;
    ASSERT_TRUE(datafile::loadFile(t.path / "mods.yaml", back));
    EXPECT_EQ(back, data);
    EXPECT_FALSE(fs::exists(t.path / "mods.yaml.tmp"));
    EXPECT_FALSE(datafile::saveFile(t.path / "mods.txt", data));
}

TEST(DataFile, PacksModListsAndGamesInYaml) {
    namespace packs = khy::packs;
    TempDir t;
    write(t.path / "mods" / "axe" / "pack.yml", R"(
id: axe
title: Better axe
version: 1.2
dependencies: [lib >= 1.0]
)");
    write(t.path / "mods" / "axe" / "scripts" / "axe.lua", "damage = 10");
    write(t.path / "mods" / "lib" / "pack.yaml", "id: lib\ntitle: Lib\nversion: 1\n");
    std::vector<packs::Problem> problems;
    const auto found = packs::discover({ { t.path / "mods", "mods" } }, &problems);
    ASSERT_EQ(found.size(), 2u);
    EXPECT_TRUE(problems.empty());
    EXPECT_EQ(found[0].version, "1.2");

    write(t.path / "mods.yml", "format: khy-modlist-1\npacks:\n  - {id: lib, enabled: false}\n");
    packs::ModList list;
    ASSERT_TRUE(packs::ModList::load(t.path / "mods.json", list)) << "mods.yml answers for mods.json";
    EXPECT_FALSE(list.enabled("lib"));
    const packs::MountPlan plan = packs::resolve(found, list, {});
    EXPECT_TRUE(plan.order.empty()) << "axe needs lib, which is off";

    const packs::Mount mount(t.path / "data", packs::resolve(found, {}, {}));
    EXPECT_FALSE(mount.exists("pack.yml")) << "a pack's own manifest isn't data, in any format";
    EXPECT_TRUE(mount.exists("scripts/axe.lua"));

    write(t.path / "game" / "game.yml", "id: com.example.game\ntitle: Game\nversion: 0.3\ntags: [demo]\n");
    const khy::GameManifest g = khy::loadGameManifest((t.path / "game").string());
    EXPECT_EQ(g.id, "com.example.game");
    EXPECT_EQ(g.version, "0.3");
    EXPECT_EQ(g.tags, std::vector<std::string>{ "demo" });
}

// ---- By path: the readers that are handed "save/access.json" and the like.

namespace {

std::string readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

} // namespace

TEST(DataFile, TextOfUnknownFormatIsJsonOrYaml) {
    json a, b;
    ASSERT_TRUE(datafile::parseAny(R"({"port": 7, "roles": ["a"]})", a));
    ASSERT_TRUE(datafile::parseAny("port: 7\nroles:\n  - a\n", b));
    EXPECT_EQ(a, b);
    ASSERT_TRUE(datafile::parseAny("{\n  // the port\n  \"port\": 7 /* ok */\n}", a)) << "JSON may carry comments";
    EXPECT_EQ(a["port"], 7);
    std::string error;
    EXPECT_FALSE(datafile::parseAny("{ \"a\": 1,, }", a, &error));
    EXPECT_NE(error.find("JSON"), std::string::npos) << "starts like JSON, so the JSON error: " << error;
    EXPECT_FALSE(datafile::parseAny("a: [1, 2\n", a, &error));
    EXPECT_NE(error.find("YAML"), std::string::npos) << error;
}

TEST(DataFile, RefusesAliasBombsAndDeepNesting) {
    // Nine levels of ten aliases each: a billion values once expanded.
    std::string bomb = "a0: &a0 [x, x, x, x, x, x, x, x, x, x]\n";
    for (int i = 1; i < 10; ++i) {
        bomb += "a" + std::to_string(i) + ": &a" + std::to_string(i) + " [";
        for (int k = 0; k < 10; ++k) bomb += std::string(k ? ", " : "") + "*a" + std::to_string(i - 1);
        bomb += "]\n";
    }
    json out;
    std::string error;
    EXPECT_FALSE(datafile::parse(bomb, Format::Yaml, out, &error));
    EXPECT_NE(error.find("million"), std::string::npos) << error;

    std::string deep;
    for (int i = 0; i < 300; ++i) deep += std::string(static_cast<size_t>(i) * 2, ' ') + "k:\n";
    deep += std::string(600, ' ') + "k: x\n";
    EXPECT_FALSE(datafile::parse(deep, Format::Yaml, out, &error));
    EXPECT_FALSE(error.empty());

    ASSERT_TRUE(datafile::parse("base: &b {hp: 10}\nbat: *b\n", Format::Yaml, out, &error)) << error;
    EXPECT_EQ(out["bat"]["hp"], 10) << "ordinary aliases still work";
}

TEST(DataFile, EmptyListsAndMapsRoundTripThroughYaml) {
    const json data = { { "none", json::array() }, { "obj", json::object() }, { "line", "two\nlines" }, { "pad", " x " },
                        { "nested", { { "a", { { "b", "c: d" } } } } } };
    json back;
    std::string error;
    const std::string yaml = datafile::dump(data, Format::Yaml);
    ASSERT_TRUE(datafile::parse(yaml, Format::Yaml, back, &error)) << error << "\n" << yaml;
    EXPECT_EQ(back, data) << yaml;
}

TEST(DataFile, PathsAndListingNames) {
    EXPECT_EQ(datafile::nameOf("forest.scene.yaml", ".scene"), "forest");
    EXPECT_EQ(datafile::nameOf("forest.scene.json", ".scene"), "forest");
    EXPECT_EQ(datafile::nameOf("forest.json", ".scene"), "");
    EXPECT_EQ(datafile::nameOf("forest.scene.txt", ".scene"), "");
    EXPECT_EQ(datafile::resolve("no/such/notes.txt"), fs::path("no/such/notes.txt"));
    EXPECT_EQ(datafile::resolve("no/such/file.json"), fs::path("no/such/file.json"));
}

TEST(DataFile, ByPathTheNewestSpellingIsRead) {
    TempDir t;
    write(t.path / "server.yml", "name: Den\n");
    std::string text;
    fs::path used;
    ASSERT_TRUE(datafile::readText(t.path / "server.json", text, nullptr, &used));
    EXPECT_EQ(used, t.path / "server.yml");

    json out;
    std::string error = "x";
    bool exists = true;
    EXPECT_FALSE(datafile::loadPath(t.path / "missing.json", out, &error, &exists));
    EXPECT_FALSE(exists);
    EXPECT_EQ(error, "");

    write(t.path / "info.json", R"({"title": "old"})");
    write(t.path / "info.yml", "title: new\n");
    age(t.path / "info.json", -60);
    ASSERT_TRUE(datafile::loadPath(t.path / "info.json", out));
    EXPECT_EQ(out["title"], "new");
    age(t.path / "info.json", 60);
    ASSERT_TRUE(datafile::loadPath(t.path / "info.yml", out));
    EXPECT_EQ(out["title"], "old") << "asking for the .yml still gets the newer .json";

    EXPECT_EQ(datafile::saveTarget(t.path / "new.json"), t.path / "new.json") << "no file yet: JSON";
    EXPECT_EQ(datafile::saveTarget(t.path / "server.json"), t.path / "server.yml");
    EXPECT_EQ(datafile::forFile("{\"a\": 1}", t.path / "x.json"), "{\"a\": 1}");
    EXPECT_EQ(datafile::forFile("{\"a\": 1}", t.path / "x.yml"), "a: 1\n");
}

TEST(DataFile, ServerFilesInYaml) {
    TempDir t;
    write(t.path / "server.yml", "name: Den\nport: 7000\npassword: 1234\nroles: [players, leaderboard]\n");
    khy::server::ServerConfig c;
    std::vector<std::string> errors;
    EXPECT_TRUE(c.loadFile((t.path / "server.json").string(), errors));
    ASSERT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(c.name, "Den");
    EXPECT_EQ(c.port, 7000);
    EXPECT_EQ(c.password, "1234") << "a number in YAML is still a fine password";
    EXPECT_TRUE(c.hasRole("leaderboard"));

    write(t.path / "access.yaml", "admins:\n  - Kees\nbans:\n  - name: griefer\n    reason: tnt\n");
    khy::server::ServerAccess a;
    ASSERT_TRUE(a.load((t.path / "access.json").string(), errors));
    EXPECT_TRUE(a.isAdmin("kees"));
    a.ban("", "10.0.0.9", "spam");
    ASSERT_TRUE(a.save((t.path / "access.json").string()));
    EXPECT_FALSE(fs::exists(t.path / "access.json")) << "saved into the YAML file, not beside it";
    const std::string saved = readAll(t.path / "access.yaml");
    EXPECT_EQ(saved.find('{'), std::string::npos) << saved;
    khy::server::ServerAccess b;
    ASSERT_TRUE(b.load((t.path / "access.json").string(), errors));
    EXPECT_NE(b.admit("x", "10.0.0.9").find("spam"), std::string::npos);
}

TEST(DataFile, ScenesAndSettingsInYaml) {
    TempDir t;
    write(t.path / "forest.scene.yml", "format: khy.scene\nversion: 1\nname: forest\nobjects:\n  - asset: SM_Tree\n    position: [1, 0, 2]\n");
    const khy::SceneFile s = khy::SceneFile::load((t.path / "forest.scene.json").string());
    EXPECT_EQ(s.name, "forest");
    ASSERT_EQ(s.objects.size(), 1u);
    EXPECT_EQ(s.objects[0].asset, "SM_Tree");

    write(t.path / "settings.yaml", "graphics:\n  vsync: false\naudio:\n  master: 50\n");
    std::string error;
    const khy::EngineSettings e = khy::loadSettingsFile((t.path / "settings.json").string(), &error);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_FALSE(e.graphics.vsync);
    EXPECT_EQ(e.audio.master, 50);
    ASSERT_TRUE(khy::saveSettingsFile(e, (t.path / "settings.json").string()));
    EXPECT_FALSE(fs::exists(t.path / "settings.json"));
    EXPECT_FALSE(khy::loadSettingsFile((t.path / "settings.json").string()).graphics.vsync);
}

// A pack, a save or a network message nested far deeper than anything real:
// the parser is iterative, but dumping, copying or destroying the value
// recurses once per level, so an unbounded parse would overflow the stack.
// parse() refuses it (fail-on-old: before the depth cap this returned true and
// then crashed destroying the 200k-deep value).
TEST(DataFile, RefusesDeeplyNestedJson) {
    const int depth = 200000;
    std::string text;
    text.reserve(static_cast<size_t>(depth) * 6 + 16);
    for (int i = 0; i < depth; ++i) text += "{\"a\":";
    text += '1';
    for (int i = 0; i < depth; ++i) text += '}';

    json out;
    std::string error;
    EXPECT_FALSE(datafile::parse(text, Format::Json, out, &error));
    EXPECT_NE(error.find("deep"), std::string::npos) << error;

    // A shallow document is still accepted and round-trips.
    json shallow;
    ASSERT_TRUE(datafile::parse(R"({"a":{"b":{"c":1}}})", Format::Json, shallow, &error)) << error;
    EXPECT_EQ(shallow["a"]["b"]["c"], 1);
}

// The server and other code that parses untrusted JSON directly uses
// parseJsonSafe, which hands back a discarded value (never a crash) when the
// text is malformed or nested too deep.
TEST(DataFile, ParseJsonSafeRefusesDeepAndBad) {
    const int depth = 200000;
    std::string deep;
    deep.reserve(static_cast<size_t>(depth) * 6 + 16);
    for (int i = 0; i < depth; ++i) deep += '[';
    deep += '1';
    for (int i = 0; i < depth; ++i) deep += ']';
    EXPECT_TRUE(datafile::parseJsonSafe(deep).is_discarded());

    EXPECT_TRUE(datafile::parseJsonSafe("{not json").is_discarded());

    const json ok = datafile::parseJsonSafe(R"({"t":"q","v":true})");
    ASSERT_FALSE(ok.is_discarded());
    EXPECT_EQ(ok.value("t", std::string()), "q");

    EXPECT_TRUE(datafile::parseOrderedJsonSafe(deep).is_discarded());
    EXPECT_EQ(datafile::parseOrderedJsonSafe(R"({"z":1,"a":2})").dump(), R"({"z":1,"a":2})") << "keys stay as written";
}

// yaml-cpp is pinned at 0.9.0, which handles these two inputs cleanly (a
// normal error, no crash). A later bump to a bad commit would regress them
// (e.g. the PopIndent stack underflow, github.com/jbeder/yaml-cpp#1475), so
// keep them as a guard: the parse must be refused and must not crash.
TEST(DataFile, YamlScannerInputsAreRefusedNotCrashed) {
    json out;
    std::string error;
    // issue #1475: a stale simple key crossing a line, then a block scalar.
    EXPECT_FALSE(datafile::parse("!\n: |\nb\n>\n|\n  !\n>", Format::Yaml, out, &error));

    // Deeply nested block mapping: refused by yaml-cpp's own depth guard.
    std::string deep;
    std::string pad;
    for (int i = 0; i < 3000; ++i) {
        deep += pad + "a:\n";
        pad += ' ';
    }
    deep += pad + "1\n";
    EXPECT_FALSE(datafile::parse(deep, Format::Yaml, out, &error));
}
