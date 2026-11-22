// Task 217b: the crowd town's share of each frame while it goes up behind the
// menu (demos/crowd_demo/src/TownStream.h): what a 60 fps frame has left.

#include "../demos/crowd_demo/src/TownStream.h"
#include "kke/Steps.h"

#include <gtest/gtest.h>

using kke_crowd::townShareMs;
using kke_crowd::TownShare;

TEST(TownStream, AFastFrameGivesTheTownTheRestOf60Fps) {
    // 8 ms frames (120 fps menu) of which the town took 2: 6 ms of other work, 9 left.
    EXPECT_DOUBLE_EQ(townShareMs(8.0, 2.0), 9.0);
}

TEST(TownStream, ASlowFrameStillMovesTheTownALittle) {
    // 45 ms frames with the town at 6 ms: 39 ms of other work, so only the least.
    EXPECT_DOUBLE_EQ(townShareMs(45.0, 6.0), TownShare{}.minMs);
}

TEST(TownStream, NeverAHitch) {
    // A frame with nearly nothing else to do: the share stops at the most.
    EXPECT_DOUBLE_EQ(townShareMs(1.0, 0.5), TownShare{}.maxMs);
}

TEST(TownStream, TheFirstFrameTakesTheLeast) {
    EXPECT_DOUBLE_EQ(townShareMs(0.0, 0.0), TownShare{}.minMs);
}

TEST(TownStream, ShareAndFrameStayAt60FpsWhereTheRestAllows) {
    // The share plus the rest of the frame: 15 ms whenever the rest is 3..13.5 ms.
    for (const double rest : kke::steps<double>(3.0, 13.5, 0.5)) {
        const double share = townShareMs(rest + 4.0, 4.0);
        EXPECT_NEAR(share + rest, TownShare{}.targetMs, 1e-9) << "rest " << rest;
    }
}
