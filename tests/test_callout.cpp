// The pickup callout's layout (khy/Callout.h): where the panel sits beside the
// crosshair and where the line from the dot meets it.
#include "khy/Callout.h"

#include <gtest/gtest.h>

namespace {
const glm::vec2 kMin(0.0f, 0.0f), kMax(1920.0f, 1080.0f), kCross(960.0f, 540.0f), kPanel(240.0f, 70.0f);
}

TEST(Callout, PanelSitsRightAndBelowTheCrosshair) {
    const khy::CalloutLayout l = khy::layoutCallout({ 700.0f, 420.0f }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_GT(l.panelMin.x, kCross.x);
    EXPECT_GT(l.panelMin.y, kCross.y);
    EXPECT_FLOAT_EQ(l.panelMax.x - l.panelMin.x, kPanel.x);
    EXPECT_FLOAT_EQ(l.panelMax.y - l.panelMin.y, kPanel.y);
}

TEST(Callout, LineEndsOnTheNearEdge) {
    // A dot to the left of the panel: the line meets the panel's left edge.
    const khy::CalloutLayout left = khy::layoutCallout({ 700.0f, 420.0f }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_TRUE(left.dotOnScreen);
    EXPECT_FLOAT_EQ(left.lineTo.x, left.panelMin.x);
    EXPECT_FLOAT_EQ(left.lineFrom.x, 700.0f);
    // A dot to the right of it: the right edge.
    const khy::CalloutLayout right = khy::layoutCallout({ 1700.0f, 420.0f }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_FLOAT_EQ(right.lineTo.x, right.panelMax.x);
    // A dot above the panel: the top edge, under the dot.
    const khy::CalloutLayout above = khy::layoutCallout({ 1250.0f, 300.0f }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_FLOAT_EQ(above.lineTo.y, above.panelMin.y);
}

TEST(Callout, PanelFlipsLeftNearTheRightEdgeAndStaysInside) {
    // A split screen's right half: the crosshair sits near the view's right edge.
    const khy::CalloutLayout l = khy::layoutCallout({ 1500.0f, 500.0f }, true, { 1800.0f, 540.0f }, { 960.0f, 0.0f }, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_LT(l.panelMax.x, 1800.0f);
    EXPECT_GE(l.panelMin.x, 960.0f);
    // At the bottom: pulled up into the view.
    const khy::CalloutLayout low = khy::layoutCallout({ 900.0f, 900.0f }, true, { 960.0f, 1070.0f }, kMin, kMax, kPanel, 46.0f, 1.0f);
    EXPECT_LE(low.panelMax.y, 1080.0f);
}

TEST(Callout, PanelNeverCoversTheThing) {
    // A dot anywhere around the panel's usual place: the panel moves off it, stays
    // in the view and off the crosshair.
    for (int axStep = 0; 970.0f + float(axStep) * 5.0f <= 1280.0f; ++axStep) {
        const float ax = 970.0f + float(axStep) * 5.0f;
        for (int ayStep = 0; 545.0f + float(ayStep) * 5.0f <= 680.0f; ++ayStep) {
            const float ay = 545.0f + float(ayStep) * 5.0f;
            const khy::CalloutLayout l = khy::layoutCallout({ ax, ay }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f);
            const bool under = ax > l.panelMin.x - 10.0f && ax < l.panelMax.x + 10.0f && ay > l.panelMin.y - 10.0f && ay < l.panelMax.y + 10.0f;
            const bool onCross = kCross.x > l.panelMin.x && kCross.x < l.panelMax.x && kCross.y > l.panelMin.y && kCross.y < l.panelMax.y;
            EXPECT_FALSE(under) << ax << "," << ay;
            EXPECT_FALSE(onCross) << ax << "," << ay;
            EXPECT_LE(l.panelMax.x, kMax.x);
            EXPECT_LE(l.panelMax.y, kMax.y);
        }
    }
}

TEST(Callout, OffScreenOrBehindHasNoDotAndNoLine) {
    EXPECT_FALSE(khy::layoutCallout({ 5000.0f, 100.0f }, true, kCross, kMin, kMax, kPanel, 46.0f, 1.0f).dotOnScreen);
    EXPECT_FALSE(khy::layoutCallout({ 900.0f, 500.0f }, false, kCross, kMin, kMax, kPanel, 46.0f, 1.0f).dotOnScreen);
}

TEST(Callout, ConditionText) {
    EXPECT_EQ(khy::conditionText(0.26f), "26%");
    EXPECT_EQ(khy::conditionText(1.4f), "100%");
    EXPECT_EQ(khy::conditionText(-1.0f), "");
    EXPECT_EQ(khy::conditionTier(0.9f), 0);
    EXPECT_EQ(khy::conditionTier(0.45f), 1);
    EXPECT_EQ(khy::conditionTier(0.1f), 2);
}
