// How Up and Down move a selection in a long list (kke/ListStep.h; the Files view uses it, task 113b).
#include "kke/ListStep.h"

#include <gtest/gtest.h>

TEST(ListStep, MovesOneRowAndStopsAtTheEnds) {
    EXPECT_EQ(kke::stepListIndex(3000, 10, 1), 11);
    EXPECT_EQ(kke::stepListIndex(3000, 10, -1), 9);
    EXPECT_EQ(kke::stepListIndex(3000, 0, -1), 0);
    EXPECT_EQ(kke::stepListIndex(3000, 2999, 1), 2999);
}

TEST(ListStep, NothingSelectedStartsAtAnEnd) {
    EXPECT_EQ(kke::stepListIndex(5, -1, 1), 0);
    EXPECT_EQ(kke::stepListIndex(5, -1, -1), 4);
    EXPECT_EQ(kke::stepListIndex(5, 99, 1), 0); // a selection that is not in the list counts as none
}

TEST(ListStep, EmptyListHasNoRow) {
    EXPECT_EQ(kke::stepListIndex(0, -1, 1), -1);
    EXPECT_EQ(kke::stepListIndex(0, 0, -1), -1);
}
