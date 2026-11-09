// KKE_WINDOW pins a run's window size over settings.json (kke/Window.h WindowPin).
#include "kke/Window.h"

#include <gtest/gtest.h>

#include <string>

using namespace kke;

TEST(WindowPin, ReadsWidthByHeight) {
    const WindowPin pin = windowPinFrom("1280x720");
    EXPECT_TRUE(pin.pinned());
    EXPECT_EQ(pin.width, 1280);
    EXPECT_EQ(pin.height, 720);
    EXPECT_EQ(windowPinFrom("720x1600").height, 1600);
}

TEST(WindowPin, UnsetOrUnreadableIsNotPinned) {
    EXPECT_FALSE(windowPinFrom(nullptr).pinned());
    EXPECT_FALSE(windowPinFrom("").pinned());
    EXPECT_FALSE(windowPinFrom("1280").pinned());
    EXPECT_FALSE(windowPinFrom("1280*720").pinned());
    EXPECT_FALSE(windowPinFrom("1280x720x2").pinned()); // a typo, not 1280 x 720
    EXPECT_FALSE(windowPinFrom("32x32").pinned());      // under 64 a side
    EXPECT_FALSE(windowPinFrom("99999x720").pinned());
}

// The task 15c bug: Kees's settings.json says 3820 x 2104, the benchmark says 1280 x 720.
TEST(WindowPin, PinnedSizeWinsOverTheSavedSize) {
    const WindowPin pin = windowPinFrom("1280x720");
    const WindowMode saved{ false, false, 3820, 2104 };
    EXPECT_EQ(windowModeFor(pin, saved), (WindowMode{ false, false, 1280, 720 }));
}

TEST(WindowPin, PinnedSizeWinsOverSavedFullScreen) {
    const WindowPin pin = windowPinFrom("1280x720");
    EXPECT_EQ(windowModeFor(pin, WindowMode{ true, false, 0, 0 }), (WindowMode{ false, false, 1280, 720 }));
    EXPECT_EQ(windowModeFor(pin, WindowMode{ true, true, 2560, 1440 }), (WindowMode{ false, false, 1280, 720 }));
}

TEST(WindowPin, WithoutAPinTheSavedModeIsUsed) {
    const WindowMode saved{ true, true, 2560, 1440 };
    EXPECT_EQ(windowModeFor(WindowPin{}, saved), saved);
    const WindowMode keep{ false, false, 0, 0 }; // windowed, keep the game's size
    EXPECT_EQ(windowModeFor(WindowPin{}, keep), keep);
}

// The log line names the saved mode it passed over. Full screen saves no size
// (0 x 0), so it used to print "the saved full screen 0 x 0".
TEST(WindowPin, SavedModeInWordsNeverSaysZeroByZero) {
    EXPECT_EQ(windowModeText(WindowMode{ true, false, 0, 0 }), "full screen at the desktop size");
    EXPECT_EQ(windowModeText(WindowMode{ true, true, 2560, 1440 }), "exclusive full screen 2560 x 1440");
    EXPECT_EQ(windowModeText(WindowMode{ false, false, 1600, 900 }), "window 1600 x 900");
    EXPECT_EQ(windowModeText(WindowMode{ false, false, 0, 0 }), "window at the game's own size");
    EXPECT_EQ(windowModeText(WindowMode{ true, false, 0, 0 }).find("0 x 0"), std::string::npos);
}
