// process.* in Lua (khy/ScriptProcess.h, docs/PROCESS.md): load, run, zones as Area events, steps, hooks.
#include "TestEnv.h"
#include "khy/ScriptProcess.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptZones.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <filesystem>
#include <fstream>

using namespace khy;
namespace fs = std::filesystem;

namespace {

double globalNumber(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}
std::string lastError(const ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
}

// start -> area "goal" -> do "cheer" -> collect 2 coins -> win
const char* kGame = R"({"gpmn":1,"name":"t","process":{"nodes":[
  {"id":"s","kind":"start"},{"id":"a","kind":"area","zone":"goal"},{"id":"d","kind":"do","call":"cheer"},
  {"id":"c","kind":"collect","item":"coin","count":2},{"id":"w","kind":"win"}],
 "edges":[{"from":"s","to":"a"},{"from":"a","to":"d"},{"from":"d","to":"c"},{"from":"c","to":"w"}]}})";

// no way to the end
const char* kBroken = R"({"gpmn":1,"name":"b","process":{"nodes":[{"id":"s","kind":"start"},{"id":"w","kind":"win"}],"edges":[]}})";

struct Fixture {
    fs::path dir = khy_test::tempRoot() / "khy_test_script_process";
    ScriptVM vm;
    ScriptZones zones;
    ScriptProcess proc;
    std::vector<ZoneSubject> subjects;
    Fixture() {
        fs::remove_all(dir);
        write(dir / "good.json", kGame);
        write(dir / "broken.json", kBroken);
        proc.setFolder(dir.string());
        zones.bind(vm);
        proc.bind(vm, zones);
        vm.onUnload = [this](const std::string& source) { proc.release(source); zones.release(source); };
    }
    ~Fixture() { fs::remove_all(dir); }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    void frame(glm::vec3 playerAt) {
        subjects.clear();
        subjects.push_back({ "player", 1, playerAt });
        zones.tracked(vm, subjects);
        zones.update(1.0f / 60.0f, vm, subjects);
        proc.update(1.0f / 60.0f, vm);
    }
};

} // namespace

TEST(ScriptProcess, ARunningDiagramReachesItsEndThroughZonesStepsAndSignals) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
      cheered, entered, ended = 0, 0, ""
      p = process.load("good.json")
      process.onStep(p, function(kind, s) if s.call == "cheer" then cheered = cheered + 1 end return true end)
      zone.add{ name = "goal", pos = Vec(0, 1, 0), size = Vec(2, 2, 2) }
      hook.Add("ProcessEnter", "t", function(e) entered = entered + 1 end)
      hook.Add("ProcessEnd", "t", function(e) ended = e.outcome end)
      started = process.start(p)
    )")) << lastError(f.vm);
    f.frame({ 20, 0, 0 });
    ASSERT_TRUE(f.run("waitingOn = process.tokens(p)[1]")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "waitingOn"), "a");
    f.frame({ 0, 1, 0 }); // the player walks into the goal
    ASSERT_TRUE(f.run("waitingOn = process.tokens(p)[1]")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "waitingOn"), "c");
    EXPECT_EQ(globalNumber(f.vm, "cheered"), 1);
    ASSERT_TRUE(f.run("process.signal(p, 'collect', 'coin', 2)")) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalString(f.vm, "ended"), "win");
    EXPECT_GE(globalNumber(f.vm, "entered"), 4);
    ASSERT_TRUE(f.run("done = process.outcome(p)")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "done"), "win");
}

TEST(ScriptProcess, ADiagramThatCannotBeFinishedIsRefusedInPlainWords) {
    Fixture f;
    ASSERT_TRUE(f.run("p, why = process.load('broken.json')")) << lastError(f.vm);
    EXPECT_EQ(globalNumber(f.vm, "p"), 0);
    EXPECT_FALSE(globalString(f.vm, "why").empty());
    ASSERT_TRUE(f.run("q, why2 = process.load('../outside.json')")) << lastError(f.vm);
    EXPECT_NE(globalString(f.vm, "why2").find("inside the game's folder"), std::string::npos);
}

TEST(ScriptProcess, AFailedStepTakesTheRecoverPathAndStateSavesAndRestores) {
    Fixture f;
    write(f.dir / "recover.json", R"({"gpmn":1,"name":"r","process":{"nodes":[
      {"id":"s","kind":"start"},{"id":"d","kind":"do","call":"x"},{"id":"w","kind":"win"},{"id":"l","kind":"lose"}],
      "edges":[{"from":"s","to":"d"},{"from":"d","to":"w"},{"from":"d","to":"l","recover":true,"on":"error"}]}})");
    ASSERT_TRUE(f.run(R"(
      p = process.load("recover.json")
      process.onStep(p, function() return false, "no luck" end)
      process.start(p)
      out = process.outcome(p)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "out"), "lose");
    ASSERT_TRUE(f.run(R"(
      q = process.load("good.json")
      process.start(q)
      process.fact(q, "score", 5)
      text = process.save(q)
      r = process.load("good.json")
      ok = process.restore(r, text)
      score = process.fact(r, "score")
      at = process.tokens(r)[1]
    )")) << lastError(f.vm);
    EXPECT_EQ(globalNumber(f.vm, "score"), 5);
    EXPECT_EQ(globalString(f.vm, "at"), "a");
}

TEST(ScriptProcess, WrongCallsSayWhatIsWrongAndAUnloadedScriptsDiagramsGo) {
    Fixture f;
    EXPECT_FALSE(f.run("process.start(99)"));
    EXPECT_NE(lastError(f.vm).find("no process 99"), std::string::npos) << lastError(f.vm);
    ASSERT_TRUE(f.run("p = process.load('good.json')", "game")) << lastError(f.vm);
    EXPECT_EQ(f.proc.ids().size(), 1u);
    f.vm.unload("game");
    EXPECT_TRUE(f.proc.ids().empty());
}
