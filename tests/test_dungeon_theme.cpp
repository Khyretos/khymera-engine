// Task 173: marker themes and the dungeon dressed from its graph (khy/DungeonTheme.h).
#include "khy/DungeonTheme.h"
#include "khy/Gen.h"
#include "khy/Kit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <deque>
#include <map>
#include <set>
#include <string>

using namespace khy;

namespace {

// Themes and kits from the source tree, whatever the runtime folder holds.
void useShipped() {
    static const bool once = [] {
        gen::theme::setFolders({ std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "themes" });
        kit::setFolders({ std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "kits" });
        return true;
    }();
    (void)once;
}

gen::Result make(const std::map<std::string, std::string>& given) {
    useShipped();
    const gen::Generator* g = gen::registry().find("dungeon");
    return gen::run(*g, given);
}

TEST(DungeonTheme, ThemeFilesResolveEveryPick) {
    useShipped();
    const auto names = gen::theme::available();
    ASSERT_GE(names.size(), 3u);
    for (const std::string& n : names) {
        gen::theme::Theme t;
        std::string why;
        ASSERT_TRUE(gen::theme::load(n, t, &why)) << n << ": " << why;
        for (const std::string& miss : gen::theme::unresolved(t)) ADD_FAILURE() << n << ": " << miss;
    }
}

TEST(DungeonTheme, BadThemeFilesSayWhatIsWrong) {
    useShipped();
    gen::theme::Theme t;
    std::string why;
    EXPECT_FALSE(gen::theme::parse("[]", t, &why));
    EXPECT_FALSE(gen::theme::parse(R"({"name":"x","entries":[{"marker":"nope","pick":{"role":"floor"}}]})", t, &why));
    EXPECT_NE(why.find("nope"), std::string::npos);
    EXPECT_FALSE(gen::theme::parse(R"({"name":"x","entries":[{"marker":"room-centre","pick":{"role":"zzz"}}]})", t, &why));
    EXPECT_NE(why.find("zzz"), std::string::npos);
    EXPECT_FALSE(gen::theme::parse(R"({"name":"x","entries":[{"marker":"room-centre"}]})", t, &why));
    EXPECT_TRUE(gen::theme::parse(R"({"name":"x","entries":[{"marker":"room-centre","pick":{"role":"floor"}}]})", t, &why)) << why;
    EXPECT_FALSE(gen::theme::load("../escape", t, &why));
    EXPECT_FALSE(gen::theme::load("no-such-theme", t, &why));
}

// A grid drawn as text: '#' rock, anything else open.
gen::Layout drawn(const std::vector<std::string>& rows) {
    gen::Layout l;
    l.width = static_cast<int>(rows[0].size());
    l.height = static_cast<int>(rows.size());
    l.rows = rows;
    return l;
}

TEST(DungeonTheme, CorridorTypesAtJunctionsAndCorners) {
    const gen::Layout l = drawn({
        "#########",
        "#,,,,,,,#", // y1: a corridor with a tee below x=3, a cross at x=5
        "###,#,###",
        "#,,,,,,,#",
        "###,###,#",
        "###,###,#",
        "#########",
    });
    std::map<std::pair<int, int>, gen::theme::CorridorCell> got;
    for (const auto& c : gen::theme::classify(l, [](int, int) { return false; })) got[std::make_pair(c.cell.x, c.cell.y)] = c;
    using K = gen::theme::Corridor;
    EXPECT_EQ(got.at({ 1, 1 }).kind, K::DeadEnd);
    EXPECT_EQ(got.at({ 1, 1 }).yaw, 0.0f); // opens east
    EXPECT_EQ(got.at({ 2, 1 }).kind, K::Straight);
    EXPECT_EQ(got.at({ 2, 1 }).yaw, 0.0f);
    EXPECT_EQ(got.at({ 3, 1 }).kind, K::Tee);
    EXPECT_EQ(got.at({ 3, 1 }).yaw, 0.0f); // closed side north
    EXPECT_EQ(got.at({ 5, 1 }).kind, K::Tee);
    EXPECT_EQ(got.at({ 5, 3 }).kind, K::Tee); // closed side south
    EXPECT_EQ(got.at({ 5, 3 }).yaw, 180.0f);
    EXPECT_EQ(got.at({ 3, 3 }).kind, K::Cross);
    EXPECT_EQ(got.at({ 3, 4 }).kind, K::Straight);
    EXPECT_EQ(got.at({ 3, 4 }).yaw, 90.0f);
    EXPECT_EQ(got.at({ 7, 3 }).kind, K::Corner); // west and south open
    EXPECT_EQ(got.at({ 7, 3 }).yaw, 90.0f);
    EXPECT_EQ(got.at({ 7, 1 }).kind, K::DeadEnd);
    EXPECT_EQ(got.at({ 7, 1 }).yaw, 180.0f); // opens west
    EXPECT_EQ(got.at({ 7, 5 }).kind, K::DeadEnd);
    EXPECT_EQ(got.at({ 7, 5 }).yaw, 270.0f); // opens north
    EXPECT_EQ(got.at({ 1, 3 }).kind, K::DeadEnd);
}

TEST(DungeonTheme, AllFourCornerTurns) {
    // each corner cell opens two neighbouring sides
    const gen::Layout l = drawn({
        "#####",
        "#,,,#", // (1,1) east+south, (3,1) west+south
        "#,#,#",
        "#,,,#", // (1,3) east+north, (3,3) west+north
        "#####",
    });
    std::map<std::pair<int, int>, float> yaw;
    for (const auto& c : gen::theme::classify(l, [](int, int) { return false; })) {
        if (c.kind == gen::theme::Corridor::Corner) yaw[std::make_pair(c.cell.x, c.cell.y)] = c.yaw;
    }
    ASSERT_EQ(yaw.size(), 4u);
    EXPECT_EQ(yaw.at({ 1, 1 }), 0.0f);
    EXPECT_EQ(yaw.at({ 3, 1 }), 90.0f);
    EXPECT_EQ(yaw.at({ 3, 3 }), 180.0f);
    EXPECT_EQ(yaw.at({ 1, 3 }), 270.0f);
}

TEST(DungeonTheme, RoomCellsAreNeverCorridorCells) {
    const gen::Result r = make({ { "seed", "5" }, { "mission", "grammar" }, { "rooms", "8" } });
    ASSERT_TRUE(r.ok) << r.error;
    const auto isRoom = gen::theme::roomTest(r.layout);
    int corridors = 0;
    for (const auto& c : gen::theme::classify(r.layout, isRoom)) {
        EXPECT_LT(r.layout.nodeAt(c.cell.x, c.cell.y), 0);
        ++corridors;
    }
    EXPECT_GT(corridors, 10);
}

std::map<std::string, std::string> themed(const std::string& dressing, int seed) {
    return { { "seed", std::to_string(seed) }, { "mission", "grammar" }, { "rooms", "9" }, { "dressing", dressing } };
}

bool themedPiece(const gen::Placement& p) { return p.rule.rfind("theme ", 0) == 0; }

TEST(DungeonTheme, TheSameSeedGivesTheSameLayoutAndAnotherThemeAnotherLook) {
    const gen::Result a = make(themed("crypt", 3)), b = make(themed("crypt", 3)), other = make(themed("mine", 3)), seed2 = make(themed("crypt", 4));
    ASSERT_TRUE(a.ok) << a.error;
    ASSERT_TRUE(other.ok) << other.error;
    EXPECT_EQ(gen::fingerprintHex(a.layout), gen::fingerprintHex(b.layout));
    EXPECT_EQ(gen::toJson(a.layout), gen::toJson(b.layout));
    EXPECT_NE(gen::fingerprintHex(a.layout), gen::fingerprintHex(other.layout)) << "another theme dresses it another way";
    EXPECT_EQ(a.layout.rows, other.layout.rows) << "but the rooms and corridors are the same";
    ASSERT_TRUE(seed2.ok);
    EXPECT_NE(a.layout.rows, seed2.layout.rows);
}

TEST(DungeonTheme, WithoutADressingNothingChanges) {
    const gen::Result plain = make({ { "seed", "3" }, { "mission", "grammar" }, { "rooms", "9" } });
    ASSERT_TRUE(plain.ok);
    for (const gen::Placement& p : plain.layout.placements) EXPECT_FALSE(themedPiece(p));
    for (const gen::Marker& m : plain.layout.markers) EXPECT_NE(m.kind.rfind("corridor-", 0), 0u);
}

// Every open cell reachable from the start, 4-neighbour.
std::set<std::pair<int, int>> reach(const gen::Layout& l) {
    std::set<std::pair<int, int>> seen;
    std::deque<std::pair<int, int>> q;
    q.push_back(std::make_pair(l.startCell.x, l.startCell.y));
    seen.insert(q.front());
    while (!q.empty()) {
        const std::pair<int, int> cur = q.front();
        q.pop_front();
        for (const auto& d : std::vector<std::pair<int, int>>{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) {
            const int nx = cur.first + d.first, ny = cur.second + d.second;
            if (l.at(nx, ny) != '#' && seen.insert(std::make_pair(nx, ny)).second) q.push_back(std::make_pair(nx, ny));
        }
    }
    return seen;
}

TEST(DungeonTheme, EveryGraphRoomIsPlacedAndReachable) {
    for (int seed = 1; seed <= 8; ++seed) {
        const gen::Result r = make(themed("crypt,mine,overgrown", seed));
        ASSERT_TRUE(r.ok) << seed << ": " << r.error;
        const gen::Layout& l = r.layout;
        EXPECT_EQ(static_cast<size_t>(l.stats.at("rooms")), l.nodes.size()) << "seed " << seed;
        EXPECT_GE(l.links.size() + 1, l.nodes.size());
        const auto seen = reach(l);
        for (size_t i = 0; i < l.nodes.size(); ++i) {
            const gen::Node& n = l.nodes[i];
            EXPECT_TRUE(seen.count(std::make_pair(n.cell.x + n.size.x / 2, n.cell.y + n.size.y / 2))) << "seed " << seed << " room " << i << " cannot be reached from the entrance";
        }
    }
}

TEST(DungeonTheme, EachThemeDressesItsRoomsAndKeepsTheWayOpen) {
    for (const char* name : { "crypt", "mine", "overgrown" }) {
        for (int seed = 1; seed <= 4; ++seed) {
            const gen::Result r = make(themed(name, seed));
            ASSERT_TRUE(r.ok) << name << " " << seed << ": " << r.error;
            const gen::Layout& l = r.layout;
            std::map<int, int> perRoom;
            std::set<std::pair<int, int>> used;
            for (const gen::Placement& p : l.placements) {
                if (!themedPiece(p)) continue;
                EXPECT_NE(p.rule.find(std::string("theme ") + name), std::string::npos);
                if (p.node >= 0) ++perRoom[p.node];
                used.insert(std::make_pair(p.cell.x, p.cell.y));
                if (p.node < 0) continue;
                for (const auto& d : std::vector<std::pair<int, int>>{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) {
                    const char g = l.at(p.cell.x + d.first, p.cell.y + d.second);
                    EXPECT_TRUE(g == '#' || g == '.') << name << " " << seed << ": a piece stands beside '" << g << "'";
                }
            }
            for (size_t i = 0; i < l.nodes.size(); ++i) EXPECT_GT(perRoom[static_cast<int>(i)], 0) << name << " seed " << seed << ": room " << i << " has nothing";
            EXPECT_GT(l.stats.at("theme-pieces"), static_cast<double>(l.nodes.size()));
            for (size_t i = 0; i < l.nodes.size(); ++i) {
                const gen::Node& n = l.nodes[i];
                std::set<std::pair<int, int>> free;
                for (int y = n.cell.y; y < n.cell.y + n.size.y; ++y)
                    for (int x = n.cell.x; x < n.cell.x + n.size.x; ++x)
                        if (l.at(x, y) != '#' && !used.count(std::make_pair(x, y))) free.insert(std::make_pair(x, y));
                if (free.empty()) continue;
                std::set<std::pair<int, int>> seen;
                seen.insert(*free.begin());
                std::deque<std::pair<int, int>> q;
                q.push_back(*free.begin());
                while (!q.empty()) {
                    const std::pair<int, int> cur = q.front();
                    q.pop_front();
                    for (const auto& d : std::vector<std::pair<int, int>>{ { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } }) {
                        const std::pair<int, int> c(cur.first + d.first, cur.second + d.second);
                        if (free.count(c) && seen.insert(c).second) q.push_back(c);
                    }
                }
                EXPECT_EQ(seen.size(), free.size()) << name << " seed " << seed << ": props cut room " << i << " in two";
            }
        }
    }
}

TEST(DungeonTheme, SeveralThemesMakeAThemeGraphFromEntranceToBoss) {
    const gen::Result r = make(themed("crypt,mine,overgrown", 5));
    ASSERT_TRUE(r.ok) << r.error;
    const gen::Layout& l = r.layout;
    const std::vector<int> t = gen::theme::assign(l, 3);
    ASSERT_EQ(t.size(), l.nodes.size());
    int entrance = -1, boss = -1;
    for (size_t i = 0; i < l.nodes.size(); ++i) {
        if (l.nodes[i].kind == "entrance") entrance = static_cast<int>(i);
        if (l.nodes[i].kind == "boss") boss = static_cast<int>(i);
    }
    ASSERT_GE(entrance, 0);
    ASSERT_GE(boss, 0);
    EXPECT_EQ(t[static_cast<size_t>(entrance)], 0);
    EXPECT_EQ(t[static_cast<size_t>(boss)], 2);
    const char* names[] = { "crypt", "mine", "overgrown" };
    std::set<int> used;
    for (const gen::Placement& p : l.placements) {
        if (!themedPiece(p) || p.node < 0) continue;
        EXPECT_NE(p.rule.find(std::string("theme ") + names[t[static_cast<size_t>(p.node)]]), std::string::npos) << p.rule;
        used.insert(t[static_cast<size_t>(p.node)]);
    }
    EXPECT_EQ(used.size(), 3u) << "all three themes show";
}

TEST(DungeonTheme, CorridorMarkersSitOnTheRightCellTypes) {
    std::map<std::string, int> seen;
    double corners = 0.0, straights = 0.0;
    for (int seed = 1; seed <= 6; ++seed) {
        const gen::Result r = make(themed("crypt", seed));
        ASSERT_TRUE(r.ok) << r.error;
        const gen::Layout& l = r.layout;
        corners += l.stats.at("corridor-corners");
        straights += l.stats.at("corridor-straights");
        std::map<std::pair<int, int>, gen::theme::Corridor> kinds;
        for (const auto& c : gen::theme::classify(l, gen::theme::roomTest(l))) kinds[std::make_pair(c.cell.x, c.cell.y)] = c.kind;
        for (const gen::Placement& p : l.placements) {
            if (!themedPiece(p)) continue;
            for (gen::theme::Corridor k : { gen::theme::Corridor::DeadEnd, gen::theme::Corridor::Straight, gen::theme::Corridor::Corner, gen::theme::Corridor::Tee, gen::theme::Corridor::Cross }) {
                const std::string marker = std::string("a ") + gen::theme::corridorMarker(k) + " marker";
                if (p.rule.find(marker) == std::string::npos) continue;
                ++seen[marker];
                const auto it = kinds.find(std::make_pair(p.cell.x, p.cell.y));
                ASSERT_TRUE(it != kinds.end());
                EXPECT_EQ(it->second, k) << marker;
            }
        }
    }
    EXPECT_GT(corners, 0.0) << "the dungeons have corners";
    EXPECT_GT(straights, 0.0);
    EXPECT_GT(seen["a corridor-corner marker"], 0) << "and the theme puts its corner piece on them";
}

TEST(DungeonTheme, ABadThemeNameFailsTheRunWithAReason) {
    const gen::Result r = make(themed("no-such-theme", 1));
    EXPECT_FALSE(r.ok);
    EXPECT_NE(r.error.find("no-such-theme"), std::string::npos) << r.error;
}

TEST(DungeonTheme, TheWfcDungeonDressesToo) {
    useShipped();
    const gen::Result r = gen::run(*gen::registry().find("wfc"), std::map<std::string, std::string>{ { "dressing", "crypt" } });
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_GT(r.layout.stats.at("theme-pieces"), 0.0);
    EXPECT_GT(r.layout.stats.at("corridor-straights"), 0.0);
}

// A headless still of one dungeon per theme (and the theme graph): the picture is made, and written when
// KHY_STILLS_DIR names a folder.
TEST(DungeonTheme, AStillOfOneDungeonPerTheme) {
    const char* dir = std::getenv("KHY_STILLS_DIR");
    for (const std::string name : { "crypt", "mine", "overgrown", "crypt,mine,overgrown" }) {
        const gen::Result r = make(themed(name, 7));
        ASSERT_TRUE(r.ok) << name << ": " << r.error;
        const size_t count = static_cast<size_t>(std::count(name.begin(), name.end(), ',') + 1);
        const gen::theme::Still s = gen::theme::renderStill(r.layout, 10, count);
        EXPECT_EQ(s.width, r.layout.width * 10);
        EXPECT_EQ(s.height, r.layout.height * 10);
        std::set<uint32_t> colours;
        for (size_t i = 0; i + 3 < s.rgba.size(); i += 4) colours.insert(static_cast<uint32_t>(s.rgba[i]) | (static_cast<uint32_t>(s.rgba[i + 1]) << 8) | (static_cast<uint32_t>(s.rgba[i + 2]) << 16));
        EXPECT_GT(colours.size(), 8u) << name << ": the still is not a plan";
        if (dir && *dir) {
            std::string file = name;
            std::replace(file.begin(), file.end(), ',', '-');
            file = std::string(dir) + "/dungeon_" + file + ".png";
            EXPECT_TRUE(gen::theme::writeStill(s, file)) << file;
        }
    }
}

} // namespace
