// Buttons in the world (khy/WorldButtons.h): the stand that starts and
// stops break-the-targets, and any game's button.add.
#include "khy/WorldButtons.h"

#include <gtest/gtest.h>

namespace {

TEST(WorldButtons, NearestInReachWins) {
    khy::WorldButtons b;
    const int a = b.add("a.lua", { 0, 0, 0 }, 2.0f, "Start");
    const int c = b.add("b.lua", { 3, 0, 0 }, 2.0f, "Other");
    EXPECT_NE(a, 0);
    EXPECT_NE(a, c);
    EXPECT_EQ(b.focus({ 0.5f, 0, 0 }), a);
    EXPECT_EQ(b.focus({ 2.0f, 0, 0 }), c);   // 2 from a, 1 from c
    EXPECT_EQ(b.focus({ 10.0f, 0, 0 }), 0);  // none in reach
    EXPECT_EQ(b.focus({ 0, 5.0f, 0 }), 0);   // straight above, too high
    EXPECT_EQ(b.focus({ 0, 2.5f, 0 }), a);   // reach + 1 m up still counts (on its step)
}

TEST(WorldButtons, DisabledAndRemovedAreSkipped) {
    khy::WorldButtons b;
    const int a = b.add("a.lua", { 0, 0, 0 }, 2.0f, "Start");
    b.find(a)->enabled = false;
    EXPECT_EQ(b.focus({ 0, 0, 0 }), 0);
    b.find(a)->enabled = true;
    EXPECT_EQ(b.focus({ 0, 0, 0 }), a);
    EXPECT_TRUE(b.remove(a));
    EXPECT_FALSE(b.remove(a));
    EXPECT_EQ(b.focus({ 0, 0, 0 }), 0);
}

TEST(WorldButtons, AScriptGoingTakesItsButtonsAndCallbacks) {
    khy::WorldButtons b;
    b.add("a.lua", { 0, 0, 0 }, 2.0f, "One", "interact", 11);
    b.add("a.lua", { 1, 0, 0 }, 2.0f, "Two", "", 12);
    const int keep = b.add("b.lua", { 5, 0, 0 }, 2.0f, "Three", "use", 13);
    EXPECT_EQ(b.find(keep)->action, "use");
    EXPECT_EQ(b.count("a.lua"), 2u);
    const std::vector<int> refs = b.releaseAll("a.lua");
    EXPECT_EQ(refs, (std::vector<int>{ 11, 12 }));
    EXPECT_EQ(b.size(), 1u);
    EXPECT_TRUE(b.owns(keep, "b.lua"));
    EXPECT_FALSE(b.owns(keep, "a.lua"));
    EXPECT_EQ(b.clear(), (std::vector<int>{ 13 }));
}

TEST(WorldButtons, EmptyActionMeansInteract) {
    khy::WorldButtons b;
    const int a = b.add("a.lua", { 0, 0, 0 }, 2.0f, "Start", "");
    EXPECT_EQ(b.find(a)->action, "interact");
}

} // namespace
