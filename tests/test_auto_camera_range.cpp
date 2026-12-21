// khy/AutoCameraRange.h (G899 step 7): the far plane the auto camera raised to frame a scene goes back to the game's
// own range once the game takes the camera.
#include "khy/AutoCameraRange.h"

#include <gtest/gtest.h>

TEST(AutoCameraRange, TheGamesRangeComesBackWhenItTakesTheCamera) {
    khy::AutoCameraRange r;
    // KD: look.lua asked for 900 m, the moved town needs 2,646 m to be framed whole.
    EXPECT_FLOAT_EQ(r.raise(900.0f, 2646.0f), 2646.0f);
    // Things come or go and it frames again, deeper: the game's 900 is still what comes back.
    EXPECT_FLOAT_EQ(r.raise(2646.0f, 2800.0f), 2800.0f);
    EXPECT_FLOAT_EQ(r.handBack(2800.0f), 900.0f);
    // Nothing is borrowed any more: a second hand back keeps what is there.
    EXPECT_FLOAT_EQ(r.handBack(900.0f), 900.0f);
}

TEST(AutoCameraRange, ASceneInsideTheRangeChangesNothing) {
    khy::AutoCameraRange r;
    EXPECT_FLOAT_EQ(r.raise(900.0f, 40.0f), 900.0f);
    EXPECT_FLOAT_EQ(r.handBack(900.0f), 900.0f);
}

TEST(AutoCameraRange, ARangeTheGameSetItselfIsKept) {
    khy::AutoCameraRange r;
    r.raise(100.0f, 500.0f);
    // The game called camera.range(1200) while the auto camera still had it, then took the camera.
    EXPECT_FLOAT_EQ(r.handBack(1200.0f), 1200.0f);
    // Set while framed again: that range is the one remembered.
    r.raise(300.0f, 500.0f);
    EXPECT_FLOAT_EQ(r.raise(250.0f, 600.0f), 600.0f);
    EXPECT_FLOAT_EQ(r.handBack(600.0f), 250.0f);
}
