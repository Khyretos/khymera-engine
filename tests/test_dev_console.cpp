// The developer console (khy/DevConsole.h, Kees 6 Dec): commands, typed lines, Tab, history, flags; the module's
// keys; and the games' own commands from Lua (khy/ScriptConsole.h).
#include "khy/DevConsole.h"
#include "khy/HitchLog.h"
#include "khy/TrailerMove.h"
#include "khy/ScriptConsole.h"
#include "khy/ScriptVM.h"
#include "khy/modules/DevConsoleModule.h"

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

using khy::DevConsole;

TEST(DevConsole, RunsCommandsWithTheirWordsAndSaysWhatIsUnknown) {
    DevConsole c;
    std::vector<std::string> got;
    c.add("give", "Gives a thing: give axe 2", [&](const std::vector<std::string>& args) {
        got = args;
        return std::string("given");
    });
    EXPECT_EQ(c.run("give axe 2"), "given");
    EXPECT_EQ(got, (std::vector<std::string>{ "axe", "2" }));
    EXPECT_EQ(c.run("give \"claw hammer\""), "given");
    EXPECT_EQ(got, (std::vector<std::string>{ "claw hammer" })) << "quoted words stay one";
    EXPECT_NE(c.run("nope").find("No command 'nope'"), std::string::npos);
    ASSERT_GE(c.log().size(), 4u);
    EXPECT_EQ(c.log()[0], "> give axe 2");
    EXPECT_EQ(c.log()[1], "given");
    EXPECT_EQ(c.run("   "), "") << "an empty line does nothing";
    c.add("bad name", "", [](const std::vector<std::string>&) { return std::string(); });
    EXPECT_FALSE(c.has("bad name")) << "a name with a space can't be typed";
}

TEST(DevConsole, TabFinishesNamesAndUpDownWalkTheHistory) {
    DevConsole c;
    auto none = [](const std::vector<std::string>&) { return std::string(); };
    c.add("timescale", "", none);
    c.add("tutorial", "", none);
    c.add("god", "", none);
    EXPECT_EQ(c.completeLine("g"), "god ");
    EXPECT_EQ(c.completeLine("t"), "t") << "timescale and tutorial agree on t only";
    EXPECT_EQ(c.completeLine("ti"), "timescale ");
    EXPECT_EQ(c.complete("t"), (std::vector<std::string>{ "timescale", "tutorial" }));
    EXPECT_EQ(c.completeLine("god on"), "god on") << "past the name nothing is finished";
    c.run("god");
    c.run("timescale 0.5");
    c.run("timescale 0.5"); // the same line twice is kept once
    EXPECT_EQ(c.history().size(), 2u);
    EXPECT_EQ(c.historyStep(-1), "timescale 0.5");
    EXPECT_EQ(c.historyStep(-1), "god");
    EXPECT_EQ(c.historyStep(-1), "god") << "stops at the oldest";
    EXPECT_EQ(c.historyStep(1), "timescale 0.5");
    EXPECT_EQ(c.historyStep(1), "") << "past the newest: an empty line";
}

TEST(DevConsole, OwnersTakeTheirCommandsWithThemAndFlagsTellListeners) {
    DevConsole c;
    auto none = [](const std::vector<std::string>&) { return std::string(); };
    c.add("a", "", none, "lua:game.lua");
    c.add("b", "", none, "lua:engine");
    c.add("c", "", none, "engine");
    c.removeOwner("lua:game.lua");
    EXPECT_FALSE(c.has("a"));
    EXPECT_TRUE(c.has("b"));
    c.removeOwnersStartingWith("lua:");
    EXPECT_FALSE(c.has("b"));
    EXPECT_TRUE(c.has("c"));
    std::vector<std::string> heard;
    c.setFlagListener([&](const std::string& n, bool on) { heard.push_back(n + (on ? "=1" : "=0")); });
    EXPECT_FALSE(c.flag("god"));
    c.setFlag("god", true);
    c.setFlag("god", true); // no change: no second call
    c.setFlag("god", false);
    EXPECT_EQ(heard, (std::vector<std::string>{ "god=1", "god=0" }));
}

TEST(DevConsole, BuiltInsHelpGodAndFlag) {
    DevConsole& c = DevConsole::get();
    c.clear();
    khy::DevConsoleModule::addBuiltIns(nullptr);
    EXPECT_NE(c.run("help").find("god"), std::string::npos);
    EXPECT_NE(c.run("help timescale").find("speed"), std::string::npos);
    EXPECT_EQ(c.run("god"), "god on");
    EXPECT_TRUE(c.flag("god"));
    EXPECT_EQ(c.run("god off"), "god off");
    EXPECT_EQ(c.run("flag lives_infinite on"), "lives_infinite on");
    EXPECT_TRUE(c.flag("lives_infinite"));
    EXPECT_EQ(c.run("flag lives_infinite"), "lives_infinite off") << "no on/off switches it";
    EXPECT_EQ(c.run("timescale 2"), "no game running");
    c.setFlag("lives_infinite", false);
    c.clear();
}

// ~ opens it, typing and Enter run a line, Esc closes it; while open it takes the keys (the game hears none),
// closed it takes none.
TEST(DevConsole, TheModuleOpensOnTildeAndTakesTheKeysWhileOpen) {
    using khy::EventType;
    using khy::InputEvent;
    using khy::Key;
    DevConsole& c = DevConsole::get();
    khy::DevConsoleModule m;
    khy::DevConsoleModule::addBuiltIns(nullptr);
    auto key = [](Key k, uint16_t mods = 0) {
        InputEvent e;
        e.type = EventType::KeyDown;
        e.key = k;
        e.mods = mods;
        return e;
    };
    auto text = [](const std::string& t) {
        InputEvent e;
        e.type = EventType::TextInput;
        e.text = t;
        return e;
    };
    EXPECT_FALSE(m.handle(key(Key::W))) << "closed: the game gets its keys";
    EXPECT_FALSE(m.handle(key(Key::Grave))) << "the key alone is the demo panel's (task 218-9)";
    EXPECT_TRUE(m.handle(key(Key::Grave, static_cast<uint16_t>(khy::Mod::Shift))));
    EXPECT_TRUE(c.open());
    EXPECT_TRUE(m.handle(text("~"))) << "the ~ that opened it is not typed";
    EXPECT_EQ(m.line(), "");
    EXPECT_TRUE(m.handle(text("go")));
    EXPECT_TRUE(m.handle(key(Key::Tab)));
    EXPECT_EQ(m.line(), "god ");
    EXPECT_TRUE(m.handle(key(Key::W))) << "open: the game hears no keys";
    EXPECT_TRUE(m.handle(key(Key::Return)));
    EXPECT_EQ(m.line(), "");
    EXPECT_TRUE(c.flag("god"));
    EXPECT_TRUE(m.handle(key(Key::Up)));
    EXPECT_EQ(m.line(), "god");
    EXPECT_TRUE(m.handle(key(Key::Backspace)));
    EXPECT_EQ(m.line(), "go");
    EXPECT_TRUE(m.handle(key(Key::Escape)));
    EXPECT_FALSE(c.open());
    EXPECT_FALSE(m.handle(text("x")));
    c.setFlag("god", false);
    c.clear();
}

// A game's own commands from Lua: console.command runs its function with the words, shows what it returns, and a
// reloaded script takes its command with it. console.flag reads a switch; ConsoleFlag tells the scripts.
TEST(DevConsole, LuaGamesAddTheirOwnCommandsAndReadFlags) {
    khy::ScriptVM vm;
    DevConsole c;
    khy::bindDevConsole(vm, c);
    const std::string game = R"(
lives = 3
console.command("lives", "Sets the lives: lives 99", function(args)
  lives = tonumber(args[1]) or 99
  return "lives " .. lives
end)
console.command("max_level", function() level = 50 end)
heard = ""
hook.Add("ConsoleFlag", "game", function(name, on) heard = heard .. name .. tostring(on) end)
)";
    ASSERT_TRUE(vm.runString(game, "game.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    ASSERT_TRUE(c.has("lives"));
    EXPECT_EQ(c.commands().at("lives").help, "Sets the lives: lives 99");
    EXPECT_EQ(c.commands().at("lives").owner, "lua:game.lua");
    c.run("lives 42");
    EXPECT_EQ(c.log().back(), "lives 42") << "what the function returned is shown";
    ASSERT_TRUE(vm.runString("assert(lives == 42)", "game.lua"));
    c.run("max_level");
    ASSERT_TRUE(vm.runString("assert(level == 50)", "game.lua"));
    c.setFlag("infinite_health", true);
    ASSERT_TRUE(vm.runString("assert(console.flag('infinite_health') == true and heard == 'infinite_healthtrue', heard)", "game.lua"));
    ASSERT_TRUE(vm.runString("assert(console.run('lives 7') == '') assert(lives == 7)", "game.lua"));
    // The built-in lua command runs a line in the game.
    c.run("lua lives = 1000");
    ASSERT_TRUE(vm.runString("assert(lives == 1000)", "game.lua"));
    c.run("lua name = \"two  words\"");
    ASSERT_TRUE(vm.runString("assert(name == 'two  words', name)", "game.lua")) << "the line runs as typed, quotes and spaces kept";
    // Reloading the script removes what it added (the hook and, through the owner, the command).
    vm.unload("game.lua");
    c.removeOwner("lua:game.lua"); // ScriptModule's onUnload does this
    EXPECT_FALSE(c.has("lives"));
    EXPECT_TRUE(c.has("lua")) << "the engine's own stay";
    c.removeOwnersStartingWith("lua:");
    c.setFlagListener({});
}

// G355: a frame over the limit gets one line naming the slowest module calls of that frame, or the time outside
// the modules when that was most of it; quick frames, the first loading frames and a switched-off log say nothing.
TEST(HitchLog, NamesWhatMadeAFrameSlow) {
    khy::HitchLog h;
    h.skipFrames = 2;
    auto mod = [](const char* n, double ms) {
        khy::Profiler::ModuleStat s;
        s.name = n;
        s.lastMs = ms;
        return s;
    };
    const std::vector<khy::Profiler::ModuleStat> slowPhysics = { mod("Render.render", 4.0), mod("Physics.update", 21.5), mod("Audio.update", 0.3),
                                                                 mod("Scripts.update", 2.0), mod("Ui.renderUi", 1.0) };
    EXPECT_EQ(h.frame(40.0, slowPhysics), nullptr) << "switched off";
    h.on = true;
    EXPECT_EQ(h.frame(40.0, slowPhysics), nullptr) << "a loading frame";
    const khy::HitchLog::Hitch* a = h.frame(30.0, slowPhysics);
    ASSERT_NE(a, nullptr);
    ASSERT_EQ(a->top.size(), 3u);
    EXPECT_EQ(a->top[0].first, "Physics.update");
    EXPECT_EQ(a->top[1].first, "Render.render");
    EXPECT_EQ(a->top[2].first, "Scripts.update");
    EXPECT_NEAR(a->outsideMs, 30.0 - 28.8, 1e-9);
    EXPECT_EQ(a->text, "hitch 30.0 ms (limit 16.7): Physics.update 21.5 ms, Render.render 4.0 ms, Scripts.update 2.0 ms, 1.2 ms outside the modules");
    EXPECT_EQ(h.frame(12.0, slowPhysics), nullptr) << "a quick frame";
    const khy::HitchLog::Hitch* b = h.frame(60.0, { mod("Render.render", 3.0) });
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->text, "hitch 60.0 ms (limit 16.7): 57.0 ms outside the engine's modules (GPU wait, the OS or the window), Render.render 3.0 ms");
    EXPECT_EQ(h.count(), 2);
    EXPECT_EQ(h.recent().size(), 2u);
}

// The console command switches it, sets the limit and lists the last hitches.
TEST(HitchLog, TheConsoleCommandSwitchesItAndSetsTheLimit) {
    khy::DevConsoleModule m;
    m.hitches().skipFrames = 0;
    EXPECT_EQ(m.hitchesCommand({ "33" }), "hitches on: frames over 33.0 ms get a line (0 so far)");
    EXPECT_TRUE(m.hitches().on);
    EXPECT_EQ(m.hitches().frame(20.0, {}), nullptr) << "under the new limit";
    ASSERT_NE(m.hitches().frame(50.0, {}), nullptr);
    EXPECT_EQ(m.hitchesCommand({}), "hitches on: frames over 33.0 ms get a line (1 so far)\nhitch 50.0 ms (limit 33.0): 50.0 ms outside the engine's modules (GPU wait, the OS or the window)");
    EXPECT_EQ(m.hitchesCommand({ "off" }), "hitches off");
    EXPECT_FALSE(m.hitches().on);
    EXPECT_EQ(m.hitchesCommand({ "fast" }), "hitches wants a limit in ms (hitches 33), or off");
}

// G358: what a line printed, for the live link's "console" answer, even once the log has dropped its oldest lines.
TEST(DevConsole, PrintedCountsLinesPastTheEndOfTheLog) {
    DevConsole c;
    for (int i = 0; i < 250; ++i) c.print("line " + std::to_string(i));
    EXPECT_EQ(c.log().size(), 200u) << "the log keeps the last 200";
    const uint64_t before = c.printed();
    c.add("two", "", [](const std::vector<std::string>&) { return std::string("a\nb"); });
    c.run("two");
    EXPECT_EQ(c.printed() - before, 3u) << "> two, a, b";
    EXPECT_EQ(c.log().back(), "b");
    EXPECT_EQ(c.printed(), 253u);
}

// G356: a trailer move goes from a to b eased in and out (slow at both ends, no jolt), turns the short way round,
// ends holding on b, and won't start until both ends are marked.
TEST(TrailerMove, EasesFromAToBTheShortWayRound) {
    khy::TrailerMove m;
    EXPECT_FALSE(m.play(4.0f)) << "no marks yet";
    khy::Camera ca;
    ca.position = { 0.0f, 2.0f, 0.0f };
    ca.target = { 0.0f, 2.0f, -10.0f }; // looking down -Z: yaw 0
    ca.fovDegrees = 60.0f;
    khy::Camera cb;
    cb.position = { 10.0f, 4.0f, 0.0f };
    cb.target = { 10.0f - 10.0f * std::sin(glm::radians(20.0f)), 4.0f, -10.0f * std::cos(glm::radians(20.0f)) }; // yaw -20 deg
    cb.fovDegrees = 40.0f;
    m.a = khy::TrailerMark::of(ca);
    m.b = khy::TrailerMark::of(cb);
    EXPECT_NEAR(m.a.yaw, 0.0f, 1e-5f);
    EXPECT_NEAR(m.b.yaw, glm::radians(-20.0f), 1e-4f);
    ASSERT_TRUE(m.play(4.0f));
    const khy::TrailerMark first = m.step(0.1f); // 2.5% of the way in time
    EXPECT_LT(first.position.x, 0.25f * 0.2f) << "eased: far less than 2.5% of the way after 2.5% of the time";
    for (int i = 0; i < 18; ++i) m.step(0.1f);
    const khy::TrailerMark mid = m.step(0.1f); // half way in time
    EXPECT_NEAR(mid.position.x, 5.0f, 1e-3f);
    EXPECT_NEAR(mid.fovDegrees, 50.0f, 1e-3f);
    EXPECT_TRUE(m.playing());
    khy::TrailerMark last;
    for (int i = 0; i < 30; ++i) last = m.step(0.1f);
    EXPECT_FALSE(m.playing());
    EXPECT_NEAR(last.position.x, 10.0f, 1e-4f);
    EXPECT_NEAR(last.yaw, glm::radians(-20.0f), 1e-4f);
    // From 170 degrees to -170 the short way is 20 degrees through 180, not 340 back through 0.
    m.a.yaw = glm::radians(170.0f);
    m.b.yaw = glm::radians(-170.0f);
    EXPECT_NEAR(m.at(0.5f).yaw, glm::radians(180.0f), 1e-4f);
}

// Scenarios (the scenario command, Kees 8 Dec: "one command to test out these scenarios, on the phone, on the
// computer"): the words of "scenario run", a Lua game's scenario that sets its situation up with the words left
// over, and a reloaded script taking its scenarios with it.
TEST(DevConsole, ScenarioRunReadsSecondsCappedAndTheScenariosWords) {
    DevConsole::ScenarioRun r = DevConsole::parseScenarioRun({ "load", "20", "capped", "10", "wheelbarrow" });
    EXPECT_EQ(r.name, "load");
    EXPECT_DOUBLE_EQ(r.seconds, 20.0);
    EXPECT_TRUE(r.capped);
    EXPECT_EQ(r.words, (std::vector<std::string>{ "10", "wheelbarrow" })) << "only the first number is the seconds";
    r = DevConsole::parseScenarioRun({ "load:15", "30" });
    EXPECT_DOUBLE_EQ(r.seconds, 15.0) << "KHY_SCENARIO's name:seconds";
    EXPECT_EQ(r.words, (std::vector<std::string>{ "30" }));
    r = DevConsole::parseScenarioRun({ "raid" });
    EXPECT_DOUBLE_EQ(r.seconds, 10.0);
    EXPECT_FALSE(r.capped);
    EXPECT_TRUE(r.words.empty());
    EXPECT_DOUBLE_EQ(DevConsole::parseScenarioRun({ "x", "5000" }).seconds, 600.0);
    EXPECT_DOUBLE_EQ(DevConsole::parseScenarioRun({ "x:0.2" }).seconds, 1.0);
    EXPECT_TRUE(DevConsole::parseScenarioRun({}).name.empty());
}

TEST(DevConsole, LuaGamesAddScenariosThatSetUpWithTheirWords) {
    khy::ScriptVM vm;
    DevConsole c;
    khy::bindDevConsole(vm, c);
    const std::string game = R"(
loaded = 0
console.scenario("load", "N pieces in the barrow: scenario run load 20 <N>", function(args)
  loaded = tonumber(args[1]) or 10
  return "loaded " .. loaded
end)
console.scenario("bump", function() bumped = true end)
)";
    ASSERT_TRUE(vm.runString(game, "game.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    ASSERT_EQ(c.scenarios().size(), 2u);
    EXPECT_EQ(c.scenarios().at("load").help, "N pieces in the barrow: scenario run load 20 <N>");
    EXPECT_EQ(c.scenarios().at("load").owner, "lua:game.lua");
    EXPECT_FALSE(c.has("load")) << "a scenario is not a command of its own";
    c.scenarios().at("load").start({ "25" });
    EXPECT_EQ(c.log().back(), "loaded 25");
    ASSERT_TRUE(vm.runString("assert(loaded == 25)", "game.lua"));
    c.scenarios().at("bump").start({});
    ASSERT_TRUE(vm.runString("assert(bumped == true)", "game.lua"));
    c.addScenario("engine_one", "", [](const std::vector<std::string>&) { return std::string(); });
    c.addScenario("bad name", "", [](const std::vector<std::string>&) { return std::string(); });
    EXPECT_EQ(c.scenarios().count("bad name"), 0u);
    vm.unload("game.lua");
    c.removeOwner("lua:game.lua");
    EXPECT_EQ(c.scenarios().size(), 1u) << "the script's scenarios go, the engine's stay";
    c.removeOwnersStartingWith("engine");
    EXPECT_TRUE(c.scenarios().empty());
    c.setFlagListener({});
}

TEST(DevConsole, TheScenarioCommandListsAndRefusesWhatItCannotRun) {
    DevConsole& c = DevConsole::get();
    khy::DevConsoleModule m; // no init: no game, only the command's own answers
    EXPECT_NE(m.scenarioCommand({}).find("no scenarios"), std::string::npos);
    c.addScenario("t_list_me", "a test one", [](const std::vector<std::string>&) { return std::string("set up"); }, "test:scenario");
    EXPECT_NE(m.scenarioCommand({ "list" }).find("t_list_me  a test one"), std::string::npos);
    EXPECT_NE(m.scenarioCommand({ "run", "nope" }).find("no scenario nope"), std::string::npos);
    EXPECT_NE(m.scenarioCommand({ "run", "t_list_me" }).find("no game"), std::string::npos);
    EXPECT_NE(m.scenarioCommand({ "go" }).find("scenario run <name>"), std::string::npos);
    c.removeOwner("test:scenario");
}
