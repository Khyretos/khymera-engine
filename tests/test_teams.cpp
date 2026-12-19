// Teams (khy/Teams.h): a game's teams and team colours from data/teams.json, the lobby's picks resolved over them.

#include "khy/Teams.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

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
