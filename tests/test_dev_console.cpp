// The developer console (khy/DevConsole.h, Kees 6 Dec): commands, typed lines, Tab, history, flags; the module's
// keys; and the games' own commands from Lua (khy/ScriptConsole.h).
#include "khy/DevConsole.h"
#include "khy/ScriptConsole.h"
#include "khy/ScriptVM.h"
#include "khy/modules/DevConsoleModule.h"

#include <gtest/gtest.h>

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
