#include "khy/HudLayout.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

namespace {

using khy::HudLayout;
using khy::HudPlacement;
using khy::HudShape;

TEST(HudLayout, AnUntouchedElementStaysWhereThePagePutsIt) {
    HudLayout layout;
    EXPECT_TRUE(layout.placement(HudShape::Landscape, "score").isDefault());
    EXPECT_TRUE(layout.empty(HudShape::Landscape));
    layout.moveBy(HudShape::Landscape, "score", { 0.1f, 0.0f });
    layout.moveBy(HudShape::Landscape, "score", { -0.1f, 0.0f }); // back: nothing stored
    EXPECT_TRUE(layout.empty(HudShape::Landscape));
}

TEST(HudLayout, EachScreenShapeKeepsItsOwnLayout) {
    HudLayout layout;
    EXPECT_EQ(HudLayout::shapeOf({ 1080.0f, 2400.0f }), HudShape::Portrait);
    EXPECT_EQ(HudLayout::shapeOf({ 2400.0f, 1080.0f }), HudShape::Landscape);
    layout.moveBy(HudShape::Portrait, "meters", { 0.0f, -0.3f });
    layout.setHidden(HudShape::Landscape, "ranking", true);
    EXPECT_FLOAT_EQ(layout.placement(HudShape::Portrait, "meters").offset.y, -0.3f);
    EXPECT_TRUE(layout.placement(HudShape::Landscape, "meters").isDefault());
    EXPECT_TRUE(layout.placement(HudShape::Landscape, "ranking").hidden);
    EXPECT_FALSE(layout.placement(HudShape::Portrait, "ranking").hidden);
    layout.reset(HudShape::Portrait);
    EXPECT_TRUE(layout.empty(HudShape::Portrait));
    EXPECT_EQ(layout.count(HudShape::Landscape), 1u);
}

TEST(HudLayout, ScaleStaysWithinTheAllowedSizes) {
    HudLayout layout;
    for (int i = 0; i < 20; ++i) layout.scaleBy(HudShape::Landscape, "board", 1.25f);
    EXPECT_FLOAT_EQ(layout.placement(HudShape::Landscape, "board").scale, HudLayout::kMaxScale);
    for (int i = 0; i < 40; ++i) layout.scaleBy(HudShape::Landscape, "board", 0.8f);
    EXPECT_FLOAT_EQ(layout.placement(HudShape::Landscape, "board").scale, HudLayout::kMinScale);
}

TEST(HudLayout, RevisionMovesOnlyOnARealChange) {
    HudLayout layout;
    const uint32_t r0 = layout.revision();
    layout.setHidden(HudShape::Landscape, "hint", false); // already shown
    EXPECT_EQ(layout.revision(), r0);
    layout.setHidden(HudShape::Landscape, "hint", true);
    EXPECT_GT(layout.revision(), r0);
}

TEST(HudLayout, PlacedBoxMovesInShortSidesAndScalesAboutTheMiddle) {
    HudPlacement p;
    p.offset = { 0.1f, -0.05f };
    p.scale = 2.0f;
    glm::vec2 lo, hi;
    HudLayout::placedBox(p, { 100.0f, 100.0f }, { 200.0f, 140.0f }, 1000.0f, lo, hi);
    EXPECT_FLOAT_EQ(lo.x, 150.0f); // middle 150 + 100, half width 100
    EXPECT_FLOAT_EQ(hi.x, 350.0f);
    EXPECT_FLOAT_EQ(lo.y, 30.0f); // middle 120 - 50, half height 40
    EXPECT_FLOAT_EQ(hi.y, 110.0f);
}

TEST(HudLayout, KeepOnScreenPullsABoxBackInside) {
    const glm::vec2 screen(1000.0f, 500.0f);
    EXPECT_EQ(HudLayout::keepOnScreen({ -30.0f, 10.0f }, { 70.0f, 60.0f }, screen), glm::vec2(30.0f, 0.0f));
    EXPECT_EQ(HudLayout::keepOnScreen({ 950.0f, 480.0f }, { 1050.0f, 530.0f }, screen), glm::vec2(-50.0f, -30.0f));
    EXPECT_EQ(HudLayout::keepOnScreen({ 10.0f, 10.0f }, { 20.0f, 20.0f }, screen), glm::vec2(0.0f));
}

TEST(HudLayout, UprightPhonesKeepTheHudOffTheGamesView) {
    const glm::vec2 screen(1080.0f, 2400.0f), band(0.25f, 0.75f); // the view: y 600..1800
    // Clear of the band: stays.
    EXPECT_EQ(HudLayout::keepClear({ 0.0f, 100.0f }, { 300.0f, 400.0f }, screen, band), glm::vec2(0.0f));
    // Just over the band's top: up to end on it.
    EXPECT_EQ(HudLayout::keepClear({ 0.0f, 500.0f }, { 300.0f, 700.0f }, screen, band), glm::vec2(0.0f, -100.0f));
    // Low in the band: down to start under it.
    EXPECT_EQ(HudLayout::keepClear({ 0.0f, 1700.0f }, { 300.0f, 1900.0f }, screen, band), glm::vec2(0.0f, 100.0f));
    // Too tall for the top band, nearer it: still goes to the bottom, which it fits... unless it fits neither.
    EXPECT_EQ(HudLayout::keepClear({ 0.0f, 650.0f }, { 300.0f, 1350.0f }, screen, band), glm::vec2(0.0f, -650.0f));
}

// G498 (KD n108: the money note dropped over the work order): a part let go on another slides to the nearest clear spot.
TEST(HudLayout, APartLetGoOnAnotherSlidesToTheNearestClearSpot) {
    using Box = HudLayout::Box;
    const glm::vec2 screen(1000.0f, 500.0f);
    const std::vector<Box> order{ Box{ { 600.0f, 20.0f }, { 900.0f, 80.0f } } }; // the work order, top right
    // Clear already: stays.
    EXPECT_EQ(HudLayout::keepApart(Box{ { 100.0f, 20.0f }, { 300.0f, 80.0f } }, order, screen), glm::vec2(0.0f));
    // Over its left end: out to the left, 4 px off (the shortest way).
    EXPECT_EQ(HudLayout::keepApart(Box{ { 520.0f, 30.0f }, { 640.0f, 70.0f } }, order, screen), glm::vec2(-44.0f, 0.0f));
    // Over its bottom edge: down under it.
    EXPECT_EQ(HudLayout::keepApart(Box{ { 700.0f, 70.0f }, { 800.0f, 110.0f } }, order, screen), glm::vec2(0.0f, 14.0f));
    // Against the screen's top over it: up is off the screen, so down.
    EXPECT_EQ(HudLayout::keepApart(Box{ { 700.0f, 0.0f }, { 800.0f, 30.0f } }, order, screen), glm::vec2(0.0f, 84.0f));
    // Pushed off one onto a second: a second push clears both.
    const std::vector<Box> two{ Box{ { 400.0f, 100.0f }, { 600.0f, 200.0f } }, Box{ { 400.0f, 204.0f }, { 600.0f, 300.0f } } };
    const glm::vec2 m = HudLayout::keepApart(Box{ { 450.0f, 150.0f }, { 550.0f, 250.0f } }, two, screen);
    const Box moved{ glm::vec2(450.0f, 150.0f) + m, glm::vec2(550.0f, 250.0f) + m };
    EXPECT_NE(m, glm::vec2(0.0f));
    for (const Box& o : two) EXPECT_FALSE(HudLayout::overlaps(moved, o));
    EXPECT_GE(moved.lo.x, 0.0f);
    EXPECT_LE(moved.hi.x, screen.x);
    // No clear spot near (a box as big as the screen): stays where it was dropped.
    EXPECT_EQ(HudLayout::keepApart(Box{ { 0.0f, 0.0f }, { 1000.0f, 500.0f } }, order, screen), glm::vec2(0.0f));
    // Touching edges do not count as on top of each other.
    EXPECT_FALSE(HudLayout::overlaps(Box{ { 0.0f, 0.0f }, { 10.0f, 10.0f } }, Box{ { 10.0f, 0.0f }, { 20.0f, 10.0f } }));
}

// G498 (Windows 97edafbf0, KD 400 x 880 upright): pushed down off the work order, the money card ended 26 px inside the
// game's view band. HudOverlay::settle passes the band as one more box to keep off: the card goes beside the order.
TEST(HudLayout, APartPushedOffAnotherStaysOutOfTheViewBand) {
    using Box = HudLayout::Box;
    const glm::vec2 screen(400.0f, 880.0f);
    const Box order{ { 185.0f, 30.0f }, { 390.0f, 90.0f } };
    const Box money{ { 140.0f, 60.0f }, { 305.0f, 240.0f } };
    EXPECT_EQ(HudLayout::keepApart(money, { order }, screen), glm::vec2(0.0f, 34.0f)); // no band: down, into 264..616
    const Box band{ { 0.0f, 264.0f }, { 400.0f, 616.0f } };                              // 0.3 .. 0.7 of the height
    EXPECT_EQ(HudLayout::keepApart(money, { order, band }, screen), glm::vec2(-124.0f, 0.0f)); // left of the order
}

TEST(HudLayout, NameChipsOfPartsSideBySideDoNotTouch) {
    using Box = HudLayout::Box;
    const glm::vec2 screen(400.0f, 880.0f);
    // G504 (KD at 400x880, n130): "Money and level" and "Skill points" stacked 4 px apart; both chips went above their
    // boxes, so the second chip lay over the first part's bottom edge.
    const std::vector<Box> boxes{ Box{ { 20.0f, 100.0f }, { 220.0f, 160.0f } }, Box{ { 20.0f, 164.0f }, { 220.0f, 200.0f } } };
    const std::vector<glm::vec2> sizes{ { 120.0f, 18.0f }, { 90.0f, 18.0f } };
    const std::vector<glm::vec2> at = HudLayout::placeChips(boxes, sizes, screen);
    ASSERT_EQ(at.size(), 2u);
    EXPECT_EQ(at[0], glm::vec2(20.0f, 80.0f)); // the first: above its box, as before
    const Box c0{ at[0], at[0] + sizes[0] }, c1{ at[1], at[1] + sizes[1] };
    EXPECT_FALSE(HudLayout::overlaps(c0, c1));
    EXPECT_FALSE(HudLayout::overlaps(c1, boxes[0])); // the second is not on the first part
    EXPECT_GE(at[1].y, boxes[1].lo.y);               // it goes under its own box (or inside it), not up over the first
    // A part at the screen's top: its chip goes under it, never off the screen.
    const std::vector<glm::vec2> top = HudLayout::placeChips({ Box{ { 10.0f, 0.0f }, { 200.0f, 40.0f } } }, { { 80.0f, 18.0f } }, screen);
    EXPECT_EQ(top[0], glm::vec2(10.0f, 42.0f));
    // A part at the right edge with a chip wider than it: the chip stays whole on the screen.
    const std::vector<glm::vec2> right = HudLayout::placeChips({ Box{ { 360.0f, 300.0f }, { 400.0f, 340.0f } } }, { { 100.0f, 18.0f } }, screen);
    EXPECT_LE(right[0].x + 100.0f, screen.x);
    EXPECT_GE(right[0].x, 0.0f);
}

TEST(HudLayout, SavesOnlyWhatChangedAndReadsItBack) {
    HudLayout layout;
    layout.moveBy(HudShape::Landscape, "board", { 0.2f, 0.1f });
    layout.scaleBy(HudShape::Portrait, "meters", 1.5f);
    layout.setHidden(HudShape::Portrait, "ranking", true);
    const nlohmann::json j = layout.save();
    EXPECT_EQ(j["landscape"].size(), 1u);
    EXPECT_EQ(j["portrait"].size(), 2u);
    HudLayout back;
    ASSERT_TRUE(back.load(j));
    EXPECT_EQ(back.placement(HudShape::Landscape, "board"), layout.placement(HudShape::Landscape, "board"));
    EXPECT_FLOAT_EQ(back.placement(HudShape::Portrait, "meters").scale, 1.5f);
    EXPECT_TRUE(back.placement(HudShape::Portrait, "ranking").hidden);
    // Bad entries are skipped, a non-object is refused.
    HudLayout bad;
    EXPECT_TRUE(bad.load(nlohmann::json::parse(R"({"landscape": {"a": 3, "b": {"scale": "big"}, "": {"x": 1}}})")));
    EXPECT_TRUE(bad.empty(HudShape::Landscape));
    EXPECT_FALSE(bad.load(nlohmann::json::array()));
}

} // namespace
