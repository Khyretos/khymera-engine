// The editor shell, phase 1 (khy/EditorShell.h, docs/EDITOR.md "The shell"):
// the command palette's matching and commands, the editor's settings file,
// the scene tree's grouping, and the log store behind Problems and Output
// (khy/Log.h).

#include "TestEnv.h"
#include "khy/EditorShell.h"
#include "khy/Log.h"

#include <gtest/gtest.h>

#include <cmath>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

using namespace khy;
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

// Task 150: the side panels follow the window's width as shares, and the game
// view in the middle keeps at least half of it. Font size 16: a side panel's
// narrowest is 15 font sizes, 240 px; the inspector's 21, 336 px (G935).
TEST(EditorShell, PanelsFitTheWindowAndTheGameViewKeepsHalf) {
    const editor::Prefs d;
    const auto fit = [&](float w, float l = 0.2f, float r = 0.24f, bool was = false, bool hasL = true, bool hasR = true) {
        return editor::fitPanels(l, r, d.panelBottom, w, 2104.0f, 16.0f, hasL, hasR, was);
    };
    // The three widths the pictures use, with the default shares: the panels scale with the window.
    for (float w : { 2560.0f, 1900.0f, 1280.0f }) {
        const editor::PanelFit f = fit(w);
        EXPECT_FALSE(f.tabbed) << w;
        EXPECT_NEAR(f.left, w * 0.2f, 1.0f) << w;
        EXPECT_NEAR(f.right, std::max(w * 0.24f, 336.0f), 1.0f) << w; // 1280: its share (307) is under its narrowest
        EXPECT_GE(w - f.left - f.right, w * editor::kGameMinShare) << w;
    }
    // What soucouyant showed: panels sized for a 3840 px window kept their
    // pixels at 1900 and left the game about 190 px. As shares that big they
    // are held to their limit, and the two share what the game leaves.
    const editor::PanelFit wide = fit(1900.0f, 0.45f, 0.5f);
    EXPECT_FLOAT_EQ(wide.left + wide.right, 950.0f);
    EXPECT_FLOAT_EQ(wide.left, 475.0f); // both at the 35% limit before sharing: half each
    EXPECT_GE(1900.0f - wide.left - wide.right, 950.0f);
    // One panel never takes more than 35% of the width, nor less than its narrowest.
    EXPECT_FLOAT_EQ(fit(2560.0f, 0.6f, 0.05f).left, 896.0f);
    EXPECT_FLOAT_EQ(fit(2560.0f, 0.6f, 0.05f).right, 336.0f);
    // Sharing the budget never squeezes one below its narrowest: the other gives way.
    const editor::PanelFit lop = fit(1200.0f, 0.05f, 0.6f);
    EXPECT_FALSE(lop.tabbed);
    EXPECT_FLOAT_EQ(lop.left, 240.0f);
    EXPECT_FLOAT_EQ(lop.right, 360.0f);
    // Too narrow for two panels next to the game (240 + 336 > 350): the
    // inspector becomes a tab beside the scene tree, and the one place is as
    // wide as the inspector needs.
    const editor::PanelFit narrow = fit(700.0f);
    EXPECT_TRUE(narrow.tabbed);
    EXPECT_FLOAT_EQ(narrow.left, 336.0f);
    EXPECT_FLOAT_EQ(narrow.right, 0.0f);
    // It stays tabbed until both fit with 15% to spare (no flipping at the edge): 576 px, 662 with the spare.
    EXPECT_FALSE(fit(1200.0f).tabbed);
    EXPECT_TRUE(fit(1200.0f, 0.2f, 0.24f, true).tabbed);
    EXPECT_FALSE(fit(1340.0f, 0.2f, 0.24f, true).tabbed);
    // A hidden side gets nothing, and one panel alone never tabs.
    const editor::PanelFit noTree = fit(700.0f, 0.2f, 0.24f, false, false, true);
    EXPECT_FALSE(noTree.tabbed);
    EXPECT_FLOAT_EQ(noTree.left, 0.0f);
    EXPECT_FLOAT_EQ(noTree.right, 336.0f); // its share (168) is under its narrowest
    // The bottom panel: its share of the height, between 6 font sizes and 60%.
    EXPECT_FLOAT_EQ(fit(1900.0f).bottom, std::round(2104.0f * 0.3f));
    EXPECT_FLOAT_EQ(editor::fitPanels(0.2f, 0.24f, 0.9f, 1900.0f, 1000.0f, 16.0f, true, true, false).bottom, 600.0f);
    EXPECT_FLOAT_EQ(editor::fitPanels(0.2f, 0.24f, 0.05f, 1900.0f, 1000.0f, 16.0f, true, true, false).bottom, 96.0f);
    // Shares as Prefs keeps them.
    EXPECT_FLOAT_EQ(editor::panelShare(380.0f, 1900.0f), 0.2f);
    EXPECT_FLOAT_EQ(editor::panelShare(5000.0f, 1900.0f), 0.6f);
    EXPECT_FLOAT_EQ(editor::panelShare(10.0f, 0.0f), 0.0f);
}

TEST(EditorShell, PrefsRoundTripAndForgiveBadFiles) {
    editor::Prefs p;
    EXPECT_EQ(p.textFace, editor::Prefs::TextFace::Inter); // easy to read by default
    EXPECT_NEAR(p.budgetMs, 16.67f, 0.01f);
    EXPECT_EQ(p.theme, "khymera"); // the engine's own look by default
    p.theme = "classic";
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
    p.viewDistance = 2500.0f; // G1018's Camera settings
    p.lookSpeed = 1.5f;
    p.zoomStep = 0.05f;
    p.glide = 0.3f;
    p.panelLeft = 0.15f;
    p.panelRight = 0.3f;
    p.panelBottom = 0.4f;
    p.iconTheme = "colour";
    p.iconColours = { { "mono", "#E8E0FF" }, { "Orange", "#FFB000" }, { "Nope", "#123456" }, { "Cyan", "teal" } };
    p.density = "compact";
    p.textZoom = 1.4f;
    editor::Prefs back;
    ASSERT_TRUE(editor::Prefs::fromJson(p.toJson(), back));
    EXPECT_EQ(back.textFace, editor::Prefs::TextFace::FiraCode);
    EXPECT_EQ(back.theme, "classic");
    // A file from before Khymera was the default says "kk" only because that was the default then: read as Khymera.
    // Picked since (themeSet), Kreative Kompas stays.
    editor::Prefs old, picked;
    ASSERT_TRUE(editor::Prefs::fromJson(R"({"theme": "kk"})", old));
    EXPECT_EQ(old.theme, "khymera");
    ASSERT_TRUE(editor::Prefs::fromJson(R"({"theme": "kk", "themeSet": true})", picked));
    EXPECT_EQ(picked.theme, "kk");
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
    EXPECT_FLOAT_EQ(back.viewDistance, 2500.0f);
    EXPECT_FLOAT_EQ(back.lookSpeed, 1.5f);
    EXPECT_FLOAT_EQ(back.zoomStep, 0.05f);
    EXPECT_FLOAT_EQ(back.glide, 0.3f);
    EXPECT_FLOAT_EQ(editor::Prefs().viewDistance, 1000.0f); // the standard (Kees 21 Dec)
    EXPECT_FLOAT_EQ(editor::Prefs().glide, 0.0f);           // snappy, as before
    EXPECT_FLOAT_EQ(back.panelLeft, 0.15f);
    EXPECT_FLOAT_EQ(back.panelRight, 0.3f);
    EXPECT_FLOAT_EQ(back.panelBottom, 0.4f);
    EXPECT_EQ(back.iconTheme, "colour");
    EXPECT_EQ(back.iconColours, p.iconColours);
    std::vector<std::string> problems;
    const ui::IconOverrides o = editor::iconOverridesFrom(back, &problems);
    EXPECT_EQ(o.mono, ui::rgba(0xE8, 0xE0, 0xFF));
    ASSERT_EQ(o.tints.size(), 1u);
    EXPECT_EQ(o.tints[0].first, ui::Colour::Orange);
    EXPECT_EQ(problems.size(), 2u); // "Nope" is no theme colour, "teal" no #RRGGBB
    EXPECT_EQ(editor::Prefs().iconTheme, "mono"); // white icons by default (Kees 2026-11-23)
    EXPECT_EQ(back.density, "compact");
    EXPECT_FLOAT_EQ(back.textZoom, 1.4f);
    // Missing keys keep their defaults, wrong types are ignored, values are clamped.
    editor::Prefs partial;
    ASSERT_TRUE(editor::Prefs::fromJson(R"({"strict": "yes", "budgetMs": 0, "activity": 99, "textFace": "NotoSans", "theme": 5, "snapAngle": 0, "flySpeed": 1e9, "viewDistance": 1e9, "lookSpeed": 0, "zoomStep": 2, "glide": -1})", partial));
    EXPECT_FALSE(partial.strict);
    EXPECT_FLOAT_EQ(partial.budgetMs, 1.0f);
    EXPECT_EQ(partial.activity, 15);
    EXPECT_EQ(partial.textFace, editor::Prefs::TextFace::NotoSans);
    EXPECT_EQ(partial.theme, "khymera"); // a number is no theme
    EXPECT_FLOAT_EQ(partial.snapAngle, 0.1f);
    EXPECT_FLOAT_EQ(partial.flySpeed, 400.0f);
    EXPECT_FLOAT_EQ(partial.viewDistance, editor::kMaxViewDistance);
    EXPECT_FLOAT_EQ(partial.lookSpeed, editor::kMinLookSpeed);
    EXPECT_FLOAT_EQ(partial.zoomStep, editor::kMaxZoomStep);
    EXPECT_FLOAT_EQ(partial.glide, 0.0f);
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
        { "Camera", "Camera", true, "" }, { "Lights", "Sun", false, "" }, { "Models", "crate #1", false, "" },
        { "Lights", "Light 1", false, "" }, { "Models", "crate #2", false, "" },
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

// E10 (Kees's b68 review): a row hangs under another row of its group at any depth, whatever its folder; a loop or a
// parent in another group leaves it in its group.
TEST(EditorShell, TreeRowsNestUnderOtherRows) {
    std::vector<editor::TreeRow> rows = {
        { "Models", "car", false, "" }, { "Models", "wheel", false, "Parts" }, { "Models", "bolt", false, "" },
        { "Models", "loopA", false, "" }, { "Models", "loopB", false, "" }, { "Lights", "lamp", false, "" },
    };
    rows[2].parentRow = 1; // bolt under wheel
    rows[1].parentRow = 0; // wheel under car
    rows[3].parentRow = 4;
    rows[4].parentRow = 3; // a loop
    rows[5].parentRow = 0; // another group: not nested
    const std::vector<editor::TreeNode> nodes = editor::buildTree("Game", rows);
    auto nodeOf = [&](int row) {
        for (size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].row == row) return int(i);
        return -1;
    };
    const int car = nodeOf(0), wheel = nodeOf(1), bolt = nodeOf(2);
    ASSERT_GE(car, 0);
    ASSERT_GE(wheel, 0);
    ASSERT_GE(bolt, 0);
    EXPECT_EQ(nodes[size_t(car)].children, std::vector<int>{ wheel });
    EXPECT_EQ(nodes[size_t(wheel)].children, std::vector<int>{ bolt });
    EXPECT_EQ(nodes[size_t(car)].depth, 2);
    EXPECT_EQ(nodes[size_t(wheel)].depth, 3);
    EXPECT_EQ(nodes[size_t(bolt)].depth, 4);
    for (int row : { 3, 4, 5 }) { // each still shown once, right in its group
        const int n = nodeOf(row);
        ASSERT_GE(n, 0) << row;
        EXPECT_EQ(nodes[size_t(n)].depth, 2) << row;
    }
    size_t shown = 0;
    for (const editor::TreeNode& n : nodes) shown += n.row >= 0;
    EXPECT_EQ(shown, rows.size());
    for (size_t i = 0; i < nodes.size(); ++i) // parents before their children still
        for (int c : nodes[i].children) EXPECT_GT(size_t(c), i);
}

// Task 158-3: groups (folders) inside a kind's group, nested by slashes,
// sitting where their first row would; rows without one stay loose.
TEST(EditorShell, TreeFoldersNestRowsInsideTheirGroup) {
    std::vector<editor::TreeRow> rows = {
        { "Models", "hero #1", false, "" }, { "Models", "crate #2", false, "crate" }, { "Models", "tree #3", false, "Town/Park" },
        { "Models", "crate #4", false, "crate" }, { "Models", "bench #5", false, "Town/Park" }, { "Models", "door #6", false, "Town" },
    };
    const std::vector<editor::TreeNode> nodes = editor::buildTree("Game", rows);
    const editor::TreeNode& models = nodes[size_t(nodes[0].children[0])];
    ASSERT_EQ(models.children.size(), 3u); // hero, crate folder, Town folder
    EXPECT_EQ(nodes[size_t(models.children[0])].label, "hero #1");
    const editor::TreeNode& crate = nodes[size_t(models.children[1])];
    EXPECT_TRUE(crate.folder);
    EXPECT_EQ(crate.label, "crate");
    EXPECT_EQ(crate.depth, 2);
    ASSERT_EQ(crate.children.size(), 2u);
    EXPECT_EQ(nodes[size_t(crate.children[1])].row, 3);
    EXPECT_EQ(nodes[size_t(crate.children[1])].depth, 3);
    const editor::TreeNode& town = nodes[size_t(models.children[2])];
    EXPECT_EQ(town.label, "Town");
    ASSERT_EQ(town.children.size(), 2u); // the Park folder, then the door
    const editor::TreeNode& park = nodes[size_t(town.children[0])];
    EXPECT_TRUE(park.folder);
    EXPECT_EQ(park.label, "Park");
    EXPECT_EQ(park.depth, 3);
    ASSERT_EQ(park.children.size(), 2u);
    EXPECT_EQ(nodes[size_t(park.children[1])].label, "bench #5");
    EXPECT_EQ(nodes[size_t(park.children[1])].depth, 4);
    EXPECT_EQ(nodes[size_t(town.children[1])].label, "door #6");
    EXPECT_FALSE(nodes[size_t(town.children[1])].folder);
    for (size_t i = 0; i < nodes.size(); ++i)
        for (int c : nodes[i].children) EXPECT_GT(size_t(c), i);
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

// The four-pane blueprint layout is for one run: a saved one made the Scene open as plans (158-23 on the PC).
TEST(EditorShell, BlueprintLayoutIsNotKept) {
    khy::editor::Prefs p;
    p.blueprint = true;
    khy::editor::Prefs back;
    ASSERT_TRUE(khy::editor::Prefs::fromJson(p.toJson(), back));
    EXPECT_FALSE(back.blueprint);
    ASSERT_TRUE(khy::editor::Prefs::fromJson("{\"blueprint\": true}", back));
    EXPECT_FALSE(back.blueprint);
}

TEST(EditorShell, TheLayoutIsKeptPerUserAndStartsFromTheProgramsOne) {
    // The layout was imgui.ini next to the program: shared by every user of the PC, and not writable in an install.
    const std::filesystem::path root = khy_test::tempRoot() / "khy_layout_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root / "program", ec);
    { std::ofstream(root / "program" / "imgui.ini") << "[Window][Scene]\nPos=1,2\n"; }
    const std::filesystem::path mine = khy::editor::layoutPath(root / "user", root / "program" / "imgui.ini");
    EXPECT_EQ(mine, root / "user" / "layout.ini");
    std::ifstream seeded(mine);
    const std::string text((std::istreambuf_iterator<char>(seeded)), std::istreambuf_iterator<char>());
    EXPECT_EQ(text, "[Window][Scene]\nPos=1,2\n") << "the first run starts from the program's layout";
    { std::ofstream(mine) << "[Window][Scene]\nPos=5,6\n"; }
    { std::ofstream(root / "program" / "imgui.ini") << "[Window][Scene]\nPos=9,9\n"; }
    khy::editor::layoutPath(root / "user", root / "program" / "imgui.ini");
    std::ifstream kept(mine);
    const std::string after((std::istreambuf_iterator<char>(kept)), std::istreambuf_iterator<char>());
    EXPECT_EQ(after, "[Window][Scene]\nPos=5,6\n") << "after that it is the user's own";
    EXPECT_TRUE(khy::editor::layoutPath({}, root / "program" / "imgui.ini").empty());
    EXPECT_EQ(khy::editor::layoutPath(root / "other", root / "none.ini"), root / "other" / "layout.ini") << "no program layout: ImGui's default";
    std::filesystem::remove_all(root, ec);
}

// F2 (mouse tests on b43): one meaning per press. In the scene view it is Play/Stop, also with a model picked; only a
// panel with the keyboard (the Scene tree, the Inspector) and something picked makes it a rename. A closed editor
// (playing) never renames: the press that brings the editor back must not open a rename box.
TEST(EditorShell, F2RenamesOnlyInAPanelWithTheKeyboard) {
    using khy::editor::f2Renames;
    EXPECT_TRUE(f2Renames(true, true, true));    // the tree has the keyboard, a model picked: rename
    EXPECT_FALSE(f2Renames(true, false, true));  // the scene view (no panel has the keyboard): Play/Stop
    EXPECT_FALSE(f2Renames(true, true, false));  // nothing picked: Play/Stop
    EXPECT_FALSE(f2Renames(false, true, true));  // playing: F2 brings the editor back, no rename
}

// G98: a script made with + Add component > Script showed in the Files list (beside the Code view) only after Refresh.
// The list keeps each folder until the editor says it wrote files (forget) or the folder's time on disk moves (look).
TEST(EditorShell, FilesListShowsNewFilesWithoutRefresh) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_folder_list_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir / "scripts" / "enemies");
    fs::create_directories(dir / "scripts" / ".khy");
    std::ofstream(dir / "scripts" / "main.lua") << "-- main\n";
    const std::string scripts = (dir / "scripts").string();
    editor::FolderList list;
    auto names = [&] {
        std::vector<std::string> out;
        for (const auto& r : list.rows(scripts)) out.push_back(r.name);
        return out;
    };
    EXPECT_EQ(names(), (std::vector<std::string>{ "enemies", "main.lua" })) << "folders first, hidden ones left out";
    // The editor makes scripts/cube.lua (+ Add component > Script): kept rows until it says it wrote files.
    std::ofstream(dir / "scripts" / "cube.lua") << "-- cube\n";
    EXPECT_EQ(names().size(), 2u);
    list.forget();
    EXPECT_EQ(names(), (std::vector<std::string>{ "enemies", "cube.lua", "main.lua" }));
    // Another program makes ghost.lua: the folder's time moves, and look() reads it again.
    EXPECT_FALSE(list.look());
    std::ofstream(dir / "scripts" / "Ghost.lua") << "-- ghost\n";
    // (Moved on further for a coarse clock; Windows won't set a folder's time, but making Ghost.lua moved it already.)
    fs::last_write_time(dir / "scripts", fs::last_write_time(dir / "scripts") + std::chrono::seconds(10), ec);
    EXPECT_TRUE(list.look());
    EXPECT_EQ(names(), (std::vector<std::string>{ "enemies", "cube.lua", "Ghost.lua", "main.lua" })) << "by name, ignoring case";
    EXPECT_FALSE(list.look()) << "nothing changed since";
    EXPECT_EQ(list.kept(), 1u);
    // A file whose folder time did not move (Windows n77; the same clock tick): found by its name.
    const auto before = fs::last_write_time(dir / "scripts");
    std::ofstream(dir / "scripts" / "zed.lua") << "-- zed\n";
    fs::last_write_time(dir / "scripts", before, ec);
    EXPECT_TRUE(list.look());
    EXPECT_EQ(names().size(), 5u);
    fs::remove_all(dir, ec);
}

// G100: Delete in the Files list moves the file to the game's bin, and undo puts it back; nothing outside the game goes.
// Review R43: Save as a new mood and New sound offered a name that was taken, and wrote over that file.
TEST(EditorShell, ANewFileGetsANameNoOtherHas) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_free_stem_test";
    std::filesystem::remove_all(dir);
    EXPECT_EQ(editor::freeStem(dir, "sound", ".sound.json"), "sound") << "no folder yet";
    std::filesystem::create_directories(dir);
    const auto put = [&](const char* name) { std::ofstream(dir / name) << "x"; };
    put("sound.sound.json");
    EXPECT_EQ(editor::freeStem(dir, "sound", ".sound.json"), "sound_2");
    put("sound_2.sound.json");
    EXPECT_EQ(editor::freeStem(dir, "sound", ".sound.json"), "sound_3");
    EXPECT_EQ(editor::freeStem(dir, "sound_2", ".sound.json"), "sound_3") << "not sound_2_2";
    EXPECT_EQ(editor::freeStem(dir, "bang", ".sound.json"), "bang");
    // A copy never has the name of what it is a copy of, also when that file is not in this folder (a mood of the engine's).
    EXPECT_EQ(editor::freeStem(dir, "noon", ".yaml", true), "noon_2");
    put("noon_2.yaml");
    EXPECT_EQ(editor::freeStem(dir, "noon", ".yaml", true), "noon_3");
    EXPECT_EQ(editor::freeStem(dir, "noon_2", ".yaml", true), "noon_3");
    EXPECT_EQ(editor::freeStem(dir, "7", ".yaml", true), "7_2");
    EXPECT_EQ(editor::freeStem(dir, "_7", ".yaml", true), "_7_2");
    std::filesystem::remove_all(dir);
}

TEST(EditorShell, DeleteMovesAFileOrFolderToTheBinAndUndoPutsItBack) {
    namespace fs = std::filesystem;
    const fs::path game = khy_test::tempRoot() / "khy_trash_test" / "game";
    const fs::path outside = game.parent_path() / "other.lua";
    std::error_code ec;
    fs::remove_all(game.parent_path(), ec);
    fs::create_directories(game / "scripts");
    std::ofstream(game / "scripts" / "cube.lua") << "-- cube\n";
    std::ofstream(outside) << "-- not the game's\n";
    std::string why;
    const fs::path binned = editor::moveToTrash(game, game / "scripts" / "cube.lua", "20261126-070000", &why);
    ASSERT_FALSE(binned.empty()) << why;
    EXPECT_EQ(binned, game / ".khy" / "trash" / "20261126-070000" / "scripts" / "cube.lua");
    EXPECT_FALSE(fs::exists(game / "scripts" / "cube.lua"));
    EXPECT_TRUE(fs::exists(binned));
    ASSERT_TRUE(editor::restoreFromTrash(binned, game / "scripts" / "cube.lua", &why)) << why;
    EXPECT_TRUE(fs::exists(game / "scripts" / "cube.lua"));
    EXPECT_FALSE(fs::exists(binned));
    // Refused, each saying why.
    EXPECT_TRUE(editor::moveToTrash(game, outside, "x", &why).empty());
    EXPECT_NE(why.find("not inside the game"), std::string::npos) << why;
    EXPECT_TRUE(fs::exists(outside));
    EXPECT_TRUE(editor::moveToTrash(game, game / "scripts" / "gone.lua", "x", &why).empty());
    EXPECT_NE(why.find("not a file"), std::string::npos) << why;
    EXPECT_TRUE(editor::moveToTrash(game, game, "x", &why).empty()) << "the game's own folder is not deleted";
    // A folder goes to the bin whole, and comes back whole.
    fs::create_directories(game / "levels" / "parts");
    std::ofstream(game / "levels" / "parts" / "a.json") << "{}\n";
    const fs::path folderBinned = editor::moveToTrash(game, game / "levels", "20261219-180000", &why);
    ASSERT_FALSE(folderBinned.empty()) << why;
    EXPECT_FALSE(fs::exists(game / "levels"));
    EXPECT_TRUE(fs::exists(folderBinned / "parts" / "a.json"));
    ASSERT_TRUE(editor::restoreFromTrash(folderBinned, game / "levels", &why)) << why;
    EXPECT_TRUE(fs::exists(game / "levels" / "parts" / "a.json"));
    // Undo after a new file of that name was made: the new one stays, and it says where the old one is.
    const fs::path again = editor::moveToTrash(game, game / "scripts" / "cube.lua", "20261126-070001", &why);
    ASSERT_FALSE(again.empty()) << why;
    std::ofstream(game / "scripts" / "cube.lua") << "-- a new cube\n";
    EXPECT_FALSE(editor::restoreFromTrash(again, game / "scripts" / "cube.lua", &why));
    EXPECT_NE(why.find("there again"), std::string::npos) << why;
    fs::remove_all(game.parent_path(), ec);
}

// G935 (Kees 19 Dec: a generic 1920 x 1080 monitor must be fully supported): the default layout keeps every panel
// readable there, at the text sizes a 1080p screen is used with (80% to 150%, 17 px at 100%), with the default shares,
// and with an old layout's shares at either end of what Prefs keeps (5% and 60%: a layout made on a 4K screen, or one
// dragged small). The dock space is the screen less the menu bar and the status bar (a frame height each). At 150% the
// inspector may go in as a tab beside the scene tree (after a narrower window), still readable. 200% on 1080p is a
// 960 x 540 screen: the panels can't all read there, and the editor's log says so (fitPanelsToWindow).
TEST(EditorShell, EveryDefaultPanelReadsOnA1080pScreen) {
    editor::Prefs defaults, small, big;
    small.panelLeft = small.panelRight = small.panelBottom = 0.05f;
    big.panelLeft = big.panelRight = big.panelBottom = 0.6f;
    for (const float zoom : { 0.8f, 1.0f, 1.25f, 1.5f })
        for (const editor::Prefs* p : { &defaults, &small, &big })
            for (const bool wasTabbed : { false, true }) {
                const float fs = std::round(17.0f * zoom), bar = fs + 14.0f;
                const std::vector<editor::PanelRoom> rooms = editor::defaultLayoutRooms(*p, 1920.0f, 1080.0f - 2.0f * bar, fs, wasTabbed);
                ASSERT_EQ(rooms.size(), editor::panelNeeds().size());
                std::string all;
                for (const std::string& line : editor::unreadablePanels(rooms, fs)) all += line + "; ";
                EXPECT_TRUE(all.empty()) << "zoom " << zoom << ", shares " << p->panelLeft << ": " << all;
                float sides = 0.0f;
                for (const editor::PanelRoom& r : rooms) {
                    EXPECT_GE(r.x, 0.0f) << r.panel;
                    EXPECT_LE(r.x + r.w, 1920.5f) << r.panel << " runs off the screen";
                    if (r.panel == "Scene view") sides = 1920.0f - r.w;
                }
                EXPECT_LE(sides, 1920.0f * (1.0f - editor::kGameMinShare) + 1.0f) << "the game keeps half the width";
            }
    // The check itself: a room under its need is named, with what it has and what it needs.
    std::vector<editor::PanelRoom> cramped = editor::defaultLayoutRooms(defaults, 1920.0f, 1018.0f, 17.0f);
    for (editor::PanelRoom& r : cramped)
        if (r.panel == "Inspector") r.w = 255.0f;
    const std::vector<std::string> bad = editor::unreadablePanels(cramped, 17.0f);
    ASSERT_EQ(bad.size(), 1u);
    EXPECT_EQ(bad[0].rfind("Inspector 255 x ", 0), 0u) << bad[0];
    EXPECT_NE(bad[0].find("needs 357 x 306"), std::string::npos) << bad[0];
}

// G284: the lost-panels watch counts only real panels: the left column, the dock's hosts, ImGui's fallback window, hidden
// or tiny windows don't keep it quiet.
TEST(EditorShell, OnlyARealPanelCountsAsShownForTheLostPanelsWatch) {
    using khy::editor::panelShown;
    const float fs = 16.0f;
    EXPECT_TRUE(panelShown(true, false, false, false, false, 400.0f, 300.0f, fs));   // the Inspector, the Scene view
    EXPECT_FALSE(panelShown(true, false, false, true, false, 400.0f, 300.0f, fs));   // the side bar or Project panel
    EXPECT_FALSE(panelShown(true, false, true, false, false, 400.0f, 300.0f, fs));   // a dock node's host
    EXPECT_FALSE(panelShown(true, false, false, false, true, 400.0f, 300.0f, fs));   // ImGui's Debug##Default
    EXPECT_FALSE(panelShown(false, false, false, false, false, 400.0f, 300.0f, fs)); // not drawn this frame
    EXPECT_FALSE(panelShown(true, true, false, false, false, 400.0f, 300.0f, fs));   // hidden (measuring)
    EXPECT_FALSE(panelShown(true, false, false, false, false, 60.0f, 300.0f, fs));   // squeezed to a sliver
    EXPECT_FALSE(panelShown(true, false, false, false, false, 400.0f, 30.0f, fs));   // only its title left
    EXPECT_GE(khy::editor::kLostPanelFrames, 60);
}

// G708 (row 158 audit): the Scene tree named models by internal keys ("1117 #1122", "ual#0.95,0.72,0.25 #1",
// "khy:grass:0.400:0.300:0.500:0.160:7").
TEST(EditorShell, ModelRowsAreNamedByTheirFileNeverAnInternalKey) {
    using khy::editor::modelRowName;
    EXPECT_EQ(modelRowName("assets/synty/POLYGON_Town/SM_Bld_House_01.fbx"), "SM_Bld_House_01.fbx");
    EXPECT_EQ(modelRowName("C:\\games\\x\\UAL1_Standard.fbx"), "UAL1_Standard.fbx");
    EXPECT_EQ(modelRowName("khy:grass:0.400:0.300:0.500:0.160:7"), "Grass (generated)");
    EXPECT_EQ(modelRowName("ual#0.95,0.72,0.25"), "ual (variant)");
    EXPECT_EQ(modelRowName("1117"), "Model (made in code)");
    EXPECT_EQ(modelRowName(""), "Model (made in code)");
}

// G706 + G908 round 1 (Windows a5bb6ba30: the showcase's panel and the destruction demo's settings still floated over the scene
// tree, and none of 6 logs said why): a panel counts as placed while it is a tab of the layout, and one that comes out again with
// no one dragging it goes back, a few times at most; one a person pulls out stays out.
TEST(EditorShell, AGamePanelThatComesOutOfTheLayoutOnItsOwnGoesBackAndOneAPersonPullsOutStaysOut) {
    using khy::editor::PanelLook;
    using khy::editor::PanelStep;
    using khy::editor::panelSweepStep;
    PanelLook p;
    p.shown = true;
    p.bottomReady = true;
    EXPECT_EQ(panelSweepStep(p), PanelStep::Dock); // floating at first sight: a tab in the bottom panel
    p.putBacks = 1;
    p.inLayout = true;
    EXPECT_EQ(panelSweepStep(p), PanelStep::Home); // now a tab of the layout: placed
    p.placed = true;
    p.inLayout = false;
    EXPECT_EQ(panelSweepStep(p), PanelStep::DockAgain); // out again, no one dragging (its own code placed it): back
    p.putBacks = khy::editor::kPanelPutBacks;
    EXPECT_EQ(panelSweepStep(p), PanelStep::LetGo); // it keeps coming out: no flicker between two places
    p.putBacks = 1;
    p.personHolds = true;
    EXPECT_EQ(panelSweepStep(p), PanelStep::LetGo); // pulled out by a person: stays where it is
    PanelLook fresh;
    fresh.shown = true;
    fresh.bottomReady = true;
    fresh.personHolds = true;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Wait); // never placed yet, a mouse button down: not docked under the mouse
    fresh.personHolds = false;
    fresh.bottomReady = false;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Wait); // no bottom panel yet: tried again, never given up
    EXPECT_NE(std::string(khy::editor::panelWaitWhy(fresh)).find("no bottom panel"), std::string::npos);
    fresh.bottomReady = true;
    fresh.shown = false;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Wait); // closed: nothing to do until it is drawn
    fresh.shown = true;
    fresh.inLayout = true;
    fresh.inMiddle = true;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Dock); // an old layout left it beside the Scene view: to the bottom
    fresh.placed = true;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Home); // once placed, beside the Scene view is a person's choice
    fresh.panel = false;
    EXPECT_EQ(panelSweepStep(fresh), PanelStep::Ignore); // a popup, a tooltip, one of the editor's own
    EXPECT_GE(khy::editor::kPanelPutBacks, 2);
}

// G706 + G908 round 2 (Windows 0520 on fe29952fc: on a clean layout Problems and Output each floated alone, so every game
// panel waited for a bottom panel for good): the sweep makes one after a panel has waited two frames, a few times a run.
TEST(EditorShell, TheSweepMakesTheBottomPanelWhenAPanelWaitsForOne) {
    using khy::editor::makeBottomPanelNow;
    EXPECT_FALSE(makeBottomPanelNow(true, true, 0, 1));  // one frame: the layout may still be settling
    EXPECT_TRUE(makeBottomPanelNow(true, true, 0, 2));   // two frames waiting: made
    EXPECT_FALSE(makeBottomPanelNow(false, true, 0, 9)); // no panel waiting: nothing to make it for
    EXPECT_FALSE(makeBottomPanelNow(true, false, 0, 9)); // no middle to put it under (no dock space yet)
    EXPECT_TRUE(makeBottomPanelNow(true, true, khy::editor::kPanelPutBacks - 1, 2));
    EXPECT_FALSE(makeBottomPanelNow(true, true, khy::editor::kPanelPutBacks, 2)); // something keeps removing it: let be
}

// G927 (shadow desktop on c53eef97d): the window read 32 x 36 for a moment and the panels were laid out (and saved) for it.
TEST(EditorShell, ADockSpaceTooSmallIsNotLaidOut) {
    EXPECT_TRUE(khy::editor::tooSmallToLayOut(32.0f, 36.0f, 16.0f));
    EXPECT_TRUE(khy::editor::tooSmallToLayOut(1858.0f, 36.0f, 16.0f)); // one side is enough
    EXPECT_FALSE(khy::editor::tooSmallToLayOut(1858.0f, 1009.0f, 16.0f));
    EXPECT_FALSE(khy::editor::tooSmallToLayOut(1280.0f, 720.0f, 16.0f));
    EXPECT_TRUE(khy::editor::tooSmallToLayOut(1280.0f, 720.0f, 48.0f)); // 300% text: 1440 x 960 at the least
}

// R49: undoing a rename moved the file over whatever had the old name by then (a code tab had saved it again), on Linux
// without a word: the newer text was gone.
TEST(EditorShell, ARenameAndItsUndoNeverMoveOverAnotherFile) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_rename_note";
    fs::remove_all(dir);
    fs::create_directories(dir / "scripts");
    const fs::path a = dir / "scripts" / "door.lua", b = dir / "scripts" / "gate.lua";
    const auto text = [](const fs::path& f) {
        std::ifstream in(f);
        std::string s;
        std::getline(in, s);
        return s;
    };
    std::ofstream(a) << "old";
    std::ofstream(a.string() + ".meta") << "id";
    std::string why;
    ASSERT_TRUE(editor::moveWithNote(a, b, &why)) << why;
    EXPECT_FALSE(fs::exists(a));
    EXPECT_TRUE(fs::exists(b.string() + ".meta")) << "its note goes along";
    std::ofstream(a) << "newer";
    EXPECT_FALSE(editor::moveWithNote(b, a, &why));
    EXPECT_NE(why.find("door.lua"), std::string::npos) << why;
    EXPECT_EQ(text(a), "newer");
    EXPECT_EQ(text(b), "old");
    fs::remove_all(dir);
}

TEST(EditorShell, AnOpenTabFollowsARenamedFileOrFolder) {
    EXPECT_EQ(editor::movedPath("/g/scripts/door.lua", "/g/scripts/door.lua", "/g/scripts/gate.lua"), std::filesystem::path("/g/scripts/gate.lua").string());
    EXPECT_EQ(editor::movedPath("/g/scripts/house/door.lua", "/g/scripts/house", "/g/scripts/shed"), (std::filesystem::path("/g/scripts/shed") / "door.lua").string());
    EXPECT_EQ(editor::movedPath("/g/scripts/house2/door.lua", "/g/scripts/house", "/g/scripts/shed"), "/g/scripts/house2/door.lua");
    EXPECT_EQ(editor::movedPath("/g/main.lua", "/g/scripts", "/g/code"), "/g/main.lua");
}
