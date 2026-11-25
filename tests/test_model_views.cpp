#include "kke/modules/ModelModule.h"

#include <gtest/gtest.h>

// ModelModule::setModifierViews (Chaos Buddies 1.29): in split screen a first-person body folds its head away only in
// its owner's view; every other view draws its twin, posed without the fold, head and all.
namespace {
using M = kke::ModelModule;
bool in(uint32_t views, uint32_t view) { return (views >> view) & 1u; }
} // namespace

TEST(ModelViews, TheOwnersViewGetsTheModifierAndTheOthersTheUnposedTwin) {
    // Player 1 is view 0 of two.
    const M::ViewSplit two = M::splitViews(1u << 0, 2, true);
    EXPECT_TRUE(in(two.copy, 0)) << "the owner sees past the folded head";
    EXPECT_FALSE(in(two.copy, 1)) << "the headless copy stays out of player 2's half";
    EXPECT_TRUE(in(two.twin, 1)) << "player 2 sees the twin, head and all";
    EXPECT_FALSE(in(two.twin, 0)) << "and the owner doesn't see the twin's head in their face";
    // Player 2 is view 1 of four: the twin is in the three other halves.
    const M::ViewSplit four = M::splitViews(1u << 1, 4, true);
    for (uint32_t v = 0; v < 4; ++v) {
        EXPECT_EQ(in(four.copy, v), v == 1) << "view " << v;
        EXPECT_EQ(in(four.twin, v), v != 1) << "view " << v;
    }
}

TEST(ModelViews, OneViewOrNoModifierPoseDrawsTheCopyEverywhereWithoutATwin) {
    for (const M::ViewSplit s : { M::splitViews(1u, 1, true),    // not split: the owner's is the only view
                                  M::splitViews(1u, 2, false),   // a ragdoll's override drives it: no modifier pose
                                  M::splitViews(~0u, 2, true) }) { // never limited (the default)
        EXPECT_EQ(s.copy, ~0u);
        EXPECT_EQ(s.twin, 0u) << "the twin hidden";
    }
}
