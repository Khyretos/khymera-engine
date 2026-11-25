// Rule books: every generated place can be finished (kke/RuleBook.h, docs/RULE_BOOKS.md, task 195).
#include "kke/Gen.h"
#include "kke/RuleBook.h"

#include <gtest/gtest.h>

#include <cstdlib>

using namespace kke;
using namespace kke::rulebook;

namespace {

const Book& book(const std::string& name) {
    const Book* b = findBook(name);
    EXPECT_NE(b, nullptr) << name;
    static Book none;
    return b ? *b : none;
}

const Finding* findingOf(const Report& r, const std::string& rule) {
    for (const Finding& f : r.findings)
        if (f.rule == rule) return &f;
    return nullptr;
}

Way way(int a, int b) {
    Way w;
    w.a = a;
    w.b = b;
    return w;
}

Thing key(int place, int level) {
    Thing t;
    t.kind = ThingKind::Key;
    t.place = place;
    t.level = level;
    return t;
}

// Every step of a route is one cell from the last, and none stands in rock.
void expectWalkable(const Grid& g, const std::vector<glm::ivec2>& route, const std::string& what) {
    ASSERT_FALSE(route.empty()) << what;
    EXPECT_EQ(route.front(), g.start) << what;
    EXPECT_EQ(route.back(), g.end) << what;
    for (size_t i = 1; i < route.size(); ++i) {
        const glm::ivec2 d = route[i] - route[i - 1];
        ASSERT_EQ(std::abs(d.x) + std::abs(d.y), 1) << what << ": a jump at step " << i;
        ASSERT_NE(g.at(route[i]), '#') << what << ": the route walks through rock at step " << i;
    }
}

} // namespace

TEST(RuleBook, StagedKeysOpenTheirDoorsInOrder) {
    // entrance 0 -[1]- 1 -[2]- 2 -[3]- 3 (the end); key 1 in 0, key 2 in 1, key 3 in 2.
    Map m;
    m.places = 4;
    m.start = 0;
    m.end = 3;
    for (int i = 0; i < 3; ++i) {
        Way w = way(i, i + 1);
        w.lock = i + 1;
        m.ways.push_back(w);
        m.things.push_back(key(i, i + 1));
    }
    const Report r = check(m, book("static"));
    EXPECT_TRUE(r.ok) << r.text();
    ASSERT_EQ(r.full.solution.size(), 4u);
    EXPECT_EQ(r.full.solution.back().place, 3);
    // The level 3 key behind its own door: the end can't be reached, and the book says why.
    m.things[2].place = 3;
    const Report bad = check(m, book("static"));
    EXPECT_FALSE(bad.ok);
    ASSERT_NE(findingOf(bad, "end-reachable"), nullptr);
    EXPECT_FALSE(findingOf(bad, "end-reachable")->ok);
    EXPECT_FALSE(findingOf(bad, "keys-before-locks")->ok);
    EXPECT_NE(bad.text().find("FAIL"), std::string::npos);
}

TEST(RuleBook, AWastedBombNeverStrandsYouWithAFallback) {
    // 0 (bombs) -[cracked]- 1 (the end), and a shortcut wall 0 -[cracked]- 2 -- 0.
    Map m;
    m.places = 3;
    m.start = 0;
    m.end = 1;
    Way onWay = way(0, 1);
    onWay.needs = "bomb";
    onWay.usesUp = true;
    onWay.kind = "cracked-wall";
    Way shortcut = onWay;
    shortcut.b = 2;
    m.ways = { onWay, shortcut, way(0, 2) };
    Thing bombs;
    bombs.kind = ThingKind::Pickup;
    bombs.item = "bomb";
    bombs.count = 1;
    bombs.place = 0;
    m.things = { bombs };
    // One bomb, two walls: throw it at the shortcut and you are stuck.
    Report r = check(m, book("static"));
    EXPECT_TRUE(findingOf(r, "end-reachable")->ok) << r.text();
    EXPECT_FALSE(findingOf(r, "never-stuck")->ok) << r.text();
    EXPECT_NE(findingOf(r, "never-stuck")->why.find("bomb"), std::string::npos);
    // A bomb flower in area 2 (a refill every visit) is the fallback.
    Thing flower;
    flower.kind = ThingKind::Refill;
    flower.item = "bomb";
    flower.place = 2;
    m.things.push_back(flower);
    r = check(m, book("static"));
    EXPECT_TRUE(r.ok) << r.text();
    // So is a crawl hole round the wall (a plain way).
    m.things.pop_back();
    m.ways.push_back(way(2, 1));
    r = check(m, book("static"));
    EXPECT_TRUE(r.ok) << r.text();
}

TEST(RuleBook, ZeldaNeedsAnOutsideItemButYouCanAlwaysLeave) {
    Map m;
    m.places = 3;
    m.start = 0;
    m.end = 2;
    Way gate = way(1, 2);
    gate.needs = "hookshot";
    gate.kind = "outside";
    m.ways = { way(0, 1), gate };
    EXPECT_FALSE(check(m, book("static")).ok);
    const Report z = check(m, book("zelda"));
    EXPECT_TRUE(z.ok) << z.text();
    // A one-way drop from the entrance: without the item you can't get back out.
    Way drop = way(0, 1);
    drop.oneWay = true;
    m.ways = { drop, gate };
    const Report stuck = check(m, book("zelda"));
    EXPECT_FALSE(findingOf(stuck, "can-leave")->ok) << stuck.text();
}

TEST(RuleBook, DiggingIsTheFallbackInADiggableWorld) {
    Map m;
    m.places = 3;
    m.start = 0;
    m.end = 2; // nothing joins anything: a sealed pocket
    m.ways = { way(0, 1) };
    EXPECT_FALSE(check(m, book("static")).ok);
    EXPECT_TRUE(check(m, book("diggable")).ok);
}

TEST(RuleBook, NewRulesAndBooksPlugIn) {
    addRule({ "at-most-two-areas", "small places only", [](const Map& m, const Book&, const Analysis&, const Analysis&, Finding& f) {
                 f.ok = m.places <= 2;
                 if (!f.ok) f.why = std::to_string(m.places) + " areas";
             } });
    Book b = book("static");
    b.name = "tiny";
    b.rules.push_back("at-most-two-areas");
    addBook(b);
    Map m;
    m.places = 3;
    m.start = 0;
    m.end = 2;
    m.ways = { way(0, 1), way(1, 2) };
    const Report r = check(m, book("tiny"));
    EXPECT_FALSE(r.ok);
    EXPECT_EQ(r.firstFailure(), "at-most-two-areas: 3 areas");
    Book unknown = b;
    unknown.rules = { "no-such-rule" };
    EXPECT_FALSE(check(m, unknown).ok);
}

TEST(RuleBook, ASealedStartIsCaught) {
    // Kees's seed 162 picture: the player in the middle with no way out.
    Grid g;
    g.rows = {
        "#########",
        "#.......#",
        "#.#####.#",
        "#.#...#.#",
        "#.#.S.#.#",
        "#.#####.#",
        "#...E...#",
        "#########",
    };
    g.start = { 4, 4 };
    g.end = { 4, 6 };
    PlanResult r = plan(g, book("static"));
    EXPECT_FALSE(r.ok);
    EXPECT_NE(r.why.find("sealed"), std::string::npos) << r.why;
    const PlanResult c = checkGrid(g, book("static"));
    EXPECT_FALSE(c.ok);
    g.start = { 1, 1 };
    r = plan(g, book("static"), { 7, 0, 0, 0, "", 10, ".,E" });
    EXPECT_TRUE(r.ok) << r.why;
}

TEST(RuleBook, PlanPutsKeysBeforeTheirDoorsAndTracesTheWalk) {
    // A long winding corridor with side rooms: room for three doors, a cracked wall and keys.
    Grid g;
    g.rows = {
        "###################",
        "#S,,,,,,,,,,,,,,,,#",
        "#################,#",
        "#...#,,,,,,,,,,,,,#",
        "#...#,#############",
        "#...,,,,,,,,,,,,,,#",
        "#################,#",
        "#...,,,,,,,,,,,,,,#",
        "#...#######,#######",
        "#...#.....#,#.....#",
        "#####.....,,,.....#",
        "#####.....#,#.....#",
        "###########,#######",
        "#,,,,,,,,,,,,,,,,E#",
        "###################",
    };
    g.start = { 1, 1 };
    g.end = { 17, 13 };
    const PlanResult r = plan(g, book("static"), { 42, 3, 1, 1, "refill", 6, ".," });
    ASSERT_TRUE(r.ok) << r.why << "\n" << r.report.text();
    EXPECT_EQ(r.keys, 3);
    EXPECT_EQ(r.cracked, 1);
    EXPECT_GE(r.flowers, 1);
    EXPECT_EQ(g.keys.size(), 3u);
    expectWalkable(g, r.route, "plan");
    // Along the route each key comes before its door.
    for (const GridKey& k : g.keys) {
        size_t keyAt = r.route.size(), doorAt = r.route.size();
        for (size_t i = 0; i < r.route.size(); ++i) {
            if (r.route[i] == k.cell && keyAt == r.route.size()) keyAt = i;
            if (g.at(r.route[i]) == static_cast<char>('0' + k.level) && doorAt == r.route.size()) doorAt = i;
        }
        EXPECT_LT(keyAt, doorAt) << "key " << k.level;
    }
    // The same grid and seed: the same plan.
    Grid fresh = g;
    fresh.rows = {
        "###################", "#S,,,,,,,,,,,,,,,,#", "#################,#", "#...#,,,,,,,,,,,,,#", "#...#,#############",
        "#...,,,,,,,,,,,,,,#", "#################,#", "#...,,,,,,,,,,,,,,#", "#...#######,#######", "#...#.....#,#.....#",
        "#####.....,,,.....#", "#####.....#,#.....#", "###########,#######", "#,,,,,,,,,,,,,,,,E#", "###################",
    };
    fresh.keys.clear();
    const PlanResult twice = plan(fresh, book("static"), { 42, 3, 1, 1, "refill", 6, ".," });
    EXPECT_EQ(fresh.rows, g.rows);
    EXPECT_EQ(twice.route, r.route);
}

TEST(RuleBook, EveryFallbackKeepsTheGridFinishable) {
    for (const char* fallback : { "refill", "spares", "crawl" }) {
        Grid g;
        g.rows = {
            "#############",
            "#S,,,,,,,,,,#",
            "###########,#",
            "#,,,,,,,,,,,#",
            "#,###########",
            "#,,,,,,,,,,E#",
            "#############",
        };
        g.start = { 1, 1 };
        g.end = { 11, 5 };
        const PlanResult r = plan(g, book("static"), { 3, 0, 1, 0, fallback, 6, ".," });
        EXPECT_TRUE(r.ok) << fallback << ": " << r.why << "\n" << r.report.text();
        EXPECT_EQ(r.cracked, 1) << fallback;
        if (std::string(fallback) == "crawl") {
            EXPECT_EQ(r.crawls, 1);
        }
        expectWalkable(g, r.route, fallback);
    }
}

// ---------------------------------------------------------------- the generators keep their books

TEST(RuleBook, DungeonGeneratorKeepsTheStaticBookOverManySeeds) {
    const gen::Generator* g = gen::registry().find("dungeon");
    ASSERT_NE(g, nullptr);
    int withKeys = 0;
    for (int seed = 1; seed <= 200; ++seed) {
        const gen::Result r = gen::run(*g, { { "seed", std::to_string(seed) } });
        ASSERT_TRUE(r.ok) << seed << ": " << r.error;
        const gen::Layout& l = r.layout;
        EXPECT_EQ(l.rules, "static");
        EXPECT_NE(l.rulesReport.find(": ok"), std::string::npos) << seed << l.rulesReport;
        ASSERT_FALSE(l.route.empty()) << seed;
        EXPECT_EQ(l.route.front(), l.startCell) << seed;
        EXPECT_EQ(l.route.back(), l.endCell) << seed;
        EXPECT_EQ(l.at(l.startCell.x, l.startCell.y), 'S') << seed;
        if (l.stats.at("keys") >= 3) ++withKeys;
        EXPECT_EQ(l.count("key"), static_cast<size_t>(l.stats.at("keys"))) << seed;
    }
    EXPECT_GE(withKeys, 100) << "most dungeons have room for three staged keys";
}

TEST(RuleBook, WfcDungeonKeepsTheBookAndSeed162StartsAtTheEntrance) {
    const gen::Generator* g = gen::registry().find("wfc");
    ASSERT_NE(g, nullptr);
    for (int seed = 150; seed <= 230; ++seed) {
        const gen::Result r = gen::run(*g, { { "seed", std::to_string(seed) } });
        ASSERT_TRUE(r.ok) << seed << ": " << r.error;
        const gen::Layout& l = r.layout;
        EXPECT_NE(l.rulesReport.find(": ok"), std::string::npos) << seed << l.rulesReport;
        ASSERT_FALSE(l.route.empty()) << seed;
        EXPECT_EQ(l.route.front(), l.startCell);
        EXPECT_EQ(l.route.back(), l.endCell);
    }
    const gen::Result r = gen::run(*g, { { "seed", "162" } });
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_EQ(r.layout.at(r.layout.startCell.x, r.layout.startCell.y), 'S');
}

TEST(RuleBook, EveryBookOnTheDungeonGenerator) {
    const gen::Generator* g = gen::registry().find("dungeon");
    for (const char* name : { "static", "zelda", "diggable", "none" }) {
        for (int seed = 1; seed <= 30; ++seed) {
            const gen::Result r = gen::run(*g, { { "seed", std::to_string(seed) }, { "rules", name } });
            ASSERT_TRUE(r.ok) << name << " " << seed << ": " << r.error;
            if (std::string(name) == "zelda") {
                EXPECT_EQ(r.layout.count("outside-gate"), 1u) << seed;
            }
            if (std::string(name) == "none") {
                EXPECT_TRUE(r.layout.route.empty());
            }
        }
    }
}

TEST(RuleBook, ABrokenLayoutIsMadeAgain) {
    // A generator whose first try seals the start in rock: the run makes it again.
    gen::Generator g;
    g.name = "sealed-first";
    g.params = { gen::Param::integer("seed", 1, 0, 100, "seed") };
    gen::addRuleParams(g);
    g.stages = {
        { "grid", "a corridor", [](gen::Context& ctx) {
             gen::Layout& l = ctx.layout();
             l.fill(12, 3, '#');
             for (int x = 1; x < 11; ++x) l.set(x, 1, ',');
             if (ctx.attempt() == 0) l.set(2, 1, '#'); // the start's only way out walled up
             l.startCell = { 1, 1 };
             l.endCell = { 10, 1 };
         } },
        gen::rulesStage(),
    };
    const gen::Result r = gen::run(g, std::map<std::string, std::string>{ { "keys", "0" }, { "cracked", "0" }, { "shortcuts", "0" } });
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_EQ(r.layout.stats.at("attempts"), 2.0);
    ASSERT_FALSE(r.layout.notes.empty());
    EXPECT_NE(r.layout.notes.back().find("made again"), std::string::npos);
    // With one try allowed it says why it gave up.
    const gen::Result once = gen::run(g, std::map<std::string, std::string>{ { "attempts", "1" } });
    EXPECT_FALSE(once.ok);
    EXPECT_NE(once.error.find("sealed"), std::string::npos) << once.error;
}

// Task 212: the shortest way to get stuck, in plain words, with what to change.
namespace {
// Area 0 (start) with 1 bomb and a cracked wall to area 1 (the way on), another cracked wall to area 2 (a shortcut that goes nowhere
// the end is). Spending the bomb on the wrong wall is the way to get stuck.
Map oneBombTwoWalls() {
    Map m;
    m.places = 4;
    m.start = 0;
    m.end = 3;
    m.names = { "the entrance", "the hall", "the closet", "the boss room" };
    Way onWay = way(0, 1);
    onWay.needs = "bomb";
    onWay.usesUp = true;
    onWay.kind = "cracked wall";
    Way closet = onWay;
    closet.b = 2;
    m.ways = { onWay, closet, way(1, 3) };
    Thing bombs;
    bombs.kind = ThingKind::Pickup;
    bombs.item = "bomb";
    bombs.count = 1;
    bombs.place = 0;
    m.things = { bombs };
    return m;
}
} // namespace

TEST(RuleBook, TheShortestWayToGetStuckIsToldInPlainWords) {
    const Map m = oneBombTwoWalls();
    const Analysis a = analyse(m, book("static"), {});
    const std::vector<SoftLock> locks = softLocks(m, book("static"), a);
    ASSERT_EQ(locks.size(), 1u); // one last move: the bomb on the closet wall
    const SoftLock& l = locks[0];
    EXPECT_EQ(l.steps.size(), 1u);
    EXPECT_NE(l.trace.find("1. Use a bomb on the cracked wall between the entrance and the closet"), std::string::npos) << l.trace;
    EXPECT_NE(l.cause.find("the boss room"), std::string::npos) << l.cause;
    EXPECT_NE(l.cause.find("no bombs left"), std::string::npos) << l.cause;
    ASSERT_FALSE(l.fixes.empty());
    EXPECT_NE(l.fixes[0].find("Put more bombs"), std::string::npos) << l.fixes[0];
    // The rule's message carries it too.
    const Report r = check(m, book("static"));
    EXPECT_NE(findingOf(r, "never-stuck")->why.find("To fix it"), std::string::npos) << r.text();
}

TEST(RuleBook, ADropIntoARoomYouCannotLeaveGetsAWayBackAsTheFix) {
    // Area 0 (start): a one-way drop to area 1; the end is in area 2 behind a door from area 0 whose key is in area 0.
    Map m;
    m.places = 3;
    m.start = 0;
    m.end = 2;
    m.names = { "the gate", "the pit", "the vault" };
    Way drop = way(0, 1);
    drop.oneWay = true;
    drop.kind = "drop";
    Way door = way(0, 2);
    door.lock = 1;
    door.kind = "door";
    m.ways = { drop, door };
    m.things = { key(0, 1) };
    const Analysis a = analyse(m, book("static"), {});
    const std::vector<SoftLock> locks = softLocks(m, book("static"), a);
    ASSERT_EQ(locks.size(), 1u);
    EXPECT_NE(locks[0].trace.find("one-way"), std::string::npos) << locks[0].trace;
    EXPECT_NE(locks[0].fixes[0].find("work both ways"), std::string::npos) << locks[0].fixes[0];
}

TEST(RuleBook, AFinishableMapHasNoWayToGetStuck) {
    Map m;
    m.places = 2;
    m.start = 0;
    m.end = 1;
    m.ways = { way(0, 1) };
    const Analysis a = analyse(m, book("static"), {});
    EXPECT_TRUE(softLocks(m, book("static"), a).empty());
}

namespace {
// A hall with one bomb and two cracked walls: one leads to a closet, one to the end.
Grid twoWallsOneBomb() {
    Grid g;
    g.rows = { "#####", "#.b.#", "#=#=#", "#.#.#", "#.#.#", "#####" };
    g.start = { 1, 1 };
    g.end = { 3, 4 };
    g.bombsAPickup = 1;
    return g;
}
} // namespace

TEST(RuleBook, ASoftLockInAGridGetsASafeFixToApply) {
    Grid g = twoWallsOneBomb();
    const PlanResult before = checkGrid(g, book("static"));
    ASSERT_FALSE(before.ok) << before.report.text();
    const std::vector<GridFix> fixes = gridFixes(g, book("static"));
    ASSERT_FALSE(fixes.empty());
    EXPECT_EQ(fixes[0].glyph, g.glyphs.flower);
    EXPECT_NE(fixes[0].title.find("bomb flower"), std::string::npos) << fixes[0].title;
    EXPECT_EQ(g.at(fixes[0].cell), '.') << "a plain floor cell";
    applyGridFix(g, fixes[0]);
    const PlanResult after = checkGrid(g, book("static"));
    EXPECT_TRUE(after.ok) << after.report.text();
    EXPECT_TRUE(gridFixes(g, book("static")).empty());
}

TEST(RuleBook, AGridThatCannotGetStuckHasNoFixes) {
    Grid g;
    g.rows = { "#####", "#...#", "#####" };
    g.start = { 1, 1 };
    g.end = { 3, 1 };
    EXPECT_TRUE(gridFixes(g, book("static")).empty());
}

TEST(RuleBook, TheEditorsProblemListHoldsASoftLockAndItsFixButton) {
    clearSoftLockProblems();
    reportSoftLocks("level", twoWallsOneBomb(), book("static"));
    std::vector<SoftLockProblem> list = softLockProblems();
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].source, "level");
    EXPECT_FALSE(list[0].cause.empty());
    EXPECT_FALSE(list[0].safe.empty());
    // The same source reporting again replaces its entry.
    reportSoftLocks("level", twoWallsOneBomb(), book("static"));
    EXPECT_EQ(softLockProblems().size(), 1u);
    std::string title;
    ASSERT_TRUE(applySoftLockFix(softLockProblems()[0].id, &title));
    EXPECT_NE(title.find("bomb flower"), std::string::npos) << title;
    list = softLockProblems();
    EXPECT_TRUE(list[0].fixed);
    EXPECT_TRUE(checkGrid(list[0].grid, book("static")).ok);
    EXPECT_FALSE(applySoftLockFix(list[0].id)) << "a fix applies once";
    EXPECT_FALSE(applySoftLockFix(9999));
    // A source whose grid can no longer get stuck drops off the list.
    Grid fine;
    fine.rows = { "#####", "#...#", "#####" };
    fine.start = { 1, 1 };
    fine.end = { 3, 1 };
    reportSoftLocks("level", fine, book("static"));
    EXPECT_TRUE(softLockProblems().empty());
}
