// Task 209h: Break the City (games/break_the_city), the game made only from a process diagram, and the
// mini-game launcher's list of such games (engine/src/ProjectList.h processGames).
#include "TestEnv.h"
#include "../engine/src/ProjectList.h"
#include "khy/Process.h"
#include "khy/ProcessRun.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <system_error>

using namespace khy;
namespace fs = std::filesystem;

namespace {

Process load(const char* file) {
    std::ifstream in(fs::path(KHY_SOURCE_DIR) / "games/break_the_city" / file);
    std::stringstream text;
    text << in.rdbuf();
    Process p;
    std::string error;
    EXPECT_TRUE(Process::fromJson(nlohmann::json::parse(text.str()), p, &error)) << error;
    return p;
}

// What games/break_the_city/scripts/game.lua does for the diagram, without a world: the city is made, the
// player is put back on the street.
struct CityHost : ProcessHost {
    int cities = 0, respawns = 0;
    bool step(const ProcessNode& n, std::string* error) override {
        const std::string what = n.settings.value("what", std::string()), call = n.settings.value("call", std::string());
        if (n.kind == ProcessKind::Generate && what == "city") { ++cities; return true; }
        if (n.kind == ProcessKind::Do && call == "respawn") { ++respawns; return true; }
        *error = "no such step";
        return false;
    }
};

} // namespace

TEST(BreakTheCity, TheGameCanBeFinished) {
    const Process p = load("process.gpmn.json");
    for (const ProcessProblem& problem : p.validate()) ADD_FAILURE() << problem.code << ": " << problem.message;
    EXPECT_TRUE(p.ok());
}

TEST(BreakTheCity, TheBrokenCopyIsRefusedInWordsAChildCanRead) {
    // The clock and the goal race (First), then wait for each other (All): only one of them ever arrives.
    const Process p = load("process-broken.gpmn.json");
    EXPECT_FALSE(p.ok());
    bool said = false;
    for (const ProcessProblem& problem : p.validate()) {
        if (problem.severity != ProcessSeverity::Error) continue;
        said = true;
        EXPECT_FALSE(problem.message.empty());
        EXPECT_EQ(problem.message.find("ProcessKind"), std::string::npos); // plain words, no code names
        std::cout << "  broken copy: [" << problem.code << "] " << problem.message << "\n";
    }
    EXPECT_TRUE(said);
}

TEST(BreakTheCity, ABotRunWinsAfterAFallWithoutLosingTheBuildingsDown) {
    const Process p = load("process.gpmn.json");
    CityHost host;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    EXPECT_EQ(host.cities, 1);
    const int buildings = 9;
    run.update(10.0);
    run.signal("destroy", "buildings", 1, buildings);
    run.signal("destroy", "buildings", 1, buildings);
    run.fail("die"); // off the edge of the city
    EXPECT_EQ(host.respawns, 1);
    EXPECT_TRUE(run.running());
    run.update(30.0);
    run.signal("destroy", "buildings", 1, buildings);
    run.signal("destroy", "buildings", 1, buildings); // 4 of 9: under half
    EXPECT_TRUE(run.running());
    run.signal("destroy", "buildings", 1, buildings); // 5 of 9
    EXPECT_EQ(run.outcome(), "win");
}

TEST(BreakTheCity, TheClockWinsWhenTheCityStands) {
    const Process p = load("process.gpmn.json");
    CityHost host;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    run.signal("destroy", "buildings", 2, 9);
    run.update(179.0);
    EXPECT_TRUE(run.running());
    run.update(1.0);
    EXPECT_EQ(run.outcome(), "lose");
}

TEST(BreakTheCity, TheLauncherListsProcessGamesThatCanBeFinishedFirst) {
    const fs::path root = khy_test::tempRoot() / ("khy_process_games_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const fs::path src = fs::path(KHY_SOURCE_DIR) / "games/break_the_city";
    for (const char* name : { "zz_city", "aa_broken", "plain" }) {
        fs::create_directories(root / "games" / name);
        std::ofstream(root / "games" / name / "game.json") << R"({"title": ")" << name << R"(", "host": "starter_game"})";
    }
    fs::create_directories(root / "demos");
    fs::copy_file(src / "process.gpmn.json", root / "games/zz_city/process.gpmn.json");
    fs::copy_file(src / "process-broken.gpmn.json", root / "games/aa_broken/process.gpmn.json");

    const auto games = projects::processGames(projects::list(root, root / "bin"));
    ASSERT_EQ(games.size(), 2u); // "plain" has no diagram
    EXPECT_EQ(games[0].name, "zz_city");
    EXPECT_TRUE(games[0].processOk);
    EXPECT_TRUE(games[0].processProblem.empty());
    EXPECT_EQ(games[1].name, "aa_broken");
    EXPECT_FALSE(games[1].processOk);
    EXPECT_FALSE(games[1].processProblem.empty());

    // The real game is in the engine's own list too.
    bool found = false;
    for (const projects::Project& g : projects::processGames(projects::list(KHY_SOURCE_DIR, fs::path(KHY_SOURCE_DIR) / "bin")))
        if (g.name == "break_the_city") found = g.processOk;
    EXPECT_TRUE(found);
    std::error_code ec;
    fs::remove_all(root, ec);
}
