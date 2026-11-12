// The editor shell, phase 1 (kke/EditorShell.h, docs/EDITOR.md "The shell"):
// the command palette's matching and commands, the editor's settings file,
// the scene tree's grouping, and the log store behind Problems and Output
// (kke/Log.h).

#include "kke/EditorShell.h"
#include "kke/Log.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace kke;
using editor::fuzzyScore;

TEST(EditorShell, FuzzyScoreMatchesInOrderIgnoringCase) {
    EXPECT_EQ(fuzzyScore("", "anything"), 0);
    EXPECT_GE(fuzzyScore("prob", "View: Show Problems"), 1);
    EXPECT_GE(fuzzyScore("PROB", "View: Show Problems"), 1);
    EXPECT_GE(fuzzyScore("vsp", "View: Show Problems"), 1); // word starts
    EXPECT_EQ(fuzzyScore("xyz", "View: Show Problems"), -1);
    EXPECT_EQ(fuzzyScore("bp", "Problems"), -1); // out of order
}

TEST(EditorShell, FuzzyScorePrefersStartsWordsAndRuns) {
    // At the start beats in the middle; a word start beats inside a word.
    EXPECT_GT(fuzzyScore("out", "Output"), fuzzyScore("out", "Layout"));
    EXPECT_GT(fuzzyScore("sb", "Side Bar"), fuzzyScore("sb", "Subsurface"));
    // A shorter text wins a tie.
    EXPECT_GT(fuzzyScore("problems", "Problems"), fuzzyScore("problems", "Problems: Clear Problems Now"));
}

TEST(EditorShell, CommandsRunOnlyWhenEnabledAndSearchRanks) {
    editor::Commands cmds;
    int ran = 0;
    bool enabled = false;
    cmds.add({ "view.problems", "View", "Show Problems", "Ctrl+Shift+M", {}, "Shows problems.", [&] { ++ran; }, {} });
    cmds.add({ "run.step", "Run", "Step One Frame", "", {}, "Steps.", [&] { ran += 10; }, [&] { return enabled; } });
    cmds.add({ "view.output", "View", "Show Output", "", {}, "Shows output.", [&] { ran += 100; }, {} });
    EXPECT_TRUE(cmds.run("view.problems"));
    EXPECT_EQ(ran, 1);
    EXPECT_FALSE(cmds.run("run.step")); // disabled
    EXPECT_FALSE(cmds.run("nope"));
    enabled = true;
    EXPECT_TRUE(cmds.run("run.step"));
    EXPECT_EQ(ran, 11);
    // Same id replaces.
    cmds.add({ "view.output", "View", "Show the Output", "", {}, "Shows output.", [&] { ran += 1000; }, {} });
    EXPECT_EQ(cmds.all().size(), 3u);
    EXPECT_EQ(cmds.find("view.output")->title, "Show the Output");
    // No query: the order they were added. A query: best first.
    std::vector<const editor::Command*> all = cmds.search("");
    ASSERT_EQ(all.size(), 3u);
    EXPECT_EQ(all[0]->id, "view.problems");
    std::vector<const editor::Command*> hits = cmds.search("step");
    ASSERT_FALSE(hits.empty());
    EXPECT_EQ(hits[0]->id, "run.step");
    hits = cmds.search("view out");
    ASSERT_FALSE(hits.empty());
    EXPECT_EQ(hits[0]->id, "view.output");
    EXPECT_TRUE(cmds.search("qqq").empty());
}

TEST(EditorShell, PrefsRoundTripAndForgiveBadFiles) {
    editor::Prefs p;
    EXPECT_EQ(p.textFace, editor::Prefs::TextFace::Inter); // easy to read by default
    EXPECT_NEAR(p.budgetMs, 16.67f, 0.01f);
    EXPECT_EQ(p.theme, "kk"); // the engine's own look by default
    p.theme = "retro";
    p.textFace = editor::Prefs::TextFace::FiraCode;
    p.strict = true;
    p.pauseOnError = true;
    p.budgetMs = 8.3f;
    p.showSideBar = false;
    p.activity = 2;
    p.grid = false;
    p.snap = true;
    p.snapMove = 0.25f;
    p.snapAngle = 5.0f;
    p.snapScale = 0.5f;
    p.flySpeed = 20.0f;
    editor::Prefs back;
    ASSERT_TRUE(editor::Prefs::fromJson(p.toJson(), back));
    EXPECT_EQ(back.textFace, editor::Prefs::TextFace::FiraCode);
    EXPECT_EQ(back.theme, "retro");
    EXPECT_TRUE(back.strict);
    EXPECT_TRUE(back.pauseOnError);
    EXPECT_NEAR(back.budgetMs, 8.3f, 1e-4f);
    EXPECT_FALSE(back.showSideBar);
    EXPECT_EQ(back.activity, 2);
    EXPECT_FALSE(back.grid);
    EXPECT_TRUE(back.snap);
    EXPECT_FLOAT_EQ(back.snapMove, 0.25f);
    EXPECT_FLOAT_EQ(back.snapAngle, 5.0f);
    EXPECT_FLOAT_EQ(back.snapScale, 0.5f);
    EXPECT_FLOAT_EQ(back.flySpeed, 20.0f);
    // Missing keys keep their defaults, wrong types are ignored, values are clamped.
    editor::Prefs partial;
    ASSERT_TRUE(editor::Prefs::fromJson(R"({"strict": "yes", "budgetMs": 0, "activity": 99, "textFace": "NotoSans", "theme": 5, "snapAngle": 0, "flySpeed": 1e9})", partial));
    EXPECT_FALSE(partial.strict);
    EXPECT_FLOAT_EQ(partial.budgetMs, 1.0f);
    EXPECT_EQ(partial.activity, 15);
    EXPECT_EQ(partial.textFace, editor::Prefs::TextFace::NotoSans);
    EXPECT_EQ(partial.theme, "kk"); // a number is no theme
    EXPECT_FLOAT_EQ(partial.snapAngle, 0.1f);
    EXPECT_FLOAT_EQ(partial.flySpeed, 400.0f);
    EXPECT_TRUE(partial.grid); // missing: the default
    // Not an object: false, a reason, and `out` untouched.
    editor::Prefs untouched;
    untouched.strict = true;
    std::string error;
    EXPECT_FALSE(editor::Prefs::fromJson("[1, 2", untouched, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(untouched.strict);
}

TEST(EditorShell, TreeGroupsRowsUnderTheRoot) {
    const std::vector<editor::TreeRow> rows = {
        { "Camera", "Camera", true }, { "Lights", "Sun", false }, { "Models", "crate #1", false },
        { "Lights", "Light 1", false }, { "Models", "crate #2", false },
    };
    const std::vector<editor::TreeNode> nodes = editor::buildTree("My Game", rows);
    ASSERT_FALSE(nodes.empty());
    EXPECT_EQ(nodes[0].label, "My Game");
    EXPECT_EQ(nodes[0].row, -1);
    ASSERT_EQ(nodes[0].children.size(), 3u); // Camera (alone, as itself), Lights, Models
    const editor::TreeNode& camera = nodes[size_t(nodes[0].children[0])];
    EXPECT_EQ(camera.label, "Camera");
    EXPECT_EQ(camera.row, 0);
    EXPECT_EQ(camera.depth, 1);
    const editor::TreeNode& lights = nodes[size_t(nodes[0].children[1])];
    EXPECT_EQ(lights.label, "Lights");
    EXPECT_EQ(lights.row, -1);
    ASSERT_EQ(lights.children.size(), 2u);
    EXPECT_EQ(nodes[size_t(lights.children[0])].label, "Sun");
    EXPECT_EQ(nodes[size_t(lights.children[1])].label, "Light 1");
    EXPECT_EQ(nodes[size_t(lights.children[1])].row, 3);
    EXPECT_EQ(nodes[size_t(lights.children[1])].depth, 2);
    const editor::TreeNode& models = nodes[size_t(nodes[0].children[2])];
    EXPECT_EQ(models.children.size(), 2u);
    // Parents come before their children.
    for (size_t i = 0; i < nodes.size(); ++i)
        for (int c : nodes[i].children) EXPECT_GT(size_t(c), i);
    EXPECT_EQ(editor::buildTree("Empty", {}).size(), 1u);
}

TEST(EditorLog, ParseLocationFindsFileAndLine) {
    std::string file;
    int line = 0;
    EXPECT_TRUE(log::parseLocation("scripts/level.lua:12: attempt to index a nil value", &file, &line));
    EXPECT_EQ(file, "scripts/level.lua");
    EXPECT_EQ(line, 12);
    EXPECT_TRUE(log::parseLocation("error in hud.rml:3 near <div>", &file, &line));
    EXPECT_EQ(file, "hud.rml");
    EXPECT_EQ(line, 3);
    EXPECT_FALSE(log::parseLocation("[string \"console\"]:1: boom", &file, &line));
    EXPECT_FALSE(log::parseLocation("frame took 12:30 minutes", &file, &line)); // no file name
    EXPECT_FALSE(log::parseLocation("no location here", &file, &line));
}

namespace {
// The store fills on the logging thread: wait (at most two seconds) for a message to land.
bool waitForSeq(uint64_t seq) {
    for (int i = 0; i < 2000 && log::lastSeq() < seq; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return log::lastSeq() >= seq;
}
} // namespace

TEST(EditorLog, StoreKeepsMessagesAndCountsProblemsOnce) {
    log::clearProblems();
    const uint64_t before = log::lastSeq();
    auto logger = log::get("ShellTest");
    logger->info("hello from the shell test");
    logger->warn("a repeated warning");
    logger->warn("a repeated warning");
    logger->error("level.lua:7: a script error");
    ASSERT_TRUE(waitForSeq(before + 4));

    const std::vector<log::Entry> entries = log::entriesSince(before);
    ASSERT_GE(entries.size(), 4u);
    EXPECT_EQ(entries[0].text, "hello from the shell test");
    EXPECT_EQ(entries[0].module, "ShellTest");
    EXPECT_EQ(entries[0].level, spdlog::level::info);
    for (size_t i = 1; i < entries.size(); ++i) EXPECT_GT(entries[i].seq, entries[i - 1].seq);
    EXPECT_TRUE(log::entriesSince(log::lastSeq()).empty());

    std::vector<log::Problem> mine;
    for (const log::Problem& p : log::problems())
        if (p.module == "ShellTest") mine.push_back(p);
    ASSERT_EQ(mine.size(), 2u); // the warning once, counted twice; the error
    EXPECT_EQ(mine[0].text, "a repeated warning");
    EXPECT_EQ(mine[0].count, 2u);
    EXPECT_EQ(mine[0].level, spdlog::level::warn);
    EXPECT_EQ(mine[1].level, spdlog::level::err);
    EXPECT_EQ(mine[1].file, "level.lua");
    EXPECT_EQ(mine[1].line, 7);
    const log::ProblemCounts c = log::problemCounts();
    EXPECT_GE(c.warnings, 1u);
    EXPECT_GE(c.errors, 1u);
    EXPECT_GE(c.total, 3u);
    const std::vector<std::string> modules = log::modulesSeen();
    EXPECT_NE(std::find(modules.begin(), modules.end(), "ShellTest"), modules.end());

    log::clearProblems();
    EXPECT_TRUE(log::problems().empty());
    EXPECT_EQ(log::problemCounts().errors + log::problemCounts().warnings, 0u);
    EXPECT_FALSE(log::entriesSince(before).empty()); // Output keeps its messages
}
