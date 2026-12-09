// Settings::stillPartsRest: the still part of a heap rests early (research/contact-theory.md, section 43). A body that
// has been still for half a second is held still; these are the cases where it must be let go again.
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace {
using World = khy::RigidWorld;

World::Settings early(bool on = true) {
    World::Settings s;
    s.threads = 0;
    s.stillPartsRest = on;
    s.stillPartsRestAfter = 0.25f; // before a lone body falls asleep by itself (half a second), so one box is enough to test with
    return s;
}
World::BodyId ground(World& w) {
    World::BodyDesc g;
    g.shape = World::Shape::Box;
    g.motion = World::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    return w.add(g);
}
World::BodyId box(World& w, const glm::vec3& at, float half = 0.25f) {
    World::BodyDesc d;
    d.halfExtents = glm::vec3(half);
    d.position = at;
    return w.add(d);
}
// Steps until `count` bodies are held still; false if that never happens within 3 s.
bool stepUntilHeld(World& w, size_t count) {
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        if (w.heldBodyCount() == count) return true;
    }
    return false;
}
void run(World& w, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) w.step(1.0f / 60.0f);
}
} // namespace

TEST(StillPartsRest, OffByDefaultNothingIsHeld) {
    World w(early(false));
    ground(w);
    box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        EXPECT_EQ(w.heldBodyCount(), 0u);
    }
}

TEST(StillPartsRest, AStillBodyIsHeldAndThenSleepsAsAnyOther) {
    World w(early());
    ground(w);
    const auto b = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    const float mass = w.mass(b);
    ASSERT_GT(mass, 0.0f);
    ASSERT_TRUE(stepUntilHeld(w, 1));
    EXPECT_FLOAT_EQ(w.mass(b), mass); // it weighs what it did
    EXPECT_FALSE(w.isActive(b));
    std::vector<World::BodyBox> boxes;
    w.bodiesInBox(glm::vec3(-1.0f), glm::vec3(1.0f), boxes, false);
    bool seen = false;
    for (const World::BodyBox& k : boxes)
        if (k.id == b) {
            seen = true;
            EXPECT_EQ(k.motion, World::Motion::Dynamic); // and is a loose body to whoever asks
        }
    EXPECT_TRUE(seen);
    run(w, 1.5f);
    EXPECT_EQ(w.heldBodyCount(), 0u); // nothing awake near it: an ordinary sleeping body again
    EXPECT_FALSE(w.isActive(b));
    EXPECT_NEAR(w.position(b).y, 0.25f, 0.01f);
    // And as any sleeping body it is woken and pushed by what lands on it.
    box(w, glm::vec3(0.1f, 2.0f, 0.0f));
    run(w, 1.0f);
    EXPECT_NEAR(w.position(b).y, 0.25f, 0.02f);
}

TEST(StillPartsRest, WhatStoodOnARemovedBodyFalls) {
    World w(early());
    ground(w);
    const auto under = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    const auto top = box(w, glm::vec3(0.0f, 0.75f, 0.0f));
    ASSERT_TRUE(stepUntilHeld(w, 2));
    w.remove(under);
    run(w, 1.5f);
    EXPECT_NEAR(w.position(top).y, 0.25f, 0.02f);
}

TEST(StillPartsRest, WhatStoodOnABodyThatIsPulledAwayFalls) {
    World w(early());
    ground(w);
    const auto under = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    const auto top = box(w, glm::vec3(0.0f, 0.75f, 0.0f));
    ASSERT_TRUE(stepUntilHeld(w, 2));
    w.setTransform(under, glm::vec3(3.0f, 0.25f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)); // gone from under it at once
    run(w, 1.5f);
    EXPECT_NEAR(w.position(top).y, 0.25f, 0.02f);
    EXPECT_NEAR(w.position(top).x, 0.0f, 0.1f);
}

TEST(StillPartsRest, AHeldBodyIsKnockedAwayByAThrownOneAsWithoutTheSetting) {
    float moved[2] = {0.0f, 0.0f};
    for (int on = 0; on < 2; ++on) {
        World w(early(on == 1));
        ground(w);
        const auto target = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
        if (on) {
            ASSERT_TRUE(stepUntilHeld(w, 1));
        } else {
            run(w, 0.6f);
        }
        World::BodyDesc ball;
        ball.shape = World::Shape::Sphere;
        ball.radius = 0.15f;
        ball.position = glm::vec3(-3.0f, 0.3f, 0.0f);
        ball.velocity = glm::vec3(12.0f, 0.0f, 0.0f);
        w.add(ball);
        run(w, 2.0f);
        moved[on] = w.position(target).x;
    }
    EXPECT_GT(moved[0], 0.05f);
    EXPECT_GT(moved[1], 0.6f * moved[0]); // the hit carries over: it is let go before the ball arrives
}

// G480: a piece set flying right beside a held body (a blast's piece, born between two steps) meets it in its first
// step. The held body is let go before that step, not after it, so the piece knocks it away as it would a sleeping one
// instead of bouncing off it as off a wall.
TEST(StillPartsRest, APieceSetFlyingRightBesideAHeldBodyKnocksItAwayAsWithoutTheSetting) {
    float moved[2] = {0.0f, 0.0f}, ballAfter[2] = {0.0f, 0.0f};
    for (int on = 0; on < 2; ++on) {
        World w(early(on == 1));
        ground(w);
        const auto target = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
        if (on) {
            ASSERT_TRUE(stepUntilHeld(w, 1));
        } else {
            run(w, 0.6f);
        }
        World::BodyDesc ball;
        ball.shape = World::Shape::Sphere;
        ball.radius = 0.15f;
        ball.mass = 20.0f;
        ball.position = glm::vec3(-0.42f, 0.25f, 0.0f); // 2 cm from the box: they meet in the first step
        ball.velocity = glm::vec3(12.0f, 0.0f, 0.0f);
        const auto b = w.add(ball);
        w.step(1.0f / 60.0f);
        ballAfter[on] = w.velocity(b).x;
        run(w, 2.0f);
        moved[on] = w.position(target).x;
    }
    EXPECT_GT(moved[0], 0.2f);
    EXPECT_NEAR(moved[1], moved[0], 0.15f * moved[0]);
    EXPECT_NEAR(ballAfter[1], ballAfter[0], 0.5f); // not bounced back off a wall
}

// A slow push is under the speed that lets a held body go at once, but it keeps coming: after half a second it counts.
TEST(StillPartsRest, AHeldBodyGivesWayToASlowPush) {
    float moved[2] = {0.0f, 0.0f};
    for (int on = 0; on < 2; ++on) {
        World w(early(on == 1));
        ground(w);
        const auto target = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
        World::BodyDesc d;
        d.halfExtents = glm::vec3(0.25f);
        d.position = glm::vec3(-0.6f, 0.25f, 0.0f);
        d.density = 8000.0f;
        d.friction = 0.0f; // slides, so the 10 cm/s it is given each step is what arrives
        const auto pusher = w.add(d);
        for (int i = 0; i < 60 * 6; ++i) { // 10 cm/s for 6 s: touches after 1 s
            w.setVelocity(pusher, glm::vec3(0.1f, 0.0f, 0.0f));
            w.step(1.0f / 60.0f);
            if (on && i == 50) { ASSERT_EQ(w.heldBodyCount(), 1u); }
        }
        moved[on] = w.position(target).x;
    }
    EXPECT_GT(moved[0], 0.2f);
    EXPECT_GT(moved[1], 0.7f * moved[0]);
}

// Held bodies don't feel each other: a tower of three held boxes whose lowest is shot out from under it must come down.
TEST(StillPartsRest, ATowerOfHeldBodiesFallsWhenTheLowestIsShotAway) {
    World w(early());
    ground(w);
    box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    box(w, glm::vec3(0.0f, 0.75f, 0.0f));
    const auto top = box(w, glm::vec3(0.0f, 1.25f, 0.0f));
    ASSERT_TRUE(stepUntilHeld(w, 3));
    World::BodyDesc ball;
    ball.shape = World::Shape::Sphere;
    ball.radius = 0.2f;
    ball.density = 8000.0f;
    ball.position = glm::vec3(-3.0f, 0.25f, 0.0f);
    ball.velocity = glm::vec3(25.0f, 0.0f, 0.0f);
    w.add(ball);
    run(w, 3.0f);
    EXPECT_LT(w.position(top).y, 1.0f);
    EXPECT_GT(w.position(top).y, 0.2f);
}

TEST(StillPartsRest, AHeldBodyIsPushedByABodyAGameMovesByHand) {
    World w(early());
    ground(w);
    const auto target = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    World::BodyDesc d;
    d.halfExtents = glm::vec3(0.25f);
    d.position = glm::vec3(-2.0f, 0.3f, 0.0f);
    d.motion = World::Motion::Kinematic;
    const auto pusher = w.add(d);
    ASSERT_TRUE(stepUntilHeld(w, 1));
    for (int i = 0; i < 120; ++i) { // slides 2 m along x in 2 s: through where the box stands
        const float x = -2.0f + 2.0f * float(i + 1) / 120.0f;
        w.moveKinematic(pusher, glm::vec3(x, 0.3f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f / 60.0f);
        w.step(1.0f / 60.0f);
    }
    EXPECT_GT(w.position(target).x, 0.4f); // pushed ahead of it, not passed through
}

TEST(StillPartsRest, AHeldBodyIsMovedByTheCallsThatMoveABody) {
    World w(early());
    ground(w);
    const auto a = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    const auto b = box(w, glm::vec3(2.0f, 0.25f, 0.0f));
    const auto c = box(w, glm::vec3(4.0f, 0.25f, 0.0f));
    ASSERT_TRUE(stepUntilHeld(w, 3));
    w.setVelocity(a, glm::vec3(0.0f, 4.0f, 0.0f));
    w.addImpulse(b, glm::vec3(0.0f, 4.0f * w.mass(b), 0.0f), w.centerOfMass(b));
    w.addVelocity(c, glm::vec3(0.0f, 4.0f, 0.0f));
    run(w, 0.3f);
    EXPECT_GT(w.position(a).y, 0.5f);
    EXPECT_GT(w.position(b).y, 0.5f);
    EXPECT_GT(w.position(c).y, 0.5f);
}

TEST(StillPartsRest, ABodyWithAJointIsNeverHeld) {
    World w(early());
    ground(w);
    const auto b = box(w, glm::vec3(0.0f, 0.25f, 0.0f));
    World::JointDesc j;
    j.a = b;
    j.anchor = glm::vec3(0.0f, 0.5f, 0.0f);
    ASSERT_NE(w.addJoint(j), 0u);
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        EXPECT_EQ(w.heldBodyCount(), 0u);
    }
}

TEST(StillPartsRest, ACharacterWalkingIntoAHeldBodyMovesIt) {
    float moved[2] = {0.0f, 0.0f};
    for (int on = 0; on < 2; ++on) {
        World w(early(on == 1));
        ground(w);
        const auto b = box(w, glm::vec3(0.0f, 0.6f, 0.0f), 0.6f); // too big to step onto: pushed
        World::CharacterDesc cd;
        cd.position = glm::vec3(-2.0f, 0.0f, 0.0f);
        cd.pushStrength = 40000.0f;
        const auto ch = w.addCharacter(cd);
        if (on) {
            ASSERT_TRUE(stepUntilHeld(w, 1));
        } else {
            run(w, 0.6f);
        }
        World::CharacterInput in;
        in.move = glm::vec3(2.0f, 0.0f, 0.0f);
        for (int i = 0; i < 180; ++i) {
            w.setCharacterInput(ch, in);
            w.step(1.0f / 60.0f);
        }
        moved[on] = w.position(b).x;
    }
    EXPECT_GT(moved[0], 0.05f);
    EXPECT_GT(moved[1], 0.6f * moved[0]);
}

// A heap comes to the same rest with the setting as without: nothing sinks, nothing hangs, everything sleeps, and no
// body stays held once the heap is asleep.
TEST(StillPartsRest, AHeapEndsAsItDoesWithoutTheSetting) {
    float top[2] = {0.0f, 0.0f}, mean[2] = {0.0f, 0.0f};
    for (int on = 0; on < 2; ++on) {
        World w(early(on == 1));
        ground(w);
        for (int side = 0; side < 4; ++side) {
            World::BodyDesc wall;
            wall.shape = World::Shape::Box;
            wall.motion = World::Motion::Static;
            const bool alongX = side < 2;
            const float at = (side % 2 ? 1.0f : -1.0f) * 1.05f;
            wall.halfExtents = alongX ? glm::vec3(1.1f, 3.0f, 0.05f) : glm::vec3(0.05f, 3.0f, 1.0f);
            wall.position = alongX ? glm::vec3(0.0f, 3.0f, at) : glm::vec3(at, 3.0f, 0.0f);
            w.add(wall);
        }
        std::vector<World::BodyId> ids;
        for (int n = 0; n < 120; ++n) {
            const int layer = n / 9, cell = n % 9;
            ids.push_back(box(w, glm::vec3((float(cell % 3) - 1.0f) * 0.6f + 0.02f * float(layer % 3), 0.4f + 0.6f * float(layer), (float(cell / 3) - 1.0f) * 0.6f), 0.2f));
        }
        size_t most = 0;
        for (int i = 0; i < 20 * 60; ++i) {
            w.step(1.0f / 60.0f);
            most = std::max(most, w.heldBodyCount());
        }
        EXPECT_EQ(w.activeBodyCount(), 0u) << "setting " << on;
        EXPECT_EQ(w.heldBodyCount(), 0u) << "setting " << on;
        if (on) {
            EXPECT_GT(most, 30u); // the setting did hold a good part of the heap while the rest moved
        }
        for (auto id : ids) {
            const float y = w.position(id).y;
            EXPECT_GT(y, 0.15f);
            top[on] = std::max(top[on], y);
            mean[on] += y / float(ids.size());
        }
    }
    EXPECT_NEAR(top[1], top[0], 0.25f * top[0]);
    EXPECT_NEAR(mean[1], mean[0], 0.1f * mean[0]);
}
