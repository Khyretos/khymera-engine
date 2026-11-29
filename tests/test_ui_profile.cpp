#include "khy/UiProfile.h"

#include <gtest/gtest.h>

using khy::ScreenRect;
using khy::UiProfile;

TEST(UiProfile, FollowsTheTargetUnlessOverridden) {
    EXPECT_EQ(khy::uiProfileForTarget("android"), UiProfile::Phone);
    EXPECT_EQ(khy::uiProfileForTarget("ios"), UiProfile::Phone);
    EXPECT_EQ(khy::uiProfileForTarget("steam-deck"), UiProfile::Console);
    EXPECT_EQ(khy::uiProfileForTarget("desktop-high"), UiProfile::Desktop);
    EXPECT_EQ(khy::uiProfileForTarget("desktop-high", "phone"), UiProfile::Phone);
    EXPECT_EQ(khy::uiProfileForTarget("android", "nonsense"), UiProfile::Phone);
    EXPECT_STREQ(khy::uiProfileName(UiProfile::Console), "console");
}

TEST(UiProfile, SafeRectKeepsClearOfBarsAndTheMargin) {
    // No system insets, no margin: the whole screen.
    EXPECT_EQ(khy::safeScreenRect(1000, 500, {}, 0), (ScreenRect{ 0, 0, 1000, 500 }));
    // A margin on every side.
    EXPECT_EQ(khy::safeScreenRect(1000, 500, {}, 10), (ScreenRect{ 10, 10, 980, 480 }));
    // A navigation bar on the right (landscape) and a status bar on top:
    // the larger of the bar and the margin wins on each side.
    EXPECT_EQ(khy::safeScreenRect(1000, 500, { 0, 30, 920, 470 }, 10), (ScreenRect{ 10, 30, 910, 460 }));
    // Nonsense insets (half the screen gone) are ignored.
    EXPECT_EQ(khy::safeScreenRect(1000, 500, { 0, 0, 100, 500 }, 0), (ScreenRect{ 0, 0, 1000, 500 }));
}
