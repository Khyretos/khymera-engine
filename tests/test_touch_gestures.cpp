#include "kke/TouchGestures.h"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

TEST(TouchGestures, OneFingerIsNotAGesture) {
    kke::TouchGestures g;
    g.fingerDown(1, { 100, 100 });
    g.fingerMove(1, { 200, 150 });
    EXPECT_EQ(g.fingers(), 1);
    EXPECT_FALSE(g.multiTouch());
    const auto f = g.take();
    EXPECT_FALSE(f.active);
    EXPECT_EQ(f.pan, glm::vec2(0.0f));
}

TEST(TouchGestures, TwoFingerDragPans) {
    kke::TouchGestures g;
    g.fingerDown(1, { 100, 100 });
    g.fingerDown(2, { 300, 100 });
    EXPECT_TRUE(g.multiTouch());
    g.fingerMove(1, { 110, 140 });
    g.fingerMove(2, { 310, 140 });
    const auto f = g.take();
    EXPECT_TRUE(f.active);
    EXPECT_NEAR(f.pan.x, 10.0f, 1e-4f);
    EXPECT_NEAR(f.pan.y, 40.0f, 1e-4f);
    EXPECT_NEAR(f.pinch, 1.0f, 1e-5f);
    EXPECT_NEAR(f.twist, 0.0f, 1e-5f);
    EXPECT_FALSE(g.take().active) << "take() resets";
}

TEST(TouchGestures, PinchAndTwist) {
    kke::TouchGestures g;
    g.fingerDown(7, { 100, 200 });
    g.fingerDown(9, { 300, 200 });
    g.fingerMove(9, { 500, 200 }); // spread to 2x
    auto f = g.take();
    EXPECT_NEAR(f.pinch, 2.0f, 1e-5f);
    g.fingerMove(7, { 300, 400 });  // the pair now points up-right: 45 deg counter-clockwise
    g.fingerMove(7, { 500, 400 });  // straight up on screen: 90 deg counter-clockwise from the start
    f = g.take();
    EXPECT_NEAR(f.twist, 1.5707963f, 1e-4f);
}

TEST(TouchGestures, ThirdFingerAndLiftingEndTheGestureCleanly) {
    kke::TouchGestures g;
    g.fingerDown(1, { 0, 0 });
    g.fingerDown(2, { 100, 0 });
    g.fingerDown(3, { 50, 50 });
    g.fingerMove(3, { 500, 500 }); // not one of the pair
    EXPECT_FALSE(g.take().active);
    g.fingerUp(1);
    EXPECT_TRUE(g.multiTouch()) << "still multi-touch until every finger is up";
    // Fingers 2 and 3 are the pair now; the change of pair makes no jump.
    g.fingerMove(2, { 110, 0 });
    const auto f = g.take();
    EXPECT_NEAR(f.pan.x, 5.0f, 1e-4f);
    g.fingerUp(2);
    g.fingerUp(3);
    g.fingerUp(42); // unknown: ignored
    EXPECT_EQ(g.fingers(), 0);
    EXPECT_FALSE(g.multiTouch());
    g.fingerMove(5, { 1, 1 }); // never went down: ignored
    EXPECT_FALSE(g.take().active);
}

TEST(TouchGestures, RepeatedDownAndClear) {
    kke::TouchGestures g;
    g.fingerDown(1, { 0, 0 });
    g.fingerDown(1, { 10, 0 });
    EXPECT_EQ(g.fingers(), 1);
    g.fingerDown(2, { 20, 0 });
    g.clear();
    EXPECT_EQ(g.fingers(), 0);
    EXPECT_FALSE(g.multiTouch());
}

// ENG-F47: taps, holds and swipes over time.
namespace {
using K = kke::TouchGesture::Kind;
std::vector<K> kinds(kke::GestureRecognizer& g) {
    std::vector<K> out;
    for (const kke::TouchGesture& e : g.take()) out.push_back(e.kind);
    return out;
}
} // namespace

TEST(GestureRecognizer, AQuickTouchIsATapAndTwoAreADoubleTap) {
    kke::GestureRecognizer g;
    g.fingerDown(1, { 100, 100 }, 0.0);
    g.fingerUp(1, 0.1);
    EXPECT_EQ(kinds(g), std::vector<K>{ K::Tap });
    g.fingerDown(2, { 105, 98 }, 0.25);
    g.fingerUp(2, 0.32);
    EXPECT_EQ(kinds(g), (std::vector<K>{ K::Tap, K::DoubleTap }));
    g.fingerDown(3, { 105, 98 }, 0.45); // a third: a new single tap
    g.fingerUp(3, 0.5);
    EXPECT_EQ(kinds(g), std::vector<K>{ K::Tap });
}

TEST(GestureRecognizer, TapsFarApartOrSlowAreNotADoubleTap) {
    kke::GestureRecognizer g;
    g.fingerDown(1, { 100, 100 }, 0.0);
    g.fingerUp(1, 0.1);
    g.fingerDown(2, { 400, 100 }, 0.2);
    g.fingerUp(2, 0.25);
    EXPECT_EQ(kinds(g), (std::vector<K>{ K::Tap, K::Tap }));
    g.fingerDown(3, { 400, 100 }, 1.0);
    g.fingerUp(3, 1.5); // held too long for a tap
    EXPECT_TRUE(kinds(g).empty());
}

TEST(GestureRecognizer, HoldingStillIsALongPressOnce) {
    kke::GestureRecognizer g;
    g.fingerDown(1, { 100, 100 }, 0.0);
    g.update(0.3);
    EXPECT_TRUE(kinds(g).empty());
    g.fingerMove(1, { 105, 103 }, 0.4); // within the slop
    g.update(0.55);
    EXPECT_EQ(kinds(g), std::vector<K>{ K::LongPress });
    g.update(1.0);
    g.fingerUp(1, 1.2);
    EXPECT_TRUE(kinds(g).empty()); // no tap after it either
}

TEST(GestureRecognizer, QuickStrokesAreSwipesByDirection) {
    kke::GestureRecognizer g;
    const struct { glm::vec2 to; K kind; } strokes[] = {
        { { 100, -50 }, K::SwipeUp }, { { 100, 250 }, K::SwipeDown }, { { -60, 100 }, K::SwipeLeft }, { { 260, 110 }, K::SwipeRight } };
    double t = 0.0;
    uint64_t id = 1;
    for (const auto& s : strokes) {
        g.fingerDown(id, { 100, 100 }, t);
        g.fingerMove(id, (glm::vec2(100, 100) + s.to) * 0.5f, t + 0.1);
        g.fingerMove(id, s.to, t + 0.2);
        g.fingerUp(id, t + 0.25);
        EXPECT_EQ(kinds(g), std::vector<K>{ s.kind }) << kke::TouchGesture::name(s.kind);
        t += 1.0;
        ++id;
    }
    // Diagonal, or slow: no swipe.
    g.fingerDown(9, { 100, 100 }, 10.0);
    g.fingerMove(9, { 200, 200 }, 10.2);
    g.fingerUp(9, 10.25);
    g.fingerDown(10, { 100, 100 }, 11.0);
    g.fingerMove(10, { 300, 100 }, 11.9);
    g.fingerUp(10, 12.0);
    EXPECT_TRUE(kinds(g).empty());
}

TEST(GestureRecognizer, TwoStillFingersTogetherAreATwoFingerTapNotTwoTaps) {
    kke::GestureRecognizer g;
    g.fingerDown(1, { 100, 100 }, 0.0);
    g.fingerDown(2, { 200, 100 }, 0.05);
    g.fingerUp(1, 0.15);
    g.fingerUp(2, 0.18);
    EXPECT_EQ(kinds(g), std::vector<K>{ K::TwoFingerTap });
    // A pinch is not.
    g.fingerDown(3, { 100, 100 }, 1.0);
    g.fingerDown(4, { 200, 100 }, 1.02);
    g.fingerMove(4, { 300, 100 }, 1.1);
    g.fingerUp(3, 1.15);
    g.fingerUp(4, 1.16);
    EXPECT_TRUE(kinds(g).empty());
}

TEST(GestureRecognizer, NamesRoundTrip) {
    for (int k = 0; k <= static_cast<int>(K::TwoFingerTap); ++k) {
        K back;
        ASSERT_TRUE(kke::TouchGesture::fromName(kke::TouchGesture::name(static_cast<K>(k)), back));
        EXPECT_EQ(static_cast<int>(back), k);
    }
    K hold;
    EXPECT_TRUE(kke::TouchGesture::fromName("hold", hold));
    EXPECT_EQ(hold, K::LongPress);
    EXPECT_FALSE(kke::TouchGesture::fromName("wave", hold));
}

// Task 218-6: more fingers than two are no gesture of their own and never lose the first two's pinch.
TEST(TouchGestures, TenFingersOnTheGlassStillPinchWithTheFirstTwo) {
    kke::TouchGestures g;
    g.fingerDown(1, { 100, 200 });
    g.fingerDown(2, { 300, 200 });
    for (uint64_t i = 3; i <= 10; ++i) g.fingerDown(i, { 50.0f * static_cast<float>(i), 600.0f });
    EXPECT_EQ(g.fingers(), 10);
    g.fingerMove(2, { 500, 200 }); // spread to 2x
    const auto f = g.take();
    EXPECT_TRUE(f.active);
    EXPECT_NEAR(f.pinch, 2.0f, 1e-4f);
    for (uint64_t i = 10; i >= 1; --i) g.fingerUp(i);
    EXPECT_EQ(g.fingers(), 0);
}
