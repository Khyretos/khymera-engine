// Editing a game process: automatic layout, checked and undoable changes (khy/ProcessEdit.h).
#include "TestEnv.h"
#include "khy/ProcessEdit.h"

#include <gtest/gtest.h>

#include <filesystem>

using namespace khy;

TEST(ProcessEdit, ANewGameIsStartThenWinAndFinishable) {
    ProcessEdit e;
    EXPECT_EQ(e.process().nodes.size(), 2u);
    EXPECT_TRUE(e.finishable());
    EXPECT_EQ(e.firstError(), "");
    EXPECT_FALSE(e.changed());
}

TEST(ProcessEdit, BuildingAGameStepByStepKeepsItCheckedAndUndoable) {
    ProcessEdit e;
    const std::string timer = e.addNode(ProcessKind::Timer);
    EXPECT_EQ(timer, "timer1");
    EXPECT_TRUE(e.unlink(0)); // start -> win goes: now the end cannot be reached
    EXPECT_FALSE(e.finishable());
    EXPECT_FALSE(e.firstError().empty());
    EXPECT_EQ(e.link("start", timer), "");
    EXPECT_EQ(e.link(timer, "win"), "");
    EXPECT_TRUE(e.finishable()) << e.firstError();
    EXPECT_TRUE(e.changed());
    EXPECT_TRUE(e.undo()); // the timer -> win link goes
    EXPECT_FALSE(e.finishable());
    EXPECT_TRUE(e.redo());
    EXPECT_TRUE(e.finishable());
}

TEST(ProcessEdit, RefusalsSayWhyInPlainWords) {
    ProcessEdit e;
    const std::string area = e.addNode(ProcessKind::Area);
    EXPECT_NE(e.link("win", area).find("nothing can follow"), std::string::npos);
    EXPECT_NE(e.link(area, "start").find("back into Start"), std::string::npos);
    EXPECT_NE(e.link("start", "win").find("joined already"), std::string::npos);
    EXPECT_NE(e.link(area, area).find("itself"), std::string::npos);
    EXPECT_NE(e.link("start", "nope").find("Pick two"), std::string::npos);
    std::string why;
    EXPECT_EQ(e.addNode(ProcessKind::Start, {}, &why), "");
    EXPECT_NE(why.find("start here already"), std::string::npos);
    EXPECT_EQ(e.addNode(ProcessKind::Do, "timer9", &why), "");
}

TEST(ProcessEdit, AnActHoldsItsOwnDiagramAndNoWayCrossesItsEdge) {
    ProcessEdit e;
    const std::string act = e.addNode(ProcessKind::Act);
    const std::string inner = e.addNode(ProcessKind::Do, act);
    EXPECT_NE(e.link("start", inner).find("edge of an act"), std::string::npos);
    EXPECT_TRUE(e.removeNode(act)); // the inside goes with it
    EXPECT_EQ(e.process().find(inner), nullptr);
}

TEST(ProcessEdit, RemovingANodeRemovesItsWaysAndSettingsChange) {
    ProcessEdit e;
    const std::string c = e.addNode(ProcessKind::Collect);
    EXPECT_EQ(e.link("start", c), "");
    EXPECT_TRUE(e.setSetting(c, "item", "coin"));
    EXPECT_TRUE(e.setSetting(c, "count", 5));
    EXPECT_EQ(e.process().find(c)->settings["count"], 5);
    EXPECT_FALSE(e.setSetting(c, "kind", "win"));
    EXPECT_TRUE(e.removeNode(c));
    for (const ProcessEdge& edge : e.process().edges) EXPECT_TRUE(edge.from != c && edge.to != c);
}

TEST(ProcessEdit, LayoutPutsWhatComesFirstOnTheLeftAndSurvivesALoop) {
    ProcessEdit e;
    const std::string a = e.addNode(ProcessKind::Timer), b = e.addNode(ProcessKind::Timer);
    e.unlink(0);
    e.link("start", a);
    e.link(a, b);
    e.link(b, "win");
    e.link(b, a); // a way back: a loop
    const ProcessDrawing d = layoutProcess(e.process());
    EXPECT_EQ(d.pos.at("start").x, 0.0f);
    EXPECT_LT(d.pos.at(a).x, d.pos.at(b).x);
    EXPECT_LT(d.pos.at(b).x, d.pos.at("win").x);
    EXPECT_EQ(d.layers, 4);
}

TEST(ProcessEdit, TwoWaysSplitIntoTwoRowsAndTidyKeepsThem) {
    ProcessEdit e;
    const std::string g = e.addNode(ProcessKind::All), x = e.addNode(ProcessKind::Timer), y = e.addNode(ProcessKind::Timer), j = e.addNode(ProcessKind::All);
    e.unlink(0);
    e.link("start", g);
    e.link(g, x);
    e.link(g, y);
    e.link(x, j);
    e.link(y, j);
    e.link(j, "win");
    const ProcessDrawing d = layoutProcess(e.process());
    EXPECT_NE(d.pos.at(x).y, d.pos.at(y).y);
    EXPECT_EQ(d.pos.at(x).x, d.pos.at(y).x);
    e.tidy();
    EXPECT_TRUE(layoutProcess(e.process()).fromLayout);
    e.move(x, { 2.0f, 5.0f });
    EXPECT_EQ(layoutProcess(e.process()).pos.at(x), glm::vec2(2.0f, 5.0f));
}

TEST(ProcessEdit, SavesAndOpensTheSameDiagram) {
    ProcessEdit e;
    const std::string t = e.addNode(ProcessKind::Timer);
    e.unlink(0);
    e.link("start", t);
    e.link(t, "win");
    const auto file = khy_test::tempRoot() / "khy_test_process_edit.json";
    std::string error;
    ASSERT_TRUE(e.save(file.string(), &error)) << error;
    EXPECT_FALSE(e.changed());
    ProcessEdit f;
    ASSERT_TRUE(f.open(file.string(), &error)) << error;
    EXPECT_EQ(f.process().nodes.size(), 3u);
    EXPECT_TRUE(f.finishable());
    EXPECT_FALSE(f.open((file.parent_path() / "khy_missing.json").string(), &error));
    std::filesystem::remove(file);
}

TEST(ProcessEdit, NodesDescribeThemselvesInFewWords) {
    ProcessEdit e;
    const std::string t = e.addNode(ProcessKind::Timer);
    EXPECT_EQ(describeNode(*e.process().find(t)), "timer 30 s");
    EXPECT_EQ(describeNode(*e.process().find(t), true), "Wait 30 seconds");
    const std::string c = e.addNode(ProcessKind::Collect);
    e.setSetting(c, "item", "coin");
    EXPECT_EQ(describeNode(*e.process().find(c)), "collect 3 coin");
    EXPECT_EQ(describeNode(*e.process().find(c), true), "Get 3 coin");
    EXPECT_EQ(describeNode(*e.process().find("win"), true), "You win!");
}

TEST(ProcessEdit, TheSamplesShowAGoodGameAndABrokenOne) {
    ProcessEdit e;
    ASSERT_TRUE(e.sample("good"));
    EXPECT_TRUE(e.finishable()) << e.firstError();
    ASSERT_TRUE(e.sample("broken"));
    EXPECT_FALSE(e.finishable());
    EXPECT_FALSE(e.firstError().empty());
    EXPECT_FALSE(e.sample("nope"));
}
