#include "khy/Viewports.h"

#include <gtest/gtest.h>

#include <utility>
#include <vector>

namespace {

uint64_t area(const khy::PixelRect& r) { return static_cast<uint64_t>(r.width) * r.height; }

} // namespace

// Every layout covers the window without overlap: the pixel areas add up
// to the whole (three players leave one quarter empty).
TEST(Viewports, SplitScreenTilesTheWindow) {
    const khy::PixelSize odd{ 1281, 721 }; // odd sizes: halves don't divide evenly
    for (int n = 1; n <= 4; ++n) {
        for (bool side : { true, false }) {
            const auto views = khy::splitScreen(n, side);
            ASSERT_EQ(static_cast<int>(views.size()), n);
            uint64_t total = 0;
            for (const auto& v : views) total += area(khy::viewPixels(v, odd));
            const uint64_t whole = static_cast<uint64_t>(odd.width) * odd.height;
            if (n == 3) EXPECT_LT(total, whole);
            else EXPECT_EQ(total, whole) << n << " views";
        }
    }
    EXPECT_EQ(khy::splitScreen(0).size(), 1u);
    EXPECT_EQ(khy::splitScreen(9).size(), 4u);
}

TEST(Viewports, TwoPlayersSideBySideOrStacked) {
    const khy::PixelSize e{ 1280, 720 };
    auto side = khy::splitScreen(2, true);
    khy::PixelRect right = khy::viewPixels(side[1], e);
    EXPECT_EQ(right.x, 640);
    EXPECT_EQ(right.height, 720u);
    EXPECT_NEAR(khy::viewAspect(side[0], e), 640.0f / 720.0f, 1e-4f);
    auto stacked = khy::splitScreen(2, false);
    khy::PixelRect bottom = khy::viewPixels(stacked[1], e);
    EXPECT_EQ(bottom.y, 360);
    EXPECT_EQ(bottom.width, 1280u);
}

// Neighbours meet exactly: the left view ends where the right one starts.
TEST(Viewports, NeighboursShareTheirEdge) {
    const khy::PixelSize e{ 1001, 555 };
    auto q = khy::splitScreen(4);
    khy::PixelRect a = khy::viewPixels(q[0], e), b = khy::viewPixels(q[1], e), c = khy::viewPixels(q[2], e);
    EXPECT_EQ(a.x + static_cast<int32_t>(a.width), b.x);
    EXPECT_EQ(a.y + static_cast<int32_t>(a.height), c.y);
    EXPECT_EQ(b.x + static_cast<int32_t>(b.width), 1001);
}

TEST(Viewports, PictureInPictureSitsInItsCorner) {
    const khy::PixelSize e{ 1000, 500 };
    khy::PixelRect tl = khy::viewPixels(khy::pictureInPicture(0, 0.25f, 0.02f), e);
    EXPECT_EQ(tl.x, 20);
    EXPECT_EQ(tl.y, 10);
    EXPECT_EQ(tl.width, 250u);
    khy::PixelRect br = khy::viewPixels(khy::pictureInPicture(3, 0.25f, 0.02f), e);
    EXPECT_EQ(br.x + static_cast<int32_t>(br.width), 980);
    EXPECT_EQ(br.y + static_cast<int32_t>(br.height), 490);
    // Same shape as the window.
    EXPECT_NEAR(khy::viewAspect(khy::pictureInPicture(1), e), 2.0f, 0.02f);
}

TEST(Viewports, PlayerViewsSplitForThePlayersIn) {
    // One in: the whole window for player 1, nothing for the others.
    const std::vector<khy::ViewRect> one = khy::playerViews({ true, false, false, false });
    EXPECT_FLOAT_EQ(one[0].w, 1.0f);
    EXPECT_FLOAT_EQ(one[0].h, 1.0f);
    for (size_t i = 1; i < one.size(); ++i) {
        EXPECT_FLOAT_EQ(one[i].w, 0.0f) << i;
        EXPECT_FLOAT_EQ(one[i].h, 0.0f) << i;
    }
    // Players 1, 3 and 4 in (2 left): three views in their order, player 2 none.
    const std::vector<khy::ViewRect> v = khy::playerViews({ true, false, true, true });
    const std::vector<khy::ViewRect> three = khy::splitScreen(3);
    ASSERT_EQ(v.size(), 4u);
    for (auto [i, k] : { std::pair<int, int>{ 0, 0 }, { 2, 1 }, { 3, 2 } }) {
        EXPECT_FLOAT_EQ(v[static_cast<size_t>(i)].x, three[static_cast<size_t>(k)].x) << i;
        EXPECT_FLOAT_EQ(v[static_cast<size_t>(i)].y, three[static_cast<size_t>(k)].y) << i;
        EXPECT_FLOAT_EQ(v[static_cast<size_t>(i)].w, three[static_cast<size_t>(k)].w) << i;
    }
    EXPECT_FLOAT_EQ(v[1].w, 0.0f);
    EXPECT_FLOAT_EQ(khy::playerViews({ true, false }, false)[1].w, 0.0f); // split off: still none for one not in
    // Four in: quarters; split off: the whole window each.
    const std::vector<khy::ViewRect> four = khy::playerViews({ true, true, true, true });
    EXPECT_FLOAT_EQ(four[3].x, 0.5f);
    EXPECT_FLOAT_EQ(four[3].y, 0.5f);
    EXPECT_FLOAT_EQ(four[3].w, 0.5f);
    for (const khy::ViewRect& r : khy::playerViews({ true, true, true, true }, false)) EXPECT_FLOAT_EQ(r.w, 1.0f);
    // Two stacked: one above the other.
    const std::vector<khy::ViewRect> two = khy::playerViews({ true, true }, true, false);
    EXPECT_FLOAT_EQ(two[1].y, 0.5f);
    EXPECT_FLOAT_EQ(two[1].w, 1.0f);
    EXPECT_TRUE(khy::playerViews({}).empty());
}
