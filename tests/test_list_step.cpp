// How Up and Down move a selection in a long list (khy/ListStep.h; the Files view uses it, task 113b).
#include "khy/ListStep.h"

#include <gtest/gtest.h>

TEST(ListStep, MovesOneRowAndStopsAtTheEnds) {
    EXPECT_EQ(khy::stepListIndex(3000, 10, 1), 11);
    EXPECT_EQ(khy::stepListIndex(3000, 10, -1), 9);
    EXPECT_EQ(khy::stepListIndex(3000, 0, -1), 0);
    EXPECT_EQ(khy::stepListIndex(3000, 2999, 1), 2999);
}

TEST(ListStep, NothingSelectedStartsAtAnEnd) {
    EXPECT_EQ(khy::stepListIndex(5, -1, 1), 0);
    EXPECT_EQ(khy::stepListIndex(5, -1, -1), 4);
    EXPECT_EQ(khy::stepListIndex(5, 99, 1), 0); // a selection that is not in the list counts as none
}

TEST(ListStep, EmptyListHasNoRow) {
    EXPECT_EQ(khy::stepListIndex(0, -1, 1), -1);
    EXPECT_EQ(khy::stepListIndex(0, 0, -1), -1);
}

// The Scene tree's Shift+Down grows the pick from where it started (proof-run fail on f6489df32); Shift+Up after that shrinks it.
TEST(ListStep, AShiftRangeRunsFromItsAnchorToTheCursorEitherWay) {
    const khy::ListRange down = khy::listRange(10, 3, 5);
    EXPECT_EQ(down.first, 3);
    EXPECT_EQ(down.last, 5);
    const khy::ListRange up = khy::listRange(10, 3, 1);
    EXPECT_EQ(up.first, 1);
    EXPECT_EQ(up.last, 3);
    const khy::ListRange back = khy::listRange(10, 3, 3); // back where it started: one row
    EXPECT_EQ(back.first, 3);
    EXPECT_EQ(back.last, 3);
}

TEST(ListStep, AShiftRangeWithoutItsAnchorStartsAtTheCursor) {
    const khy::ListRange gone = khy::listRange(10, -1, 4);
    EXPECT_EQ(gone.first, 4);
    EXPECT_EQ(gone.last, 4);
    const khy::ListRange past = khy::listRange(10, 12, 4);
    EXPECT_EQ(past.first, 4);
    EXPECT_EQ(past.last, 4);
    const khy::ListRange none = khy::listRange(10, 2, 10);
    EXPECT_EQ(none.first, -1);
    EXPECT_EQ(none.last, -1);
}
