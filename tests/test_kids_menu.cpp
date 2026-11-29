// The kids' build menu and its goals, played with six pad inputs only (khy/KidsMenu.h).
#include "khy/KidsMenu.h"
#include "khy/ProcessRun.h"

#include <gtest/gtest.h>

using namespace khy;

namespace {

void press(KidsMenu& m, std::initializer_list<MenuInput> inputs) {
    for (MenuInput in : inputs) m.input(in);
}
const MenuInput Up = MenuInput::Up, Down = MenuInput::Down, Left = MenuInput::Left, Right = MenuInput::Right, A = MenuInput::Accept, B = MenuInput::Back;

} // namespace

TEST(KidsMenu, EveryGoalMakesAGameThatCanBeFinished) {
    for (const Goal& g : goals()) {
        ProcessEdit e;
        std::string error;
        ASSERT_TRUE(makeGoal(g.id, {}, {}, e, &error)) << g.id << ": " << error;
        EXPECT_TRUE(e.finishable()) << g.id << ": " << e.firstError();
    }
    ProcessEdit e;
    std::string error;
    EXPECT_FALSE(makeGoal("nope", {}, {}, e, &error));
    EXPECT_NE(error.find("no goal called"), std::string::npos);
}

TEST(KidsMenu, ARaceIsMadeAndWonWithAPadOnly) {
    KidsMenu m;
    m.setNames("zone", { "start pad", "castle", "tower" });
    // Race against the clock, where = tower (two steps right), time 120 + 2 * 10, make it, play it.
    press(m, { Down, A });                  // goal 2: Race
    EXPECT_EQ(m.view().title, "Race against the clock");
    press(m, { Right, Right, Down, Right, Right, Down, A });
    ASSERT_FALSE(m.done());
    EXPECT_TRUE(m.view().finishable);
    EXPECT_EQ(m.view().message, "It can be finished!");
    press(m, { A }); // Play it
    EXPECT_TRUE(m.done());
    EXPECT_TRUE(m.view().done);

    const Process& p = m.edit().process();
    bool tower = false, seconds = false;
    for (const ProcessNode& n : p.nodes) {
        if (n.kind == ProcessKind::Area && n.settings["zone"] == "tower") tower = true;
        if (n.kind == ProcessKind::Timer && n.settings["seconds"] == 140) seconds = true;
    }
    EXPECT_TRUE(tower);
    EXPECT_TRUE(seconds);

    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    run.signal("area", "tower");
    EXPECT_EQ(run.outcome(), "win");
    ProcessRun late(p);
    ASSERT_TRUE(late.start());
    late.update(141.0);
    EXPECT_EQ(late.outcome(), "lose");
}

TEST(KidsMenu, StepperStopsAtItsLimitsAndNamesWrapRound) {
    KidsMenu m;
    m.setNames("zone", { "a", "b" });
    press(m, { Down, A }); // race
    m.input(Left);
    EXPECT_EQ(m.view().rows[0].value, "b") << "names wrap round: left from a goes to b";
    m.input(Right);
    EXPECT_EQ(m.view().rows[0].value, "a");
    press(m, { Down });
    for (int i = 0; i < 80; ++i) m.input(Left);
    EXPECT_EQ(m.view().rows[1].value, "10");
    for (int i = 0; i < 80; ++i) m.input(Right);
    EXPECT_EQ(m.view().rows[1].value, "600");
}

TEST(KidsMenu, BackGoesBackAndStartOverClearsIt) {
    KidsMenu m;
    press(m, { A }); // reach the end: one param
    EXPECT_EQ(m.view().title, "Reach the end");
    press(m, { B });
    EXPECT_EQ(m.view().title, "What is the goal?");
    EXPECT_FALSE(m.input(B)) << "nothing is behind the goals";
    press(m, { Up, A }); // wraps to the last goal: Just play (no params, made at once)
    EXPECT_EQ(m.view().title, "Just play");
    EXPECT_TRUE(m.view().finishable);
    press(m, { Down, Down, A }); // Start over
    EXPECT_EQ(m.view().title, "What is the goal?");
    EXPECT_EQ(m.view().focus, 0);
}

TEST(KidsMenu, AGameThatCannotBeFinishedIsNotPlayed) {
    KidsMenu m;
    press(m, { A, Down, A }); // reach the end, make it
    ASSERT_TRUE(m.view().finishable);
    m.edit().unlink(0); // changed in the node view since: now it cannot reach an end
    press(m, { A });    // Play it
    EXPECT_FALSE(m.done());
    EXPECT_FALSE(m.view().finishable);
    EXPECT_FALSE(m.view().message.empty());
}

TEST(KidsMenu, InputNamesMapToInputs) {
    MenuInput in;
    EXPECT_TRUE(menuInputFromName("accept", in));
    EXPECT_EQ(in, MenuInput::Accept);
    EXPECT_FALSE(menuInputFromName("jump", in));
}
