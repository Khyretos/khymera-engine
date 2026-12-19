// Walls off by themselves while the camera follows someone inside (khy/AutoSeeInside.h, row 31).
#include "khy/AutoSeeInside.h"

#include <gtest/gtest.h>

using khy::AutoSeeInside;

TEST(AutoSeeInside, WallsGoOffOnceTheOneFollowedIsInsideAndBackOnceOut) {
    AutoSeeInside a;
    bool walls = false; // off = true
    auto step = [&](bool following, bool inside, float dt) {
        const AutoSeeInside::Change c = a.update(following, inside, walls, dt);
        if (c.changed) walls = c.on;
    };
    step(true, false, 1.0f);
    EXPECT_FALSE(walls);
    step(true, true, 0.2f); // through the door: not yet
    EXPECT_FALSE(walls);
    step(true, true, 0.2f);
    EXPECT_TRUE(walls);
    EXPECT_TRUE(a.active());
    step(true, false, 0.5f); // a step outside the door: the house stays open
    EXPECT_TRUE(walls);
    step(true, true, 0.1f);
    step(true, false, 0.5f);
    EXPECT_TRUE(walls);
    step(true, false, 0.4f); // out 0.9 s
    EXPECT_FALSE(walls);
    EXPECT_FALSE(a.active());
}

TEST(AutoSeeInside, NotFollowingAnyoneCountsAsOut) {
    AutoSeeInside a;
    bool walls = false;
    auto step = [&](bool following, bool inside, float dt) {
        const AutoSeeInside::Change c = a.update(following, inside, walls, dt);
        if (c.changed) walls = c.on;
    };
    step(false, true, 1.0f); // someone inside, but the camera flies
    EXPECT_FALSE(walls);
    step(true, true, 0.5f);
    EXPECT_TRUE(walls);
    step(false, true, 1.0f); // the camera left them
    EXPECT_FALSE(walls);
}

TEST(AutoSeeInside, ThePlayersOwnChoiceStands) {
    AutoSeeInside a;
    // Walls off by hand: following someone in and out leaves them off.
    bool walls = true;
    auto step = [&](bool following, bool inside, float dt) {
        const AutoSeeInside::Change c = a.update(following, inside, walls, dt);
        if (c.changed) walls = c.on;
    };
    step(true, true, 1.0f);
    step(true, false, 2.0f);
    EXPECT_TRUE(walls);
    EXPECT_FALSE(a.active());
    // Walls on, followed inside: off; the player puts them back: they stay, while inside.
    walls = false;
    step(true, true, 0.5f);
    ASSERT_TRUE(walls);
    walls = false; // by hand
    step(true, true, 0.5f);
    step(true, true, 5.0f);
    EXPECT_FALSE(walls);
    // Out and in again: off again.
    step(true, false, 1.0f);
    step(true, true, 0.5f);
    EXPECT_TRUE(walls);
}

TEST(AutoSeeInside, SwitchedOffItChangesNothing) {
    AutoSeeInside a;
    a.enabled = false;
    EXPECT_FALSE(a.update(true, true, false, 5.0f).changed);
    EXPECT_FALSE(a.active());
}
