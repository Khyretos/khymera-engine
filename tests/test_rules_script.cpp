// The game's rules in Lua, in the node graph and from game_rules.json
// (khy/RulesScript.h, issue #59): the same khy::GameRules a server checks.

#include "TestEnv.h"
#include "khy/GameRules.h"
#include "khy/NodeGraph.h"
#include "khy/RulesScript.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#if KHY_ENABLE_LUA
#include "khy/PlayScript.h"
#include "khy/ScriptVM.h"

#include "FakePlayWorld.h"
#endif

using namespace khy;

TEST(GameRulesRemove, TakesAwayByName) {
    GameRules r;
    ASSERT_TRUE(r.rule("fly needs fuel", { "flying == 1" }, { "fuel > 0" }));
    ASSERT_TRUE(r.limit("speed", "speed", 0, 10));
    EXPECT_TRUE(r.remove("fly needs fuel"));
    EXPECT_FALSE(r.remove("fly needs fuel"));
    ASSERT_EQ(r.rules().size(), 1u);
    EXPECT_EQ(r.rules()[0].name, "speed");
}

TEST(RulesScript, GameRulesFileLoads) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_rules_file_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    ScriptRules rules;
    EXPECT_EQ(loadGameRulesFile(rules, dir.string()), 0) << "no file: nothing to do";
    {
        std::ofstream f(dir / "game_rules.yml");
        f << "rules:\n  - name: flying needs a plane\n    when: [\"flying == 1\"]\n    require: [\"in_plane == 1\", \"fuel > 0\"]\n";
    }
    std::string error;
    EXPECT_EQ(loadGameRulesFile(rules, dir.string(), &error), 1) << error;
    EXPECT_FALSE(rules.rules.check({ { "flying", 1 }, { "in_plane", 1 }, { "fuel", 0 } }));
    EXPECT_TRUE(rules.rules.check({ { "flying", 0 } }));
    {
        std::ofstream f(dir / "game_rules.yml");
        f << "rules:\n  - name: bad\n    require: [\"fuel >>> 0\"]\n";
    }
    EXPECT_EQ(loadGameRulesFile(rules, dir.string(), &error), -1);
    EXPECT_FALSE(error.empty());
    EXPECT_EQ(rules.rules.rules().size(), 1u) << "a bad file leaves the rules as they were";
    std::filesystem::remove_all(dir);
}

#if KHY_ENABLE_LUA

namespace {

struct RulesRun {
    ScriptVM vm;
    ScriptRules rules;
    FakePlayWorld world;
    RulesRun() {
        bindPlayBlocks(vm, world);
        bindGameRules(vm, rules);
    }
    std::string why() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

} // namespace

TEST(RulesScript, AddSetCheckInLua) {
    RulesRun r;
    ASSERT_TRUE(r.vm.reloadString(R"(
        rules.add("flying needs fuel", "flying == 1", "in_plane == 1, fuel > 0")
        rules.limit("speed limit", "speed", 0, 50)
        rules.set("flying", true) rules.set("in_plane", 1) rules.set("fuel", 0)
        play.say(tostring(rules.ok()))
        play.say(rules.broken())
        rules.set("fuel", 3)
        play.say(tostring(rules.ok()) .. " " .. rules.fact("fuel") .. " " .. rules.fact("nothing"))
        local ok, broken = rules.check({ speed = 80, flying = false })
        play.say(tostring(ok) .. " " .. #broken .. " " .. broken[1].rule)
        -- Same name: replaced, not added twice.
        rules.add("speed limit", "", "speed <= 100")
        ok = rules.check({ speed = 80 })
        play.say(tostring(ok))
    )",
                                  "sv_rules.lua"))
        << r.why();
    ASSERT_EQ(r.world.said.size(), 5u);
    EXPECT_EQ(r.world.said[0], "false");
    EXPECT_NE(r.world.said[1].find("flying needs fuel"), std::string::npos) << r.world.said[1];
    EXPECT_NE(r.world.said[1].find("fuel"), std::string::npos);
    EXPECT_EQ(r.world.said[2], "true 3.0 0.0");
    EXPECT_EQ(r.world.said[3], "false 1 speed limit");
    EXPECT_EQ(r.world.said[4], "true");
    EXPECT_EQ(r.rules.rules.rules().size(), 2u);

    // JSON out and back in: what game_rules.json holds.
    ASSERT_TRUE(r.vm.reloadString("local j = rules.json() rules.clear() play.say(tostring(rules.ok())) "
                                  "play.say(tostring(rules.load(j))) rules.set('flying', 1) play.say(tostring(rules.ok()))",
                                  "other.lua"))
        << r.why();
    EXPECT_EQ(r.world.said[5], "true") << "no rules, nothing broken";
    EXPECT_EQ(r.world.said[6], "true");
    EXPECT_EQ(r.world.said[7], "false") << "flying with no fuel again";
}

TEST(RulesScript, ABadRuleIsAnErrorAndChangesNothing) {
    RulesRun r;
    ASSERT_TRUE(r.vm.reloadString("rules.add('fuel', '', 'fuel > 0')", "a.lua")) << r.why();
    EXPECT_FALSE(r.vm.reloadString("rules.add('fuel', '', 'fuel >>> 0')", "b.lua"));
    ASSERT_FALSE(r.vm.errors().empty());
    EXPECT_NE(r.why().find("rules.add(\"fuel\")"), std::string::npos) << r.why();
    ASSERT_EQ(r.rules.rules.rules().size(), 1u);
    EXPECT_EQ(r.rules.rules.rules()[0].require[0].toString(), "fuel > 0") << "the old rule stays";
    EXPECT_FALSE(r.vm.reloadString("rules.add('nothing needed', 'a == 1', '')", "c.lua")) << "a rule needs a requirement";
}

TEST(RulesScript, AScriptsRulesGoWithIt) {
    RulesRun r;
    ASSERT_TRUE(r.vm.reloadString("rules.add('mine', '', 'x > 0')", "graph:level")) << r.why();
    ASSERT_TRUE(r.vm.reloadString("rules.add('theirs', '', 'y > 0')", "other.lua")) << r.why();
    ASSERT_EQ(r.rules.rules.rules().size(), 2u);
    // Changed and reloaded without that rule: it's gone, the other script's stays.
    ASSERT_TRUE(r.vm.reloadString("-- no rules now", "graph:level")) << r.why();
    ASSERT_EQ(r.rules.rules.rules().size(), 1u);
    EXPECT_EQ(r.rules.rules.rules()[0].name, "theirs");
}

TEST(RulesScript, RulesAsNodeGraphBlocks) {
    RulesRun r;
    const NodeLibrary lib = NodeLibrary::fromApi(r.vm.apiFunctions(), r.vm.apiEvents());
    for (const char* type : { "call:rules.add", "call:rules.limit", "call:rules.set", "call:rules.ok", "call:rules.broken", "call:rules.fact" })
        EXPECT_NE(lib.find(type), nullptr) << type;
    EXPECT_EQ(lib.find("call:rules.check"), nullptr) << "takes a table: Lua only";

    // When the game starts: Rule "fly needs fuel". When tapped: Set fact
    // flying -> If Rules kept? -> say "Off you go" / else say Broken rule.
    NodeGraph g;
    const int start = g.add("flow:start", { 0, 0 });
    const int rule = g.add("call:rules.add", { 300, 0 });
    g.find(rule)->values = { { "name", "flying needs fuel" }, { "when", "flying == 1" }, { "need", "fuel > 0" } };
    const int tapped = g.add("event:Clicked", { 0, 300 });
    const int set = g.add("call:rules.set", { 300, 300 });
    g.find(set)->values = { { "fact", "flying" }, { "value", "yes" } };
    const int choose = g.add("flow:if", { 600, 300 });
    const int ok = g.add("call:rules.ok", { 300, 500 });
    const int yes = g.add("call:play.say", { 900, 250 });
    g.find(yes)->values["text"] = "Off you go";
    const int no = g.add("call:play.say", { 900, 450 });
    const int broken = g.add("call:rules.broken", { 600, 600 });
    g.links = {
        { start, ">", rule, ">" },   { tapped, ">", set, ">" }, { set, ">", choose, ">" }, { ok, "ok", choose, "yes" },
        { choose, "then", yes, ">" }, { choose, "else", no, ">" }, { broken, "text", no, "text" },
    };
    CompileOptions o;
    o.source = "graph:level";
    const CompiledGraph c = compileGraph(g, lib, o);
    ASSERT_TRUE(c.ok()) << c.lua;
    ASSERT_TRUE(r.vm.reloadString(c.lua, o.source)) << r.why() << "\n" << c.lua;
    const uint32_t plane = r.world.add("crate");
    firePlayClicked(r.vm, plane, glm::vec3(0.0f), "crate");
    ASSERT_EQ(r.world.said.size(), 1u) << r.why();
    EXPECT_NE(r.world.said[0].find("flying needs fuel"), std::string::npos) << r.world.said[0];
    r.rules.facts["fuel"] = 5;
    firePlayClicked(r.vm, plane, glm::vec3(0.0f), "crate");
    ASSERT_EQ(r.world.said.size(), 2u);
    EXPECT_EQ(r.world.said[1], "Off you go");
}

#endif
