// Task 210: the dungeon rule book round 2 (khy/DungeonRules.h), hearing (khy/Hearing.h) and doors
// (khy/Door.h).
#include "khy/Door.h"
#include "khy/DungeonRules.h"
#include "khy/Gen.h"
#include "khy/Hearing.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <string>

using namespace khy;

namespace {

gen::Result make(const std::map<std::string, std::string>& given) {
    const gen::Generator* g = gen::registry().find("dungeon");
    return gen::run(*g, given);
}

double stat(const gen::Layout& l, const char* k) {
    auto it = l.stats.find(k);
    return it == l.stats.end() ? 0.0 : it->second;
}

bool allRulesPass(const gen::Layout& l, std::string* why = nullptr) {
    const dep::Graph g = gen::rules::depGraph(l);
    const dep::Report r = dep::check(g);
    if (!r.ok) {
        if (why) *why = r.text(g);
        return false;
    }
    for (const gen::rules::Finding& f : gen::rules::checkRules(l, g, r))
        if (!f.ok) {
            if (why) *why = f.rule + ": " + f.why;
            return false;
        }
    return true;
}

int countGlyph(const gen::Layout& l, char c) {
    int n = 0;
    for (const std::string& r : l.rows) n += static_cast<int>(std::count(r.begin(), r.end(), c));
    return n;
}

} // namespace

TEST(DungeonRules, TiersAreData) {
    ASSERT_EQ(gen::rules::tiers().size(), 4u);
    const gen::rules::Tier* easy = gen::rules::findTier("easy");
    ASSERT_NE(easy, nullptr);
    EXPECT_EQ(easy->roomsMin, 3);
    EXPECT_EQ(easy->roomsMax, 5);
    EXPECT_EQ(easy->sections.back(), "boss");
    EXPECT_EQ(gen::rules::findTier("medium")->roomsMax, 8);
    EXPECT_EQ(gen::rules::findTier("hard")->roomsMax, 12);
    EXPECT_EQ(gen::rules::findTier("epic")->roomsMax, 20);
    EXPECT_EQ(gen::rules::findTier("wizard"), nullptr);
    // Kees: 5 rooms for 4 players is dull, about 10 is right.
    EXPECT_EQ(gen::rules::roomsFor(*easy, 1), 5);
    EXPECT_EQ(gen::rules::roomsFor(*easy, 4), 10);
    EXPECT_GT(gen::rules::enemiesFor(*easy, 4), gen::rules::enemiesFor(*easy, 1));
}

TEST(DungeonRules, EverySeedOfEveryTierPassesEveryLayer) {
    for (const char* tier : { "easy", "medium", "hard", "epic" }) {
        const gen::rules::Tier* t = gen::rules::findTier(tier);
        for (int seed = 1; seed <= 12; ++seed) {
            const gen::Result r = make({ { "seed", std::to_string(seed) }, { "tier", tier } });
            ASSERT_TRUE(r.ok) << tier << " seed " << seed << ": " << r.error;
            std::string why;
            EXPECT_TRUE(allRulesPass(r.layout, &why)) << tier << " seed " << seed << ": " << why;
            const int rooms = static_cast<int>(r.layout.nodes.size());
            EXPECT_GE(rooms, t->roomsMin) << tier << " seed " << seed;
            EXPECT_LE(rooms, t->roomsMax) << tier << " seed " << seed;
            EXPECT_NE(r.layout.rulesReport.find("dep (task 211): ok"), std::string::npos) << r.layout.rulesReport;
        }
    }
}

TEST(DungeonRules, MorePlayersMoreRoomsAndEnemies) {
    const gen::Result one = make({ { "seed", "5" }, { "tier", "easy" } });
    const gen::Result four = make({ { "seed", "5" }, { "tier", "easy" }, { "players", "4" } });
    ASSERT_TRUE(one.ok && four.ok);
    EXPECT_GE(four.layout.nodes.size(), one.layout.nodes.size() * 3 / 2);
    EXPECT_GT(stat(four.layout, "enemies"), stat(one.layout, "enemies"));
    // Co-op is a bonus: the plates are there with friends, and the dungeon is still finished alone.
    EXPECT_GT(four.layout.count("coop-plate"), 0u);
    dep::Graph alone = gen::rules::depGraph(four.layout, 1);
    EXPECT_TRUE(dep::check(alone).ok);
}

TEST(DungeonRules, SectionsAreRoomsYouMustClear) {
    const gen::Result r = make({ { "seed", "3" }, { "tier", "hard" } });
    ASSERT_TRUE(r.ok);
    const gen::Layout& l = r.layout;
    EXPECT_GE(stat(l, "sections-required"), 3.0);
    EXPECT_GT(countGlyph(l, '!'), 0); // bars
    const dep::Graph g = gen::rules::depGraph(l);
    const dep::Report rep = dep::check(g);
    int required = 0;
    for (size_t i = 0; i < g.size(); ++i) {
        const dep::Node& n = g.node(static_cast<int>(i));
        if ((n.kind == dep::NodeKind::Slay || n.kind == dep::NodeKind::Puzzle) && n.id != "boss" && rep.required[i]) ++required;
    }
    EXPECT_GE(required, 3);
}

TEST(DungeonRules, ForksMeetAgainAndBothHalvesOpenTheBoss) {
    const gen::Result r = make({ { "seed", "8" }, { "tier", "medium" } });
    ASSERT_TRUE(r.ok);
    const gen::Layout& l = r.layout;
    EXPECT_EQ(stat(l, "forks"), 1.0);
    EXPECT_EQ(l.count("seal-half"), 2u);
    EXPECT_GT(countGlyph(l, '&'), 0);
    const dep::Graph g = gen::rules::depGraph(l);
    const dep::Report rep = dep::check(g);
    ASSERT_TRUE(rep.ok) << rep.text(g);
    // Each half is needed: without it, no end.
    for (const char* h : { "half1", "half2" }) {
        const int i = g.find(h);
        ASSERT_GE(i, 0) << h;
        EXPECT_TRUE(rep.required[static_cast<size_t>(i)]) << h;
    }
}

TEST(DungeonRules, NoBareDeadEnds) {
    for (int seed = 1; seed <= 20; ++seed) {
        const gen::Result r = make({ { "seed", std::to_string(seed) }, { "tier", "hard" } });
        ASSERT_TRUE(r.ok);
        const dep::Graph g = gen::rules::depGraph(r.layout);
        const auto own = gen::rules::checkRules(r.layout, g, dep::check(g));
        EXPECT_TRUE(own[0].ok) << "seed " << seed << ": " << own[0].why;
    }
    // Take every reward out of a dungeon that had dead ends: the rule names one.
    for (int seed = 1; seed <= 40; ++seed) {
        gen::Result r = make({ { "seed", std::to_string(seed) }, { "tier", "hard" } });
        if (stat(r.layout, "rewards") + stat(r.layout, "hidden-walls") < 1.0) continue;
        for (std::string& row : r.layout.rows)
            for (char& c : row)
                if (c == 'C' || c == 'g') c = '.';
                else if (c == '$') c = '#';
        const dep::Graph g = gen::rules::depGraph(r.layout);
        const auto own = gen::rules::checkRules(r.layout, g, dep::check(g));
        EXPECT_FALSE(own[0].ok) << "seed " << seed;
        EXPECT_NE(own[0].why.find("nothing in them"), std::string::npos);
        return;
    }
    FAIL() << "no seed with a dead end";
}

TEST(DungeonRules, AKeyTakenAwayIsCaught) {
    gen::Result r = make({ { "seed", "4" }, { "tier", "easy" } });
    ASSERT_TRUE(r.ok);
    ASSERT_GT(countGlyph(r.layout, 'K'), 0);
    ASSERT_TRUE(allRulesPass(r.layout));
    for (std::string& row : r.layout.rows) std::replace(row.begin(), row.end(), 'K', '.');
    std::string why;
    EXPECT_FALSE(allRulesPass(r.layout, &why));
    EXPECT_NE(why.find("NOT OK"), std::string::npos) << why;
}

TEST(DungeonRules, FortressGoesUpAndDown) {
    const gen::Result r = make({ { "seed", "42" }, { "tier", "hard" }, { "style", "fortress" } });
    ASSERT_TRUE(r.ok) << r.error;
    const gen::Layout& l = r.layout;
    EXPECT_GE(stat(l, "floors"), 2.0);
    EXPECT_GT(l.count("stairs"), 0u);
    std::set<int> heights;
    for (const gen::Placement& p : l.placements)
        if (p.asset == "SM_Env_Tiles_01") heights.insert(static_cast<int>(std::lround(p.pos.y * 10.0f)));
    EXPECT_GE(heights.size(), 2u);
    EXPECT_TRUE(allRulesPass(l));
    // A cave stays flat.
    const gen::Result cave = make({ { "seed", "42" }, { "tier", "hard" } });
    EXPECT_EQ(cave.layout.count("stairs"), 0u);
}

TEST(DungeonRules, TreasureEndAndSectionsByName) {
    const gen::Result r = make({ { "seed", "6" }, { "sections", "key,torches,lure,treasure" } });
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_EQ(r.layout.count("boss"), 0u);
    EXPECT_EQ(r.layout.count("treasure") >= 1, true);
    const dep::Graph g = gen::rules::depGraph(r.layout);
    EXPECT_GE(g.find("treasure"), 0);
    EXPECT_TRUE(dep::check(g).ok);
    EXPECT_GE(r.layout.count("puzzle-torch"), 2u);
}

TEST(DungeonRules, PlainDungeonStaysAsBefore) {
    // tier custom, no sections: the task 170/195 dungeon (no bars, no seal, no dep stage report).
    const gen::Result r = make({ { "seed", "3" } });
    ASSERT_TRUE(r.ok);
    EXPECT_EQ(countGlyph(r.layout, '!'), 0);
    EXPECT_EQ(countGlyph(r.layout, '&'), 0);
    EXPECT_EQ(r.layout.rulesReport.find("dep (task 211)"), std::string::npos);
}

TEST(DungeonRules, MarkersAreInMetres) {
    // Task 210 fix: markers made before dress (doorways, the rule book's keys) used a 1 m cell.
    const gen::Result r = make({ { "seed", "3" } });
    ASSERT_TRUE(r.ok);
    float far = 0.0f;
    for (const gen::Marker& m : r.layout.markers)
        if (m.kind == "door" || m.kind == "key") far = std::max(far, std::abs(m.pos.x));
    EXPECT_GT(far, r.layout.cell * 2.0f);
    for (const gen::Marker& m : r.layout.markers) {
        if (m.kind != "door") continue;
        const int x = static_cast<int>(std::floor(m.pos.x / r.layout.cell + static_cast<float>(r.layout.width) * 0.5f));
        const int y = static_cast<int>(std::floor(m.pos.z / r.layout.cell + static_cast<float>(r.layout.height) * 0.5f));
        EXPECT_NE(r.layout.at(x, y), '#') << "a door marker in the rock at " << x << ", " << y;
    }
}

TEST(DungeonRules, TheLegendNamesTheRuleBooksLetters) {
    // Task 210 fix: the dress stage set the legend afresh and dropped the rule book's letters (! & w h ...).
    const gen::Result r = make({ { "seed", "42" }, { "tier", "hard" } });
    ASSERT_TRUE(r.ok);
    EXPECT_NE(r.layout.legend.find("! bars"), std::string::npos) << r.layout.legend;
    EXPECT_NE(r.layout.legend.find("# rock"), std::string::npos) << r.layout.legend;
}

TEST(DungeonRules, SameSeedSameDungeon) {
    const std::map<std::string, std::string> p{ { "seed", "11" }, { "tier", "epic" }, { "players", "3" }, { "style", "fortress" } };
    EXPECT_EQ(gen::fingerprint(make(p).layout), gen::fingerprint(make(p).layout));
}

// ---------------------------------------------------------------- hearing

namespace {

// Two rooms side by side joined by one doorway at x = 0: room A x -10..0, room B x 0..10.
hearing::World twoRooms(hearing::PortalState door) {
    hearing::World w;
    w.addZone({ glm::vec3(-10, 0, -5), glm::vec3(0, 4, 5), "A" });
    w.addZone({ glm::vec3(0, 0, -5), glm::vec3(10, 4, 5), "B" });
    hearing::Portal p;
    p.a = 0;
    p.b = 1;
    p.pos = glm::vec3(0, 0, 0);
    p.state = door;
    w.addPortal(p);
    return w;
}

} // namespace

TEST(Hearing, OnlyThroughOpenWays) {
    hearing::Listener guard;
    guard.id = 1;
    guard.pos = glm::vec3(6, 0, 0);
    guard.threshold = hearing::Listener::thresholdFor(25.0f);
    // A loud thing (a crate smashed, 85 dB) in room A, 8 m from the door.
    const glm::vec3 at(-8, 0, 0);
    const auto open = twoRooms(hearing::PortalState::Open).noise(at, 85.0f, { guard });
    ASSERT_EQ(open.size(), 1u);
    EXPECT_NEAR(open[0].from.x, 0.0f, 1e-4f); // heard from the doorway, not through the wall
    EXPECT_EQ(open[0].portals, 1);
    EXPECT_TRUE(twoRooms(hearing::PortalState::Closed).noise(at, 85.0f, { guard }).empty());
    EXPECT_TRUE(twoRooms(hearing::PortalState::Sealed).noise(at, 120.0f, { guard }).empty());
    // A window lets most of it through.
    EXPECT_EQ(twoRooms(hearing::PortalState::Window).noise(at, 85.0f, { guard }).size(), 1u);
    // A door bashed in (105 dB) right at the closed door: heard inside.
    EXPECT_EQ(twoRooms(hearing::PortalState::Closed).noise(glm::vec3(-0.3f, 0, 0), 105.0f, { guard }).size(), 1u);
    // A footstep (45 dB) in the same room 15 m away: not heard; 2 m away: heard.
    hearing::World w = twoRooms(hearing::PortalState::Open);
    guard.pos = glm::vec3(9, 0, 4);
    EXPECT_TRUE(w.noise(glm::vec3(-6, 0, 0), 45.0f, { guard }).empty());
    EXPECT_EQ(w.noise(glm::vec3(8, 0, 3), 45.0f, { guard }).size(), 1u);
}

TEST(Hearing, TheSoundEnginesRaysAddTheStraightWay) {
    hearing::World w = twoRooms(hearing::PortalState::Closed);
    hearing::Listener l;
    l.id = 2;
    l.pos = glm::vec3(4, 0, 0);
    l.threshold = 30.0f;
    EXPECT_TRUE(w.noise(glm::vec3(-4, 0, 0), 70.0f, { l }).empty());
    // A thin wall that lets a third through (-9.5 dB): heard, straight.
    const auto heard = w.noise(glm::vec3(-4, 0, 0), 70.0f, { l }, [](const glm::vec3&, const glm::vec3&) { return 0.33f; });
    ASSERT_EQ(heard.size(), 1u);
    EXPECT_TRUE(heard[0].direct);
}

TEST(Hearing, GridZonesAndPortals) {
    // Two rooms and a corridor with a door ('1', closed) and a doorway ('+', open).
    const std::vector<std::string> rows = {
        "###########",
        "#...#######",
        "#...+,,,1.#",
        "#...#####.#",
        "###########",
    };
    hearing::World w = hearing::World::fromGrid(rows, 4.0f, [](char g, hearing::PortalState& s) {
        if (g == '+') { s = hearing::PortalState::Open; return true; }
        if (g == '1') { s = hearing::PortalState::Closed; return true; }
        return false;
    });
    EXPECT_EQ(w.zones().size(), 3u);
    EXPECT_EQ(w.portals().size(), 2u);
    hearing::Listener l;
    l.id = 3;
    l.pos = w.cellPos(9, 3);
    l.threshold = hearing::Listener::thresholdFor(20.0f);
    const glm::vec3 inRoom = w.cellPos(2, 2);
    EXPECT_TRUE(w.noise(inRoom, 80.0f, { l }).empty()); // the door is shut
    w.setState(1, hearing::PortalState::Open);
    EXPECT_EQ(w.noise(inRoom, 80.0f, { l }).size(), 1u);
}

TEST(Hearing, AlertRisesAndFades) {
    hearing::Alert a;
    hearing::Heard h;
    h.over = 3.0f;
    h.from = glm::vec3(1, 0, 2);
    EXPECT_EQ(hearing::update(a, &h, 0.1f), hearing::Alert::State::Calm);
    hearing::update(a, &h, 0.1f);
    EXPECT_EQ(hearing::update(a, &h, 0.1f), hearing::Alert::State::Curious);
    h.over = 40.0f; // a bash
    EXPECT_EQ(hearing::update(a, &h, 0.1f), hearing::Alert::State::Alerted);
    EXPECT_EQ(a.lastHeard, glm::vec3(1, 0, 2));
    for (int i = 0; i < 600; ++i) hearing::update(a, nullptr, 0.05f);
    EXPECT_EQ(a.state, hearing::Alert::State::Calm);
}

// ---------------------------------------------------------------- doors

namespace {

door::Door aDoor(door::Lock lock) {
    door::Door d;
    d.hinge = glm::vec3(-0.6f, 0, 0); // across x, pushes towards +z
    d.yaw = 0.0f;
    d.width = 1.2f;
    d.lock = lock;
    d.level = 1;
    return d;
}

door::Input at(const glm::vec3& p, float stick, bool hold = true) {
    door::Input in;
    in.player = p;
    in.stick = stick;
    in.hold = hold;
    return in;
}

} // namespace

TEST(Door, PushFromOneSidePullFromTheOther) {
    door::Door d = aDoor(door::Lock::None);
    const glm::vec3 front(0.3f, 0, -0.8f), back(0.3f, 0, 0.8f);
    EXPECT_TRUE(door::onPushSide(d, front));
    EXPECT_FALSE(door::onPushSide(d, back));
    // Not held: nothing moves, the hand stays.
    door::Feedback f = door::step(d, at(front, 1.0f, false), 0.1f);
    EXPECT_FALSE(f.reach);
    EXPECT_EQ(d.angle, 0.0f);
    // Held and pushed: it swings away; the hand is on the handle.
    f = door::step(d, at(front, 1.0f), 1.0f / 60.0f);
    EXPECT_TRUE(f.reach);
    EXPECT_LT(glm::length(f.hand - door::handleAt(d)), 0.1f);
    for (int i = 0; i < 60; ++i) f = door::step(d, at(front, 1.0f), 1.0f / 60.0f);
    EXPECT_GT(d.angle, 60.0f);
    EXPECT_TRUE(f.passable);
    // From the other side, pushing does nothing; pulling opens it.
    door::Door e = aDoor(door::Lock::None);
    for (int i = 0; i < 60; ++i) door::step(e, at(back, 1.0f), 1.0f / 60.0f);
    EXPECT_EQ(e.angle, 0.0f);
    for (int i = 0; i < 60; ++i) door::step(e, at(back, -1.0f), 1.0f / 60.0f);
    EXPECT_GT(e.angle, 60.0f);
    // Too far: no reach.
    door::Door far = aDoor(door::Lock::None);
    EXPECT_FALSE(door::step(far, at(glm::vec3(0, 0, -4), 1.0f), 0.1f).reach);
}

TEST(Door, ALockedDoorBudgesAndSaysSo) {
    door::Door d = aDoor(door::Lock::Key);
    std::string said;
    bool budged = false;
    for (int i = 0; i < 60; ++i) {
        const door::Feedback f = door::step(d, at(glm::vec3(0.3f, 0, -0.8f), 1.0f), 1.0f / 60.0f);
        budged = budged || f.budge;
        if (!f.say.empty()) said = f.say;
        EXPECT_FALSE(f.passable);
    }
    EXPECT_TRUE(budged);
    EXPECT_EQ(said, door::lockedText());
    EXPECT_LT(std::abs(d.angle), 3.0f);
    // With the key it opens.
    door::Input in = at(glm::vec3(0.3f, 0, -0.8f), 1.0f);
    in.keys = { 1 };
    door::Feedback f = door::step(d, in, 1.0f / 60.0f);
    EXPECT_TRUE(f.unlockedNow);
    for (int i = 0; i < 60; ++i) f = door::step(d, in, 1.0f / 60.0f);
    EXPECT_TRUE(f.passable);
    // Running into a locked door doesn't open it.
    door::Door l = aDoor(door::Lock::Key);
    door::Input run = at(glm::vec3(0, 0, -0.5f), 0.0f, false);
    run.velocity = glm::vec3(0, 0, 5.0f);
    EXPECT_FALSE(door::step(l, run, 1.0f / 60.0f).bashed);
}

TEST(Door, ARustyDoorIsBashedOpenLoudly) {
    door::Door d = aDoor(door::Lock::Rusty);
    std::string said;
    for (int i = 0; i < 60; ++i) {
        const door::Feedback f = door::step(d, at(glm::vec3(0.3f, 0, -0.8f), 1.0f), 1.0f / 60.0f);
        if (!f.say.empty()) said = f.say;
    }
    EXPECT_EQ(said, door::rustyText());
    // Walking into it (1.5 m/s) doesn't; the starter player's run (about 3.6 m/s) does.
    door::Input walk = at(glm::vec3(0.1f, 0, -0.6f), 0.0f, false);
    walk.velocity = glm::vec3(0, 0, 1.5f);
    EXPECT_FALSE(door::step(d, walk, 1.0f / 60.0f).bashed);
    door::Input run = at(glm::vec3(0.1f, 0, -0.6f), 0.0f, false);
    run.velocity = glm::vec3(0, 0, 3.5f);
    const door::Feedback f = door::step(d, run, 1.0f / 60.0f);
    EXPECT_TRUE(f.bashed);
    EXPECT_GE(f.noise, 100.0f);
    EXPECT_TRUE(d.broken);
    EXPECT_TRUE(f.passable);
    // From the pull side, running doesn't burst it (it opens towards you).
    door::Door e = aDoor(door::Lock::Rusty);
    door::Input back = at(glm::vec3(0.1f, 0, 0.6f), 0.0f, false);
    back.velocity = glm::vec3(0, 0, -5.0f);
    EXPECT_FALSE(door::step(e, back, 1.0f / 60.0f).bashed);
}

TEST(Door, ABarredDoorOpensOnlyFromInside) {
    door::Door d = aDoor(door::Lock::Barred);
    std::string said;
    for (int i = 0; i < 60; ++i) {
        const door::Feedback f = door::step(d, at(glm::vec3(0.3f, 0, -0.8f), 1.0f), 1.0f / 60.0f);
        if (!f.say.empty()) said = f.say;
    }
    EXPECT_EQ(said, door::barredText());
    door::Input inside = at(glm::vec3(0.3f, 0, 0.8f), -1.0f);
    inside.fromOtherSide = true;
    for (int i = 0; i < 60; ++i) door::step(d, inside, 1.0f / 60.0f);
    EXPECT_GT(d.angle, 60.0f);
}

TEST(DungeonRules, LuaDoorsAndHearing) {
    ScriptVM vm;
    hearing::bindLua(vm, {});
    ASSERT_TRUE(vm.runString(R"(
      local d = door.add { hinge = Vec(-0.6, 0, 0), yaw = 0, lock = "key", level = 1 }
      local said = ""
      for _ = 1, 60 do
        local f = door.step(d, { hold = true, stick = 1, player = Vec(0.3, 0, -0.8) }, 1 / 60)
        if f.say ~= "" then said = f.say end
      end
      locked = said
      for _ = 1, 60 do door.step(d, { hold = true, stick = 1, player = Vec(0.3, 0, -0.8), keys = { 1 } }, 1 / 60) end
      opened = tostring(door.get(d).passable)
      bad = tostring(pcall(door.add, { lock = "glue" }))
      local zones, portals = hearing.grid({ "#########", "#...1...#", "#########" }, 4)
      counts = zones .. "/" .. portals
      hearing.listen(7, Vec(8, 0, 0), { radius = 20 })
      shut = tostring(#hearing.noise(Vec(-8, 0, 0), 80))
      bash = tostring(#hearing.noise(Vec(0, 0, 0), 105))
      hearing.set(Vec(0, 0, 0), "open")
      local h = hearing.noise(Vec(-8, 0, 0), 80)
      heard = tostring(#h)
      local state = hearing.alert(7, h[1], 0.1)
      alert = state
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    };
    EXPECT_EQ(str("locked"), door::lockedText());
    EXPECT_EQ(str("opened"), "true");
    EXPECT_EQ(str("bad"), "false");
    EXPECT_EQ(str("counts"), "2/1");
    EXPECT_EQ(str("shut"), "0");
    EXPECT_EQ(str("bash"), "1");
    EXPECT_EQ(str("heard"), "1");
    EXPECT_NE(str("alert"), "");
}

// Task 213c: the mission grammar shapes the dungeon (mission=grammar): its rooms and doors, a closed boss room.
TEST(DungeonRules, TheMissionGrammarShapesTheRoomsAndDoors) {
    for (const char* tier : {"easy", "medium", "hard"}) {
        for (int seed = 1; seed <= 6; ++seed) {
            const gen::Result r = make({ {"tier", tier}, {"mission", "grammar"}, {"seed", std::to_string(seed)} });
            ASSERT_TRUE(r.ok) << tier << " seed " << seed << ": " << r.error;
            const gen::Layout& l = r.layout;
            EXPECT_GT(stat(l, "mission-steps"), 0) << tier;
            // The boss room has one door and no loop touches it.
            int boss = -1;
            for (size_t i = 0; i < l.nodes.size(); ++i) if (l.nodes[i].kind == "boss") boss = static_cast<int>(i);
            ASSERT_GE(boss, 0);
            int doors = 0;
            for (const gen::Link& k : l.links) {
                if (k.a == boss || k.b == boss) {
                    ++doors;
                    EXPECT_FALSE(k.loop);
                }
            }
            EXPECT_EQ(doors, 1) << tier << " seed " << seed;
            std::string why;
            EXPECT_TRUE(allRulesPass(l, &why)) << tier << " seed " << seed << ": " << why;
        }
    }
    // Without the parameter nothing changes.
    EXPECT_EQ(stat(make({ {"tier", "easy"}, {"seed", "3"} }).layout, "mission-steps"), 0);
}

// Task 172c: the harder tiers fork (rooms with three ways or more) and loop back: the PC's two hard dungeons were a line.
TEST(DungeonRules, HardAndEpicMissionsForkAndLoop) {
    int spaces = 0, forks = 0, loops = 0;
    for (const char* tier : {"hard", "epic"}) {
        for (int seed = 1; seed <= 10; ++seed) {
            const gen::Result r = make({ {"tier", tier}, {"mission", "grammar"}, {"seed", std::to_string(seed)} });
            ASSERT_TRUE(r.ok) << tier << " seed " << seed << ": " << r.error;
            ++spaces;
            std::vector<int> degree(r.layout.nodes.size(), 0);
            for (const gen::Link& k : r.layout.links) {
                ++degree[static_cast<size_t>(k.a)];
                ++degree[static_cast<size_t>(k.b)];
                loops += k.loop ? 1 : 0;
            }
            for (const int d : degree) forks += d >= 3 ? 1 : 0;
        }
    }
    std::printf("[ forks ] hard and epic dungeons: %.1f forks and %.1f loops each\n", static_cast<double>(forks) / spaces, static_cast<double>(loops) / spaces);
    EXPECT_GE(forks, 4 * spaces) << "rooms with three ways or more";
    EXPECT_GE(loops, spaces / 2) << "loops back";
}

// Task 172c (PC, ./khy gen dungeon --tier hard --mission grammar, seeds 7 and 42): the side rooms were on the map but the
// stats said "forks 0": the counter only knew the rule book's sections. A mission's side rooms count as forks now.
TEST(DungeonRules, AHardGrammarDungeonCountsItsSideRoomsAsForks) {
    for (const int seed : { 7, 42 }) {
        const gen::Result r = make({ {"tier", "hard"}, {"mission", "grammar"}, {"seed", std::to_string(seed)} });
        ASSERT_TRUE(r.ok) << "seed " << seed << ": " << r.error;
        EXPECT_GE(stat(r.layout, "side-rooms"), 1) << "seed " << seed;
        EXPECT_GE(stat(r.layout, "forks"), stat(r.layout, "side-rooms")) << "seed " << seed;
    }
}

// Task 172: one-way doors reach the layout as links that keep their direction, and the linearity is reported.
TEST(DungeonRules, TheMissionsOneWayDoorsAndLinearityReachTheLayout) {
    int oneWays = 0;
    for (const char* tier : {"hard", "epic"}) {
        for (int seed = 1; seed <= 12; ++seed) {
            const gen::Result r = make({ {"tier", tier}, {"mission", "grammar"}, {"oneWays", "1"}, {"loops", "1"}, {"seed", std::to_string(seed)} });
            ASSERT_TRUE(r.ok) << tier << " seed " << seed << ": " << r.error;
            const double lin = stat(r.layout, "linearity");
            EXPECT_GT(lin, 0.0);
            EXPECT_LE(lin, 1.0);
            int counted = 0;
            for (const gen::Link& k : r.layout.links) counted += k.oneWay ? 1 : 0;
            EXPECT_EQ(counted, static_cast<int>(stat(r.layout, "oneWayDoors")));
            oneWays += counted;
            std::string why;
            EXPECT_TRUE(allRulesPass(r.layout, &why)) << tier << " seed " << seed << ": " << why;
        }
    }
    EXPECT_GT(oneWays, 0);
}

// Task 213c, the rest: the mission's own locks, keys and challenges drive the layout.
TEST(DungeonRules, TheMissionsKeysLocksAndChallengesBecomeTheLayouts) {
    int locksSeen = 0, keysSeen = 0, slaySeen = 0;
    for (int seed = 1; seed <= 12; ++seed) {
        // Hard for one player, and epic for three (more rooms than the nine key levels: the long corridors).
        const bool epic = seed > 8;
        const gen::Result r = make({ {"tier", epic ? "epic" : "hard"}, {"players", epic ? "3" : "1"}, {"mission", "grammar"}, {"seed", std::to_string(seed)} });
        ASSERT_TRUE(r.ok) << "seed " << seed << ": " << r.error;
        const gen::Layout& l = r.layout;
        const int missionLocks = static_cast<int>(stat(l, "mission-locks"));
        int doors = 0, keys = 0, linkLocks = 0;
        for (const gen::Marker& m : l.markers) {
            doors += m.kind == "locked-door" ? 1 : 0;
            keys += m.kind == "key" ? 1 : 0;
            slaySeen += m.kind == "slay-room" ? 1 : 0;
        }
        for (const gen::Link& k : l.links) linkLocks += k.lock > 0 ? 1 : 0;
        // One locked door and one key for every lock the mission has (no more doors from the 195 planner).
        EXPECT_EQ(doors, missionLocks) << "seed " << seed;
        EXPECT_EQ(keys, missionLocks) << "seed " << seed;
        EXPECT_EQ(linkLocks, missionLocks) << "seed " << seed;
        locksSeen += missionLocks;
        keysSeen += keys;
        std::string why;
        EXPECT_TRUE(allRulesPass(l, &why)) << "seed " << seed << ": " << why;
    }
    EXPECT_GT(locksSeen, 0);
    EXPECT_EQ(locksSeen, keysSeen);
    EXPECT_GT(slaySeen, 0);
}
