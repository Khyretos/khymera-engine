// Auto-tile rules (khy/AutoTile.h): a 3x3 neighbourhood decides the tile shown, first rule wins.
#include "khy/AutoTile.h"

#include <gtest/gtest.h>

using namespace khy::autotile;

namespace {

Rule rule(std::array<int32_t, 9> p, uint16_t out) {
    Rule r;
    r.pattern = p;
    r.out = out;
    return r;
}

} // namespace

TEST(AutoTile, FirstFittingRuleWinsAndOutsideCountsAsEmpty) {
    khy::Tilemap map(3, 3);
    map.set(1, 1, 1);
    // A lone tile with nothing around it -> 9; any tile -> 5 (never reached for the lone one).
    const std::vector<Rule> rules = { rule({ 0, 0, 0, 0, 1, 0, 0, 0, 0 }, 9), rule({ kAny, kAny, kAny, kAny, 1, kAny, kAny, kAny, kAny }, 5) };
    EXPECT_EQ(tileFor(map, 1, 1, rules), 9);
    EXPECT_EQ(tileFor(map, 0, 0, rules), 0); // empty with no rule for it keeps its own tile
}

TEST(AutoTile, PatternRowsStartAboveTheCell) {
    khy::Tilemap map(3, 3);
    map.set(1, 1, 1);
    map.set(1, 2, 1); // a tile above (y points up)
    // Row 0 of the pattern is y + 1: "a tile above, nothing below" -> 7.
    const std::vector<Rule> rules = { rule({ kAny, kNotEmpty, kAny, kAny, 1, kAny, kAny, kEmpty, kAny }, 7) };
    EXPECT_EQ(tileFor(map, 1, 1, rules), 7);
    EXPECT_EQ(tileFor(map, 1, 2, rules), 1); // its own north is outside the map (empty): not "a tile above"
}

TEST(AutoTile, RulesReadTheSourceNotTheResult) {
    khy::Tilemap source(4, 1);
    for (int x = 0; x < 4; ++x) source.set(x, 0, 1);
    khy::Tilemap out = source;
    // Left end of a run -> 2. Written into `out`, it must not make its neighbour look like a left end too.
    const std::vector<Rule> rules = { rule({ kAny, kAny, kAny, 0, 1, 1, kAny, kAny, kAny }, 2) };
    EXPECT_EQ(applyAll(source, out, rules), 1);
    EXPECT_EQ(out.at(0, 0), 2);
    EXPECT_EQ(out.at(1, 0), 1);
}

TEST(AutoTile, ARegionAlsoRefreshesItsNeighbours) {
    khy::Tilemap source(5, 1);
    source.set(2, 0, 1);
    khy::Tilemap out(5, 1);
    // Any tile next to a tile on its right -> 3.
    const std::vector<Rule> rules = { rule({ kAny, kAny, kAny, kAny, kAny, kNotEmpty, kAny, kAny, kAny }, 3) };
    EXPECT_EQ(apply(source, out, rules, Rect{ 2, 0, 1, 1 }), 2);
    EXPECT_EQ(out.at(2, 0), 1); // the painted cell, no rule for it: its own tile
    EXPECT_EQ(out.at(1, 0), 3); // the cell beside the painted one
    EXPECT_EQ(out.at(0, 0), 0); // two away: untouched
}

TEST(AutoTile, JsonRoundTripsAndRejectsBadText) {
    std::vector<Rule> rules = { rule({ 0, kNotEmpty, kAny, 1, 2, 3, 0, 0, 0 }, 11) };
    const std::string text = rulesToJson(rules);
    std::vector<Rule> back;
    std::string why;
    ASSERT_TRUE(rulesFromJson(text, back, &why)) << why;
    ASSERT_EQ(back.size(), 1u);
    EXPECT_EQ(back[0].pattern, rules[0].pattern);
    EXPECT_EQ(back[0].out, 11);
    EXPECT_FALSE(rulesFromJson("{\"rules\": [{\"pattern\": [1, 2], \"out\": 1}]}", back, &why));
    EXPECT_FALSE(why.empty());
    EXPECT_FALSE(rulesFromJson("nonsense", back, &why));
}
