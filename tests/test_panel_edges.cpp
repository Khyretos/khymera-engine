// One look for every panel's scrolled parts and dividers (khy/PanelEdges.h; Kees 19 Dec: "the scroll bar should be tied
// to the corner always ... If you have a divider, make it ... almost get to the end").

#include "khy/PanelEdges.h"

#include <gtest/gtest.h>

using khy::gui::edges::divider;
using khy::gui::edges::grow;
using khy::gui::edges::Room;

namespace {

// A docked panel from x 0 to 400 and y 0 to 800, 12 by 10 padding: its work area ends 12 in, 10 up.
Room panel() {
    Room r;
    r.innerRight = 400.0f;
    r.innerBottom = 800.0f;
    r.padX = 12.0f;
    r.padY = 10.0f;
    r.workRight = r.innerRight - r.padX;
    r.workBottom = r.innerBottom - r.padY;
    return r;
}

} // namespace

TEST(PanelEdges, AListFillingThePanelGrowsToItsRightAndBottomEdges) {
    const auto g = grow(388.0f, 790.0f, panel(), true, false);
    EXPECT_FLOAT_EQ(g.right, 12.0f) << "the scroll bar sits on the panel's edge";
    EXPECT_FLOAT_EQ(g.bottom, 10.0f);
}

TEST(PanelEdges, APartThatStopsShortKeepsItsPlace) {
    // Left of a side column (Animation's rows beside its side panel): not at the right side, so no growing there.
    const auto g = grow(250.0f, 790.0f, panel(), true, false);
    EXPECT_FLOAT_EQ(g.right, 0.0f);
    EXPECT_FLOAT_EQ(g.bottom, 10.0f);
    // A fixed height (a search's hits list): only the right side.
    const auto h = grow(388.0f, 400.0f, panel(), false, false);
    EXPECT_FLOAT_EQ(h.right, 12.0f);
    EXPECT_FLOAT_EQ(h.bottom, 0.0f);
}

TEST(PanelEdges, NeverGrowsDownInAPanelThatScrollsOrPastThePadding) {
    EXPECT_FLOAT_EQ(grow(388.0f, 790.0f, panel(), true, true).bottom, 0.0f) << "growing down would make the panel scroll";
    Room wide = panel();
    wide.workRight = 300.0f; // a table cell's or a column's work area: the rest of the row is not padding
    EXPECT_FLOAT_EQ(grow(300.0f, 790.0f, wide, true, false).right, 0.0f);
}

TEST(PanelEdges, ADividerRunsThePanelsWidthLessTheInset) {
    const auto s = divider(6.0f, 394.0f, 0.0f);
    EXPECT_FLOAT_EQ(s.left, 6.0f);
    EXPECT_FLOAT_EQ(s.right, 394.0f);
    const auto t = divider(0.0f, 10.0f, 8.0f); // narrower than two insets: never backwards
    EXPECT_LE(t.left, t.right);
}

// root
// |- a
// |  |- a1
// |  `- a2
// `- b
//    `- b1
TEST(PanelEdges, ATreesGuideLinesStopAtEachParentsLastRow) {
    const auto rows = khy::gui::edges::treeRows({ 0, 1, 2, 2, 1, 2 });
    ASSERT_EQ(rows.size(), 6u);
    EXPECT_EQ(rows[0].depth, 0);
    EXPECT_TRUE(rows[0].through.empty());
    EXPECT_FALSE(rows[1].last); // a: b comes after it
    EXPECT_FALSE(rows[2].last); // a1: a2 after it
    ASSERT_EQ(rows[2].through.size(), 1u);
    EXPECT_TRUE(rows[2].through[0]); // root's column runs on past a1 down to b
    EXPECT_TRUE(rows[3].last);       // a2 is a's last
    EXPECT_TRUE(rows[3].through[0]);
    EXPECT_TRUE(rows[4].last); // b is root's last
    EXPECT_TRUE(rows[5].last);
    ASSERT_EQ(rows[5].through.size(), 1u);
    EXPECT_FALSE(rows[5].through[0]); // nothing of root's after b: its column stops at b
}

TEST(PanelEdges, ATreeOfOnlyTopRowsHasNoLines) {
    for (const auto& r : khy::gui::edges::treeRows({ 0, 0, 0 })) {
        EXPECT_EQ(r.depth, 0);
        EXPECT_TRUE(r.through.empty());
    }
    EXPECT_TRUE(khy::gui::edges::treeRows({}).empty());
}
