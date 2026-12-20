// Teams (khy/Teams.h): a game's teams and team colours from data/teams.json, the lobby's picks resolved over them.

#include "khy/Teams.h"
#include "khy/modules/TeamsModule.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

using namespace khy;

TEST(Teams, DefaultsAreChaosBuddiesEightTeams) {
    const Teams t;
    ASSERT_EQ(t.teams().size(), 8u);
    ASSERT_EQ(t.palette().size(), 11u);
    EXPECT_EQ(t.teams()[0].id, "red");
    EXPECT_EQ(t.teams()[1].id, "blue");
    EXPECT_EQ(t.colourName(t.teams()[0].trim), "Grey");
    EXPECT_EQ(t.colourIndex("grey"), 9); // case not counted
    EXPECT_EQ(t.colourIndex("Mauve"), -1);
    EXPECT_EQ(Teams::hex(t.colour(0)), "#db211c");
}

TEST(Teams, AFileSetsPaletteAndTeams) {
    Teams t;
    std::string why;
    ASSERT_TRUE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "Sky", "rgb": [0.2, 0.6, 1]}, {"name": "Ember", "rgb": [1, 0.3, 0]},
        {"name": "Ink", "rgb": [0, 0, 0]}], "teams": [{"id": "north", "main": "Sky", "trim": "Ink"}, {"id": "south", "main": "Ember", "trim": "Ink"}]})"), &why)) << why;
    ASSERT_EQ(t.teams().size(), 2u);
    EXPECT_EQ(t.teamIndex("south"), 1);
    EXPECT_EQ(t.colourName(t.teams()[1].main), "Ember");
    // a team naming a colour the palette lacks is refused, and the teams stay as they were
    EXPECT_FALSE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "Sky", "rgb": [0, 0, 1]}], "teams": [{"id": "x", "main": "Red", "trim": "Sky"}]})"), &why));
    EXPECT_NE(why.find("Red"), std::string::npos) << why;
    EXPECT_EQ(t.teams().size(), 2u);
    EXPECT_FALSE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "Sky", "rgb": [0, 1]}]})"), &why)); // not three numbers
}

TEST(Teams, NoTwoTeamsShareAMainColour) {
    const Teams t;
    // player 1 picks Blue for red; blue's default Blue is taken, so blue moves on to the next free colour (Green, which
    // green's default then also yields: green moves on too)
    const std::vector<Teams::Pick> now = t.resolve({ Teams::Pick{ 1, 8 } });
    EXPECT_EQ(now[0][0], 1);
    EXPECT_EQ(now[0][1], 8);
    EXPECT_EQ(now[1][0], 2);
    EXPECT_NE(now[2][0], now[1][0]);
    for (size_t i = 0; i < now.size(); ++i)
        for (size_t j = 0; j < i; ++j) EXPECT_NE(now[i][0], now[j][0]) << i << " " << j;
    // out of range picks are clamped into the palette
    EXPECT_EQ(t.resolve({ Teams::Pick{ 99, -3 } })[0][0], 10);
    EXPECT_EQ(t.resolve({ std::nullopt, Teams::Pick{ 4, 9 } })[1][0], 4);
}

// A file with only a palette keeps the teams, their colours found by name (case not counted) in the new palette; a team
// whose colour the palette lacks drops out, and none left is refused with the teams as they were.
TEST(Teams, APaletteAloneKeepsTheTeamsByColourName) {
    Teams t;
    std::string why;
    ASSERT_TRUE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "red", "rgb": [1, 0, 0]}, {"name": "GREY", "rgb": [0.5, 0.5, 0.5]},
        {"name": "Blue", "rgb": [0, 0, 1]}]})"), &why)) << why;
    ASSERT_EQ(t.teams().size(), 2u); // red and blue: the others' main colours are not in it
    EXPECT_EQ(t.teams()[0].id, "red");
    EXPECT_EQ(t.teams()[0].main, 0);
    EXPECT_EQ(t.teams()[0].trim, 1);
    EXPECT_EQ(t.teams()[1].id, "blue");
    EXPECT_EQ(t.teams()[1].main, 2);
    EXPECT_FALSE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "Sky", "rgb": [0, 0.5, 1]}]})"), &why));
    EXPECT_NE(why.find("default teams' colours"), std::string::npos) << why;
    EXPECT_EQ(t.palette().size(), 3u);
    EXPECT_EQ(t.teams().size(), 2u);
}

// Every refused shape says why and leaves the defaults as they were.
TEST(Teams, RefusedFilesLeaveTheTeamsAsTheyWere) {
    Teams t;
    const char* bad[][2] = {
        { R"([])", "palette" },
        { R"({})", "palette" },
        { R"({"palette": []})", "palette" },
        { R"({"palette": [{"rgb": [1, 0, 0]}]})", "\"name\"" },
        { R"({"palette": [{"name": "Red", "rgb": [1, 0, 0]}], "teams": []})", "list of teams" },
        { R"({"palette": [{"name": "Red", "rgb": [1, 0, 0]}], "teams": [{"main": "Red", "trim": "Red"}]})", "\"id\"" },
        { R"({"palette": [{"name": "Red", "rgb": [1, 0, 0]}], "teams": [{"id": "a", "main": "Red"}]})", "trim colour" },
        { R"({"palette": [{"name": "Red", "rgb": "red"}]})", "three numbers" },
    };
    for (const auto& b : bad) {
        std::string why;
        EXPECT_FALSE(t.load(nlohmann::json::parse(b[0]), &why)) << b[0];
        EXPECT_NE(why.find(b[1]), std::string::npos) << b[0] << " -> " << why;
    }
    EXPECT_FALSE(t.load(nlohmann::json::parse(R"({})"))); // no why asked for: still refused, nothing written
    EXPECT_EQ(t.teams().size(), 8u);
    EXPECT_EQ(t.palette().size(), 11u);
    EXPECT_EQ(t.teamIndex("teal"), 7);
    EXPECT_EQ(t.teamIndex("nobody"), -1);
}

// Colours are kept in 0..1, indices out of range are clamped, and hex() scales then clamps.
TEST(Teams, ColoursClampAndPrintAsHex) {
    Teams t;
    std::string why;
    ASSERT_TRUE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "Hot", "rgb": [2, -1, 0.5]}, {"name": "Cold", "rgb": [0, 0, 1]}],
        "teams": [{"id": "a", "main": "Hot", "trim": "Cold"}]})"), &why)) << why;
    EXPECT_EQ(Teams::hex(t.colour(0)), "#ff0080");
    EXPECT_EQ(t.colour(-5), t.colour(0));
    EXPECT_EQ(t.colour(99), t.colour(1));
    EXPECT_EQ(t.colourName(99), "Cold");
    EXPECT_EQ(t.colourName(-1), "Hot");
    EXPECT_EQ(Teams::hex(glm::vec3(0.5f), 4.0f), "#ffffff");
    EXPECT_EQ(Teams::hex(glm::vec3(0.5f), 0.0f), "#000000");
}

// More teams than colours: resolve() still ends (a team that finds no free colour keeps one), picks past the last team
// are not read, and the trim is never moved.
TEST(Teams, MoreTeamsThanColoursStillResolve) {
    Teams t;
    std::string why;
    ASSERT_TRUE(t.load(nlohmann::json::parse(R"({"palette": [{"name": "A", "rgb": [1, 0, 0]}, {"name": "B", "rgb": [0, 0, 1]}],
        "teams": [{"id": "x", "main": "A", "trim": "B"}, {"id": "y", "main": "A", "trim": "B"}, {"id": "z", "main": "A", "trim": "B"}]})"), &why))
        << why;
    const std::vector<Teams::Pick> now = t.resolve({ std::nullopt, std::nullopt, std::nullopt, Teams::Pick{ 1, 1 }, Teams::Pick{ 0, 0 } });
    ASSERT_EQ(now.size(), 3u);
    EXPECT_EQ(now[0][0], 0);
    EXPECT_EQ(now[1][0], 1);
    EXPECT_TRUE(now[2][0] == 0 || now[2][0] == 1);
    for (const Teams::Pick& p : now) EXPECT_EQ(p[1], 1);
}

// Chaos Buddies' data/teams.json says the same as the built-in defaults (a game without the file looks the same).
TEST(Teams, ChaosBuddiesFileIsTheDefaults) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "games/chaos_buddies/data/teams.json";
    std::ifstream in(file);
    ASSERT_TRUE(in.good()) << file;
    Teams fromFile;
    std::string why;
    ASSERT_TRUE(fromFile.load(nlohmann::json::parse(in), &why)) << why;
    const Teams defaults;
    ASSERT_EQ(fromFile.palette().size(), defaults.palette().size());
    for (size_t i = 0; i < defaults.palette().size(); ++i) {
        EXPECT_EQ(fromFile.palette()[i].name, defaults.palette()[i].name) << i;
        EXPECT_EQ(Teams::hex(fromFile.palette()[i].rgb), Teams::hex(defaults.palette()[i].rgb)) << i;
    }
    ASSERT_EQ(fromFile.teams().size(), defaults.teams().size());
    for (size_t i = 0; i < defaults.teams().size(); ++i) {
        EXPECT_EQ(fromFile.teams()[i].id, defaults.teams()[i].id) << i;
        EXPECT_EQ(fromFile.teams()[i].main, defaults.teams()[i].main) << i;
        EXPECT_EQ(fromFile.teams()[i].trim, defaults.teams()[i].trim) << i;
    }
}

// TeamsModule without a game (no Application, no file): the host's shared colours win over Lua's picks, Lua's over the
// lobby's picker, the picker's over the defaults; an unknown team paints grey.
TEST(TeamsModule, SharedOverLuaOverPickerOverDefaults) {
    TeamsModule m;
    std::vector<Teams::Pick> now = m.current();
    ASSERT_EQ(now.size(), 8u);
    EXPECT_EQ(now[0], (Teams::Pick{ 0, 9 }));
    EXPECT_EQ(now[1], (Teams::Pick{ 1, 9 }));

    m.setPicker([] { return std::vector<std::optional<Teams::Pick>>{ Teams::Pick{ 3, 8 } }; });
    now = m.current();
    EXPECT_EQ(now[0], (Teams::Pick{ 3, 8 }));
    for (size_t i = 0; i < now.size(); ++i)
        for (size_t j = 0; j < i; ++j) EXPECT_NE(now[i][0], now[j][0]) << i << " " << j;

    m.pick(0, { 5, 10 });  // Lua's pick over the picker's
    m.pick(-1, { 1, 1 });  // no team: not kept
    m.pick(20, { 1, 1 });  // past the last team: kept, never read
    now = m.current();
    ASSERT_EQ(now.size(), 8u);
    EXPECT_EQ(now[0], (Teams::Pick{ 5, 10 }));

    glm::vec3 main, trim;
    ASSERT_TRUE(m.coloursOf("red", main, trim));
    EXPECT_EQ(main, m.teams().colour(5));
    EXPECT_EQ(trim, m.teams().colour(10));
    EXPECT_FALSE(m.coloursOf("nobody", main, trim));
    EXPECT_EQ(main, glm::vec3(0.5f));
    EXPECT_EQ(trim, glm::vec3(0.5f));

    m.setShared(std::vector<Teams::Pick>{ Teams::Pick{ 2, 2 } }); // a joiner: the host's colours as they are
    now = m.current();
    ASSERT_EQ(now.size(), 1u);
    EXPECT_EQ(now[0], (Teams::Pick{ 2, 2 }));
    ASSERT_TRUE(m.coloursOf(0, main, trim));
    EXPECT_EQ(main, m.teams().colour(2));
    EXPECT_FALSE(m.coloursOf(1, main, trim)); // the host shared one team

    m.setShared(std::nullopt); // back to this machine's own
    EXPECT_EQ(m.current()[0], (Teams::Pick{ 5, 10 }));
}
