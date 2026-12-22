// World generators as bricks (khy/Gen.h, khy/ScriptGen.h, docs/WORLD_GENERATORS.md, task 170).
#include "../demos/crowd_demo/src/CityGen.h"

#include "khy/Gen.h"
#include "khy/LuaAux.h"
#include "khy/SceneFile.h"
#include "khy/RuleBook.h"
#include "khy/ScriptGen.h"
#include "khy/ScriptVM.h"
#include "TimingBudget.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <set>
#include <sstream>
#include <thread>

using namespace khy;

namespace {

gen::Result make(const std::string& name, const std::map<std::string, std::string>& given = {}) {
    const gen::Generator* g = gen::registry().find(name);
    if (!g) {
        gen::Result r;
        r.error = "no generator " + name;
        return r;
    }
    return gen::run(*g, given);
}

// Every open cell the spawn's cell reaches walking on the grid (4 neighbours).
std::vector<std::vector<bool>> reach(const gen::Layout& l, int sx, int sy) {
    std::vector<std::vector<bool>> seen(static_cast<size_t>(l.height), std::vector<bool>(static_cast<size_t>(l.width), false));
    std::deque<std::pair<int, int>> q{ { sx, sy } };
    seen[static_cast<size_t>(sy)][static_cast<size_t>(sx)] = true;
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop_front();
        const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (const auto& s : d) {
            const int nx = x + s[0], ny = y + s[1];
            if (l.at(nx, ny) == '#' || seen[static_cast<size_t>(ny)][static_cast<size_t>(nx)]) continue;
            seen[static_cast<size_t>(ny)][static_cast<size_t>(nx)] = true;
            q.emplace_back(nx, ny);
        }
    }
    return seen;
}

bool find(const gen::Layout& l, char c, int& x, int& y) {
    for (y = 0; y < l.height; ++y)
        for (x = 0; x < l.width; ++x)
            if (l.at(x, y) == c) return true;
    return false;
}

} // namespace

TEST(Gen, RegistryHasTheEnginesGeneratorsWithASeed) {
    for (const char* name : { "dungeon", "wfc" }) {
        const gen::Generator* g = gen::registry().find(name);
        ASSERT_NE(g, nullptr) << name;
        ASSERT_NE(g->param("seed"), nullptr) << name;
        EXPECT_FALSE(g->stages.empty());
    }
    gen::Registry r;
    gen::Generator g;
    g.name = "bare";
    g.stages = { { "one", "", [](gen::Context&) {} } };
    r.add(g);
    ASSERT_NE(r.find("bare"), nullptr);
    EXPECT_NE(r.find("bare")->param("seed"), nullptr); // added when missing
    EXPECT_EQ(gen::registry().closest("dungen"), "dungeon");
}

TEST(Gen, ParametersAreCheckedAgainstTheSchema) {
    const gen::Generator& g = *gen::registry().find("dungeon");
    gen::Params p;
    std::string error;
    EXPECT_FALSE(gen::resolve(g, { { "room", "5" } }, p, error));
    EXPECT_NE(error.find("did you mean 'rooms'"), std::string::npos) << error;
    EXPECT_FALSE(gen::resolve(g, { { "rooms", "500" } }, p, error));
    EXPECT_NE(error.find("outside 2..80"), std::string::npos) << error;
    EXPECT_FALSE(gen::resolve(g, { { "rooms", "ten" } }, p, error));
    EXPECT_FALSE(gen::resolve(g, { { "theme", "lego" } }, p, error));
    EXPECT_NE(error.find("polygon-dungeon"), std::string::npos) << error;
    ASSERT_TRUE(gen::resolve(g, { { "seed", "42" }, { "loops", "0.5" } }, p, error)) << error;
    EXPECT_EQ(p.seed(), 42u);
    EXPECT_DOUBLE_EQ(p.real("loops"), 0.5);
    EXPECT_EQ(p.integer("rooms"), 10); // the default
    EXPECT_EQ(p.written().front().first, "seed");
}

// The promise of the brick: the same parameters give the same bytes, run after run and on any thread.
TEST(Gen, SameSeedSameBytesOnEveryThread) {
    for (const char* name : { "dungeon", "wfc" }) {
        std::set<uint64_t> prints;
        for (int seed = 1; seed <= 60; ++seed) {
            const std::map<std::string, std::string> given{ { "seed", std::to_string(seed) } };
            const gen::Result a = make(name, given);
            if (!a.ok) continue; // a WFC seed may fail (counted in the next test)
            const gen::Result b = make(name, given);
            gen::Result c;
            std::thread t([&] { c = make(name, given); });
            t.join();
            const std::string ja = gen::toJson(a.layout);
            EXPECT_EQ(ja, gen::toJson(b.layout)) << name << " seed " << seed;
            EXPECT_EQ(ja, gen::toJson(c.layout)) << name << " seed " << seed << " on another thread";
            prints.insert(gen::fingerprint(a.layout));
        }
        EXPECT_GE(prints.size(), 55u) << name << ": different seeds should make different worlds";
    }
}

// Over many seeds: every room is reachable from the entrance, the boss is the farthest room, the
// walls' colliders never cover a floor cell.
TEST(Gen, DungeonIsWholeOverManySeeds) {
    double slowest = 0.0;
    int slowestSeed = 1;
    for (int seed = 1; seed <= 300; ++seed) {
        const gen::Result r = make("dungeon", { { "seed", std::to_string(seed) } });
        ASSERT_TRUE(r.ok) << seed << ": " << r.error;
        if (r.ms > slowest) {
            slowest = r.ms;
            slowestSeed = seed;
        }
        const gen::Layout& l = r.layout;
        int sx = 0, sy = 0;
        ASSERT_TRUE(find(l, 'S', sx, sy)) << seed;
        const auto seen = reach(l, sx, sy);
        int maxDepth = 0;
        for (const gen::Node& n : l.nodes) {
            const glm::ivec2 m = n.cell + n.size / 2;
            EXPECT_TRUE(seen[static_cast<size_t>(m.y)][static_cast<size_t>(m.x)]) << "seed " << seed << ": a " << n.kind << " room can't be reached";
            maxDepth = std::max(maxDepth, n.depth);
        }
        int bosses = 0;
        for (const gen::Node& n : l.nodes)
            if (n.kind == "boss") {
                ++bosses;
                EXPECT_EQ(n.depth, maxDepth) << seed;
            }
        EXPECT_EQ(bosses, 1) << seed;
        EXPECT_EQ(l.count("spawn"), 1u) << seed;
        EXPECT_GE(l.count("torch"), l.nodes.size()) << seed;
        EXPECT_GE(l.links.size() + 1, l.nodes.size()) << seed; // at least a tree
        for (const gen::Collider& c : l.colliders) {
            if (!c.gate.empty()) continue; // a door or cracked wall stands on its own cell (task 195)
            for (int y = 0; y < l.height; ++y)
                for (int x = 0; x < l.width; ++x) {
                    if (l.at(x, y) == '#') continue;
                    const glm::vec3 p = l.cellPos(x, y);
                    const bool inside = std::abs(p.x - c.centre.x) < c.half.x - 0.01f && std::abs(p.z - c.centre.z) < c.half.z - 0.01f;
                    ASSERT_FALSE(inside) << "seed " << seed << ": a wall collider covers floor cell " << x << "," << y;
                }
        }
    }
    // The plan's budget for a whole dungeon is 50 ms on a worker (research/souls-dungeon-tools.md), in an optimised build.
    // The slowest of 300 may only have been interrupted: its seed is made again, and the fastest of five counts.
    slowest = khy_test::fastestRun(5, [&] { return make("dungeon", { { "seed", std::to_string(slowestSeed) } }).ms; });
    EXPECT_LT(slowest, khy_test::timingLimitMs(50.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs));
}

TEST(Gen, WfcDungeonJoinsTheEntranceToTheFarRoom) {
    int ok = 0;
    for (int seed = 1; seed <= 40; ++seed) {
        const gen::Result r = make("wfc", { { "seed", std::to_string(seed) } });
        if (!r.ok) {
            EXPECT_NE(r.error.find("try another seed"), std::string::npos) << r.error;
            continue;
        }
        ++ok;
        const gen::Layout& l = r.layout;
        int sx = 0, sy = 0, cx = 0, cy = 0;
        ASSERT_TRUE(find(l, 'S', sx, sy));
        ASSERT_TRUE(find(l, 'C', cx, cy));
        EXPECT_TRUE(reach(l, sx, sy)[static_cast<size_t>(cy)][static_cast<size_t>(cx)]) << "seed " << seed;
        EXPECT_GE(l.stats.at("room-blocks"), 8.0) << seed;
        EXPECT_EQ(l.width, (9 + 2) * 3);
    }
    EXPECT_GE(ok, 36) << "the WFC dungeon should rarely need another seed";
}

TEST(Gen, StopsAfterAStageAndSaysWhichStagesThereAre) {
    const gen::Generator& g = *gen::registry().find("dungeon");
    gen::RunOptions o;
    o.stopAfter = "rooms";
    const gen::Result r = gen::run(g, std::map<std::string, std::string>{ { "seed", "5" } }, o);
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_FALSE(r.layout.nodes.empty());
    EXPECT_TRUE(r.layout.links.empty());
    EXPECT_EQ(r.layout.timings.size(), 1u);
    o.stopAfter = "lights";
    const gen::Result bad = gen::run(g, std::map<std::string, std::string>{}, o);
    EXPECT_FALSE(bad.ok);
    EXPECT_NE(bad.error.find("corridors"), std::string::npos) << bad.error;
    std::atomic<bool> cancel{ true };
    gen::RunOptions c;
    c.cancel = &cancel;
    EXPECT_EQ(gen::run(g, std::map<std::string, std::string>{}, c).error, "cancelled");
}

// "Copy as command" gives a command that makes the same layout again.
TEST(Gen, CommandMakesTheSameLayoutAgain) {
    const gen::Generator& g = *gen::registry().find("dungeon");
    gen::Params p;
    std::string error;
    ASSERT_TRUE(gen::resolve(g, { { "seed", "42" }, { "rooms", "14" }, { "loops", "0.6" } }, p, error));
    const std::string cmd = gen::toCommand(g, p);
    EXPECT_EQ(cmd, "./khy gen dungeon --seed 42 --rooms 14 --loops 0.6");
    EXPECT_EQ(gen::toLua(g, p), "gen.run(\"dungeon\", { seed = 42, rooms = 14, loops = 0.6 })");
    std::istringstream in(cmd);
    std::string word, name;
    in >> word >> word >> name;
    std::map<std::string, std::string> back;
    while (in >> word) {
        std::string v;
        in >> v;
        back[word.substr(2)] = v;
    }
    EXPECT_EQ(name, "dungeon");
    EXPECT_EQ(gen::fingerprint(gen::run(g, back).layout), gen::fingerprint(gen::run(g, p).layout));
}

TEST(Gen, LayoutBecomesAScene) {
    const gen::Result r = make("dungeon", { { "seed", "3" } });
    ASSERT_TRUE(r.ok);
    const SceneFile s = gen::toScene(r.layout);
    EXPECT_EQ(s.objects.size(), r.layout.placements.size());
    EXPECT_EQ(s.packs, std::vector<std::string>{ "POLYGON_Dungeon" });
    EXPECT_EQ(s.spawn, r.layout.spawn);
    EXPECT_GT(s.groundSize.x, 0.0f);
    // The level file reads back as written.
    const SceneFile back = SceneFile::parse(s.toJson());
    EXPECT_EQ(back.objects.size(), s.objects.size());
    const gen::Result bare = make("dungeon", { { "seed", "3" }, { "theme", "none" } });
    EXPECT_TRUE(bare.layout.placements.empty());
    EXPECT_FALSE(bare.layout.colliders.empty());
    EXPECT_EQ(bare.layout.rows, r.layout.rows); // the theme dresses, it doesn't change the plan
}

TEST(Gen, CityIsTheCrowdDemosTownBehindTheBrick) {
    gen::Registry r;
    khy_crowd::registerCityGenerator(r);
    const gen::Generator* g = r.find("city");
    ASSERT_NE(g, nullptr);
    const std::map<std::string, std::string> given{ { "seed", "7" }, { "blocks", "3" } };
    const gen::Result a = gen::run(*g, given);
    ASSERT_TRUE(a.ok) << a.error;
    EXPECT_GT(a.layout.placements.size(), 50u);
    EXPECT_GT(a.layout.stats.at("buildings"), 0.0);
    EXPECT_EQ(a.layout.stats.at("shell-problems"), 0.0);
    EXPECT_EQ(a.layout.stats.at("plan-problems"), 0.0);
    EXPECT_EQ(gen::toJson(a.layout), gen::toJson(gen::run(*g, given).layout));
}

namespace {

struct LuaFixture {
    ScriptVM vm;
    ScriptGen gen;
    LuaFixture() {
        gen.bind(vm);
        vm.onUnload = [this](const std::string& source) { gen.release(source); };
    }
    bool run(const std::string& code) { return vm.runString(code, "console"); }
    std::string str(const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    }
    std::string error() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

} // namespace

TEST(ScriptGen, RunListAndCommandFromLua) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local r = gen.run("dungeon", { seed = 42, rooms = 12 })
      ok = tostring(r.ok)
      rows = #r.map
      print_ = r.fingerprint
      cmd = r.command
      local again = gen.run("dungeon", { seed = 42, rooms = 12 })
      same = tostring(again.fingerprint == r.fingerprint)
      local names = {}
      for _, g in ipairs(gen.list()) do names[#names + 1] = g.name end
      list = table.concat(names, ",")
      local spawn = 0
      for _, m in ipairs(r.markers) do if m.kind == "spawn" then spawn = spawn + 1 end end
      spawns = tostring(spawn)
      boss = tostring(r.nodes[1].depth ~= nil)
      firstParam = gen.params("wfc")[1].name
      partial = tostring(#gen.run("dungeon", { seed = 1, stopAfter = "rooms" }).links)
    )")) << f.error();
    EXPECT_EQ(f.str("ok"), "true");
    EXPECT_EQ(f.str("rows"), "36");
    EXPECT_EQ(f.str("cmd"), "./khy gen dungeon --seed 42 --rooms 12");
    EXPECT_EQ(f.str("same"), "true");
    EXPECT_NE(f.str("list").find("dungeon,wfc"), std::string::npos) << f.str("list");
    EXPECT_EQ(f.str("spawns"), "1");
    EXPECT_EQ(f.str("firstParam"), "seed");
    EXPECT_EQ(f.str("partial"), "0");
    EXPECT_EQ(f.gen.recent().size(), 3u);
    // The same fingerprint as C++ gives.
    const gen::Result c = make("dungeon", { { "seed", "42" }, { "rooms", "12" } });
    EXPECT_EQ(f.str("print_"), gen::fingerprintHex(c.layout));
}

// Generated by (158-8): every kit piece says which stage and rule placed it and on which cell; a WFC
// level's pieces also name the tile behind their cell. The story stays out of the layout's bytes, so
// fingerprints don't change.
TEST(Gen, PlacementsSayWhatMadeThem) {
    for (const char* name : { "dungeon", "wfc" }) {
        const gen::Result r = make(name, { { "seed", "7" } });
        ASSERT_TRUE(r.ok) << name << ": " << r.error;
        ASSERT_FALSE(r.layout.placements.empty()) << name;
        size_t withNode = 0, withSource = 0;
        for (const gen::Placement& p : r.layout.placements) {
            EXPECT_EQ(p.stage, "dress") << name << " " << p.asset;
            EXPECT_FALSE(p.rule.empty()) << name << " " << p.asset;
            ASSERT_GE(p.cell.x, 0) << name << " " << p.asset;
            ASSERT_LT(p.cell.x, r.layout.width);
            ASSERT_GE(p.cell.y, 0);
            ASSERT_LT(p.cell.y, r.layout.height);
            withNode += p.node >= 0;
            withSource += !p.source.empty();
        }
        EXPECT_GT(withNode, 0u) << name << ": pieces in rooms should name their room";
        if (std::string(name) == "wfc") {
            EXPECT_EQ(withSource, r.layout.placements.size()) << "every WFC piece names its tile";
        }
        const std::string json = gen::toJson(r.layout);
        EXPECT_EQ(json.find("\"rule\""), std::string::npos) << name << ": the story is not part of the layout's bytes";
    }
}

TEST(ScriptGen, PlacementsCarryTheirStoryToLua) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local r = gen.run("wfc", { seed = 7 })
      local p = r.placements[1]
      stage = p.stage
      rule = p.rule
      source = p.source or ""
      cell = tostring(p.cellX >= 1 and p.cellX <= r.width and p.cellY >= 1 and p.cellY <= r.height)
    )")) << f.error();
    EXPECT_EQ(f.str("stage"), "dress");
    EXPECT_FALSE(f.str("rule").empty());
    EXPECT_NE(f.str("source").find("WFC tile"), std::string::npos) << f.str("source");
    EXPECT_EQ(f.str("cell"), "true");
}

TEST(ScriptGen, SoftLockFixesReachLuaAndTheProblemList) {
    rulebook::clearSoftLockProblems();
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local rows = { "#####", "#.b.#", "#=#=#", "#.#.#", "#.#.#", "#####" }
      local opts = { start = {2, 2}, finish = {4, 5}, name = "lvl", bombs = 1 }
      stuck = tostring(not rulebook.check(rows, opts).ok)
      local fx = rulebook.fixes(rows, opts)
      count = tostring(#fx)
      title = fx[1] and fx[1].title or ""
      local r = rulebook.fix(rows, opts)
      after = tostring(r.ok) .. " " .. #r.applied
      early = tostring(rulebook.fixedRows("lvl"))
    )")) << f.error();
    EXPECT_EQ(f.str("stuck"), "true");
    EXPECT_NE(f.str("count"), "0");
    EXPECT_NE(f.str("title").find("bomb flower"), std::string::npos) << f.str("title");
    EXPECT_EQ(f.str("after"), "true 1");
    EXPECT_EQ(f.str("early"), "nil");
    const auto list = rulebook::softLockProblems();
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].source, "lvl");
    ASSERT_TRUE(rulebook::applySoftLockFix(list[0].id));
    ASSERT_TRUE(f.run(R"(fixed = tostring(#rulebook.fixedRows("lvl")))")) << f.error();
    EXPECT_EQ(f.str("fixed"), "6");
    rulebook::clearSoftLockProblems();
}

TEST(ScriptGen, ARoomChoosesFromThePlayersStyleThroughLua) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local graph = { goal = "boss", nodes = {
        { id = "start", kind = "start" },
        { id = "room4", kind = "task", needs = { "start" } },
        { id = "boss", kind = "goal", needs = { "room4" } } } }
      local slot = { node = "room4", options = {
        { name = "guards", kind = "slay", amount = 3, tags = { "fight" } },
        { name = "torches", kind = "puzzle", tags = { "puzzle" } },
        { name = "loop", kind = "task", needs = { "boss" } } } }
      local c = dep.choose(graph, slot, { load = { fight = 0.9 } })
      picked = c.option
      rejected = tostring(#c.rejected)
      kind = ""
      for _, n in ipairs(c.graph.nodes) do if n.id == "room4" then kind = n.kind end end
      local h = dep.choose(graph, slot, { load = { fight = 0.9 }, health = 0.1 }, { seed = 3 })
      hurt = h.option
    )")) << f.error();
    EXPECT_EQ(f.str("picked"), "torches");
    EXPECT_EQ(f.str("rejected"), "1");
    EXPECT_EQ(f.str("kind"), "puzzle");
    EXPECT_EQ(f.str("hurt"), "torches");
    EXPECT_FALSE(f.run(R"(dep.choose({ nodes = {} }, { node = "nope", options = {} }, {}))"));
}

TEST(ScriptGen, MistakesSayWhatIsAllowed) {
    LuaFixture f;
    EXPECT_FALSE(f.run(R"(gen.run("dungen", {}))"));
    EXPECT_NE(f.error().find("did you mean 'dungeon'"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(gen.run("dungeon", { rooms = 1000 }))"));
    EXPECT_NE(f.error().find("outside"), std::string::npos) << f.error();
}

TEST(ScriptGen, StartRunsOnAWorkerAndCallsBack) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      got = "no"
      gen.start("wfc", { seed = 162 }, function(r) got = tostring(r.ok) .. " " .. (r.map and #r.map or 0) end)
      job = gen.start("dungeon", { seed = 9 })
    )")) << f.error();
    std::string polled;
    for (int i = 0; i < 400 && (f.str("got") == "no" || polled.empty()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        f.gen.update(f.vm);
        if (polled.empty()) {
            ASSERT_TRUE(f.run(R"(local r = gen.poll(job) polled = r and tostring(r.ok) or "")")) << f.error();
            polled = f.str("polled");
        }
    }
    EXPECT_EQ(f.str("got"), "true 27");
    EXPECT_EQ(polled, "true");
    EXPECT_EQ(f.gen.running(), 0u);
}

TEST(ScriptGen, AMissionComesFromTheGrammarThroughLua) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local m = dep.mission({ tier = "hard", players = 2, seed = 7 })
      ok = tostring(m.ok)
      acts = tostring(m.levels)
      checked = tostring(dep.check(m.graph).ok)
      local small = dep.mission({ tier = "easy", seed = 1 })
      oneAct = tostring(small.levels)
      local own = dep.mission({ grammar = { start = "A", terminals = { S = { kind = "start" }, G = { kind = "goal" } },
        rules = { { lhs = "A", nodes = { "S", "G" }, edges = { { 0, 1 } } } } } })
      mine = tostring(own.ok) .. " " .. #own.graph.nodes
    )")) << f.error();
    EXPECT_EQ(f.str("ok"), "true");
    EXPECT_EQ(f.str("acts"), "3");
    EXPECT_EQ(f.str("checked"), "true");
    EXPECT_EQ(f.str("oneAct"), "1");
    EXPECT_EQ(f.str("mine"), "true 2");
    EXPECT_FALSE(f.run(R"(dep.mission({ players = 12 }))"));
}

TEST(ScriptGen, AMissionCanComeWithItsRoomsThroughLua) {
    LuaFixture f;
    ASSERT_TRUE(f.run(R"(
      local m = dep.mission({ tier = "medium", seed = 3, space = true })
      ok = tostring(m.ok) .. " " .. tostring(m.space.ok)
      pic = tostring(m.ascii:find("B", 1, true) ~= nil)
      rooms = tostring(#m.space.rooms > 5)
    )")) << f.error();
    EXPECT_EQ(f.str("ok"), "true true");
    EXPECT_EQ(f.str("pic"), "true");
    EXPECT_EQ(f.str("rooms"), "true");
}
