// ENG-F19: 2D rigid bodies (kke::RigidWorld2D on Box2D) with the tilemaps and
// the kinematic characters of kke::World2D.

#include "kke/RigidWorld2D.h"
#include "kke/TwoD.h"
#include "GridAt.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using kke::Body2D;
using kke::RigidWorld2D;
using kke::Tilemap;
using kke::World2D;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// A room: floor on row 0, walls, a one-way ledge, a ramp.
Tilemap room() {
    Tilemap m;
    m.fromText({
                   "#..................#",
                   "#..................#",
                   "#.....===..........#",
                   "#..................#",
                   "#..............#...#",
                   "#.............##...#",
                   "#......../######...#",
                   "####################",
               },
               "#=/");
    m.setOneWay(2, true);
    m.setSlope(3, 0.0f, 1.0f);
    return m;
}

// One fixed tick the way ScriptTwoD runs it.
void tick(World2D& chars, RigidWorld2D& rigid, const Tilemap& map) {
    const Tilemap* maps[] = { &map };
    std::vector<World2D::Obstacle> obstacles;
    rigid.obstacles(obstacles);
    chars.setObstacles(std::move(obstacles));
    chars.step(kDt, maps);
    rigid.applyPushes(chars.pushes());
    rigid.setTiles(maps);
    rigid.syncCharacters(chars, kDt);
    rigid.step(kDt);
}

RigidWorld2D::ShapeDef box(float w, float h, float density = 1.0f) {
    RigidWorld2D::ShapeDef s;
    s.size = glm::vec2(w, h);
    s.density = density;
    return s;
}

RigidWorld2D::BodyDef at(float x, float y) {
    RigidWorld2D::BodyDef b;
    b.position = glm::vec2(x, y);
    return b;
}

} // namespace

TEST(RigidWorld2D, CratesFallOntoTheTilesAndRest) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    const int crate = rigid.add(at(3.5f, 5.0f), box(1.0f, 1.0f));
    ASSERT_NE(crate, 0);
    for (int i = 0; i < 180; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.position(crate).y, 1.5f, 0.02f); // on the floor (its top is y = 1)
    EXPECT_NEAR(rigid.angle(crate), 0.0f, 1e-3f);
    EXPECT_LT(glm::length(rigid.velocity(crate)), 0.01f);
    EXPECT_NEAR(rigid.mass(crate), 1.0f, 1e-4f); // 1 x 1 at density 1
}

TEST(RigidWorld2D, OneWayLedgesHoldFromAboveAndLetThingsThroughFromBelow) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    const int dropped = rigid.add(at(6.5f, 7.0f), box(0.6f, 0.6f));
    RigidWorld2D::BodyDef thrown = at(7.5f, 1.4f);
    thrown.velocity = glm::vec2(0.0f, 20.0f); // up through the ledge (its top is y = 6), to about y = 8
    const int up = rigid.add(thrown, box(0.6f, 0.6f));
    float highest = 0.0f;
    for (int i = 0; i < 240; ++i) {
        tick(chars, rigid, m);
        highest = std::max(highest, rigid.position(up).y);
    }
    EXPECT_NEAR(rigid.position(dropped).y, 6.3f, 0.03f); // stands on the ledge
    EXPECT_GT(highest, 6.3f);                             // went up through it
    EXPECT_TRUE(std::abs(rigid.position(up).y - 6.3f) < 0.03f || std::abs(rigid.position(up).y - 1.3f) < 0.03f)
        << "lands on the ledge or the floor, y " << rigid.position(up).y;
}

TEST(RigidWorld2D, BallsRollDownRamps) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    RigidWorld2D::ShapeDef ball;
    ball.type = RigidWorld2D::ShapeDef::Type::Circle;
    ball.radius = 0.3f;
    const int id = rigid.add(at(9.8f, 2.5f), ball); // on the ramp from (9, 1) to (10, 2)
    for (int i = 0; i < 60; ++i) tick(chars, rigid, m);
    EXPECT_LT(rigid.position(id).x, 8.5f); // rolled down to the left
    EXPECT_GT(rigid.spin(id), 0.5f);       // turning counter-clockwise as it goes left
}

TEST(RigidWorld2D, CharactersStandOnCratesAndPushThem) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    const int light = rigid.add(at(4.5f, 1.5f), box(1.0f, 1.0f));
    const int heavy = rigid.add(at(12.5f, 1.5f), box(1.0f, 1.0f, 40.0f));
    for (int i = 0; i < 30; ++i) tick(chars, rigid, m);
    // One drops onto the light crate; one walks into it, one into the heavy one.
    Body2D a;
    a.position = glm::vec2(4.5f, 4.0f);
    const int onTop = chars.add(a);
    Body2D b;
    b.position = glm::vec2(2.0f, 1.5f);
    const int pusher = chars.add(b);
    Body2D c;
    c.position = glm::vec2(10.0f, 1.5f);
    const int weak = chars.add(c);
    for (int i = 0; i < 30; ++i) tick(chars, rigid, m);
    EXPECT_TRUE(chars.find(onTop)->onGround);
    EXPECT_EQ(chars.find(onTop)->groundObstacle, light);
    EXPECT_NEAR(chars.find(onTop)->position.y - chars.find(onTop)->half.y, 2.0f, 0.03f); // on the crate's top
    chars.remove(onTop);
    const glm::vec2 lightStart = rigid.position(light), heavyStart = rigid.position(heavy);
    for (int i = 0; i < 90; ++i) {
        chars.find(pusher)->velocity.x = 4.0f;
        chars.find(weak)->velocity.x = 4.0f;
        tick(chars, rigid, m);
    }
    const float lightMoved = rigid.position(light).x - lightStart.x, heavyMoved = rigid.position(heavy).x - heavyStart.x;
    EXPECT_GT(lightMoved, 2.0f);              // pushed along at about walking speed
    EXPECT_LT(heavyMoved, lightMoved * 0.25f); // 40 times the mass barely moves
    EXPECT_GE(heavyMoved, 0.0f);
    EXPECT_LT(chars.find(pusher)->position.x + chars.find(pusher)->half.x, rigid.position(light).x - 0.45f); // never inside it
}

TEST(RigidWorld2D, MovingPlatformsCarryCharacters) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    RigidWorld2D::BodyDef lift = at(3.0f, 3.0f);
    lift.kind = RigidWorld2D::Kind::Kinematic;
    const int platform = rigid.add(lift, box(2.0f, 0.4f));
    Body2D rider;
    rider.position = glm::vec2(3.0f, 4.0f);
    const int id = chars.add(rider);
    for (int i = 0; i < 30; ++i) tick(chars, rigid, m); // land on it
    ASSERT_EQ(chars.find(id)->groundObstacle, platform);
    const float startX = chars.find(id)->position.x;
    for (int i = 0; i < 60; ++i) {
        rigid.moveTo(platform, glm::vec2(3.0f + 2.0f * float(i + 1) / 60.0f, 3.0f + 1.0f * float(i + 1) / 60.0f), 0.0f, kDt);
        tick(chars, rigid, m);
    }
    EXPECT_NEAR(rigid.position(platform).x, 5.0f, 0.01f);
    EXPECT_NEAR(chars.find(id)->position.x - startX, 2.0f, 0.1f); // rode along
    EXPECT_NEAR(chars.find(id)->position.y - chars.find(id)->half.y, 4.2f, 0.06f); // and up, on its top
    EXPECT_TRUE(chars.find(id)->onGround);
}

TEST(RigidWorld2D, ASeesawTipsUnderACharactersWeight) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    const int plank = rigid.add(at(5.0f, 2.0f), box(4.0f, 0.2f));
    RigidWorld2D::JointDef hinge;
    hinge.type = RigidWorld2D::JointType::Hinge;
    hinge.a = 0;
    hinge.b = plank;
    hinge.anchor = glm::vec2(5.0f, 2.0f);
    ASSERT_NE(rigid.joint(hinge), 0);
    Body2D kid;
    kid.position = glm::vec2(6.6f, 3.0f); // on the right end
    kid.mass = 5.0f;
    chars.add(kid);
    for (int i = 0; i < 120; ++i) tick(chars, rigid, m);
    EXPECT_LT(rigid.angle(plank), -0.2f); // the right end went down (clockwise)
    EXPECT_NEAR(rigid.position(plank).x, 5.0f, 0.01f); // on its hinge
}

TEST(RigidWorld2D, JointsHoldBodiesTogether) {
    World2D chars;
    RigidWorld2D rigid;
    const Tilemap m = room();
    const int bob = rigid.add(at(14.0f, 6.0f), box(0.3f, 0.3f));
    RigidWorld2D::JointDef rope;
    rope.type = RigidWorld2D::JointType::Distance;
    rope.a = 0;
    rope.b = bob;
    rope.anchor = glm::vec2(12.0f, 6.0f);
    rope.anchorB = glm::vec2(14.0f, 6.0f);
    const int j = rigid.joint(rope);
    ASSERT_NE(j, 0);
    float lowest = 99.0f;
    for (int i = 0; i < 90; ++i) {
        tick(chars, rigid, m);
        EXPECT_NEAR(glm::length(rigid.position(bob) - glm::vec2(12.0f, 6.0f)), 2.0f, 0.02f);
        lowest = std::min(lowest, rigid.position(bob).y);
    }
    EXPECT_LT(lowest, 4.2f); // swung down
    // A motor turns a wheel on a hinge.
    RigidWorld2D::ShapeDef disc;
    disc.type = RigidWorld2D::ShapeDef::Type::Circle;
    RigidWorld2D::BodyDef wheelDef = at(4.0f, 8.0f);
    wheelDef.gravityScale = 0.0f;
    const int wheel = rigid.add(wheelDef, disc);
    RigidWorld2D::JointDef axle;
    axle.b = wheel;
    axle.anchor = glm::vec2(4.0f, 8.0f);
    axle.motor = true;
    axle.motorSpeed = 3.0f;
    axle.maxMotor = 100.0f;
    const int ax = rigid.joint(axle);
    for (int i = 0; i < 60; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.spin(wheel), 3.0f, 0.05f);
    EXPECT_NEAR(rigid.jointSpeed(ax), 3.0f, 0.05f);
    rigid.setMotor(ax, -1.0f);
    for (int i = 0; i < 30; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.spin(wheel), -1.0f, 0.05f);
    rigid.remove(bob); // its joint goes with it
    EXPECT_FALSE(rigid.jointExists(j));
    EXPECT_TRUE(rigid.jointExists(ax));
}

TEST(RigidWorld2D, SensorsContactsRaysAndPoints) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    RigidWorld2D::BodyDef zoneDef = at(3.5f, 3.0f);
    zoneDef.kind = RigidWorld2D::Kind::Static;
    RigidWorld2D::ShapeDef zoneShape = box(1.0f, 1.0f);
    zoneShape.sensor = true;
    const int zone = rigid.add(zoneDef, zoneShape);
    const int crate = rigid.add(at(3.5f, 6.0f), box(0.5f, 0.5f));
    bool entered = false, landed = false;
    float landingSpeed = 0.0f;
    for (int i = 0; i < 120; ++i) {
        tick(chars, rigid, m);
        for (const auto& h : rigid.sensorHits()) entered = entered || (h.sensor == zone && h.visitor == crate && h.begin);
        for (const auto& c : rigid.contacts())
            if ((c.a == crate && c.b == 0) || (c.b == crate && c.a == 0)) {
                landed = true;
                landingSpeed = c.speed;
            }
    }
    EXPECT_TRUE(entered);
    EXPECT_TRUE(landed);
    EXPECT_GT(landingSpeed, 5.0f); // fell 4.75 units: about 17 units/s
    RigidWorld2D::RayHit hit;
    ASSERT_TRUE(rigid.raycast(glm::vec2(1.5f, 1.25f), glm::vec2(9.0f, 1.25f), hit));
    EXPECT_EQ(hit.body, crate);
    EXPECT_NEAR(hit.point.x, 3.25f, 0.02f);
    EXPECT_EQ(rigid.at(glm::vec2(3.5f, 1.25f)), std::vector<int>{ crate });
    ASSERT_TRUE(rigid.raycast(glm::vec2(5.5f, 5.0f), glm::vec2(5.5f, -1.0f), hit));
    EXPECT_EQ(hit.body, 0); // the floor
    EXPECT_NEAR(hit.point.y, 1.0f, 1e-3f);
}

TEST(RigidWorld2D, TheSameInputsGiveTheSameWorldBitForBit) {
    const Tilemap m = room();
    auto run = [&](float nudge) {
        World2D chars;
        RigidWorld2D rigid;
        for (int i = 0; i < 12; ++i) {
            const glm::vec2 cell = kke::test::gridAt(i, 4);
            rigid.add(at(3.0f + 0.37f * cell.x, 3.0f + 0.9f * cell.y), box(0.5f, 0.5f));
        }
        Body2D hero;
        hero.position = glm::vec2(1.5f, 1.5f);
        const int id = chars.add(hero);
        for (int i = 0; i < 300; ++i) {
            chars.find(id)->velocity.x = 3.0f;
            if (i == 100) rigid.impulse(1, glm::vec2(nudge, 0.0f));
            tick(chars, rigid, m);
        }
        return rigid.stateHash();
    };
    const uint64_t a = run(0.0f), b = run(0.0f), c = run(0.01f);
    EXPECT_NE(a, 0u);
    EXPECT_EQ(a, b);
    EXPECT_NE(a, c);
}

// ---- What a Box2D update may change without a compile error (task 102: v3.2 moved joints to
// local frames, changed the wheel joint's axis, reuses resting contacts). Each test says what a
// game sees, in world units, so it holds for any Box2D.

namespace {

RigidWorld2D::BodyDef floating(float x, float y, float angle = 0.0f) {
    RigidWorld2D::BodyDef b = at(x, y);
    b.angle = angle;
    b.gravityScale = 0.0f;
    return b;
}

float wrapAngle(float a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

} // namespace

TEST(RigidWorld2D, AWheelSpringsAlongItsAxisAndNowhereElse) {
    // The axis is given in the world; the chassis is made turned, so a wrong local frame shows.
    struct Case { glm::vec2 axis; float chassisAngle; };
    for (const Case c : { Case{ { 0.0f, 1.0f }, 0.0f }, Case{ { 1.0f, 0.0f }, 0.0f }, Case{ { 0.0f, 1.0f }, 1.5707963f }, Case{ { 0.6f, 0.8f }, 0.4f } }) {
        RigidWorld2D rigid;
        RigidWorld2D::BodyDef chassisDef = floating(5.0f, 5.0f, c.chassisAngle);
        chassisDef.fixedRotation = true;
        const int chassis = rigid.add(chassisDef, box(2.0f, 0.5f, 200.0f));
        RigidWorld2D::ShapeDef disc;
        disc.type = RigidWorld2D::ShapeDef::Type::Circle;
        disc.radius = 0.4f;
        const int wheel = rigid.add(floating(5.0f, 4.0f), disc);
        RigidWorld2D::JointDef j;
        j.type = RigidWorld2D::JointType::Wheel;
        j.a = chassis;
        j.b = wheel;
        j.anchor = glm::vec2(5.0f, 4.0f);
        j.axis = c.axis;
        j.hertz = 2.0f;
        j.damping = 0.1f;
        ASSERT_NE(rigid.joint(j), 0);
        const glm::vec2 side(-c.axis.y, c.axis.x);
        rigid.impulse(wheel, 0.5f * (c.axis + side)); // a knock half along the axis, half across it
        float along = 0.0f, across = 0.0f;
        for (int i = 0; i < 40; ++i) {
            rigid.step(kDt);
            const glm::vec2 rel = rigid.position(wheel) - rigid.position(chassis) - glm::vec2(0.0f, -1.0f);
            along = std::max(along, std::abs(glm::dot(rel, c.axis)));
            across = std::max(across, std::abs(glm::dot(rel, side)));
        }
        EXPECT_GT(along, 0.03f) << "axis " << c.axis.x << "," << c.axis.y << " chassis angle " << c.chassisAngle;
        EXPECT_LT(across, 0.01f) << "axis " << c.axis.x << "," << c.axis.y << " chassis angle " << c.chassisAngle;
    }
}

TEST(RigidWorld2D, AHingeReadsZeroAsMadeAndStopsAtItsLimits) {
    RigidWorld2D rigid;
    const int a = rigid.add(floating(4.0f, 4.0f, 0.7f), box(1.0f, 1.0f, 500.0f));
    const int b = rigid.add(floating(5.0f, 4.0f, -0.4f), box(1.0f, 0.2f));
    RigidWorld2D::JointDef hinge;
    hinge.a = a;
    hinge.b = b;
    hinge.anchor = glm::vec2(4.5f, 4.0f);
    hinge.limit = true;
    hinge.lower = -0.5f;
    hinge.upper = 0.8f;
    const int j = rigid.joint(hinge);
    ASSERT_NE(j, 0);
    EXPECT_NEAR(rigid.jointAngle(j), 0.0f, 1e-4f); // however the two bodies were turned when it was made
    for (int i = 0; i < 90; ++i) {
        rigid.torque(b, 5.0f); // counter-clockwise
        rigid.step(kDt);
    }
    EXPECT_NEAR(rigid.jointAngle(j), 0.8f, 0.03f); // b turned counter-clockwise against a: positive, up to the upper limit
    EXPECT_NEAR(wrapAngle(rigid.angle(b) - rigid.angle(a)), -1.1f + 0.8f, 0.03f);
    for (int i = 0; i < 120; ++i) {
        rigid.torque(b, -5.0f);
        rigid.step(kDt);
    }
    EXPECT_NEAR(rigid.jointAngle(j), -0.5f, 0.03f);
    // The hinge point stays one point on both bodies.
    const glm::vec2 onA = rigid.position(a) + glm::vec2(std::cos(rigid.angle(a) - 0.7f), std::sin(rigid.angle(a) - 0.7f)) * 0.5f;
    EXPECT_NEAR(glm::length(rigid.position(b) - onA), 0.5f, 0.02f);
}

TEST(RigidWorld2D, ASliderMovesAlongItsWorldAxisAndStopsAtItsLimits) {
    const glm::vec2 axis = glm::normalize(glm::vec2(1.0f, 1.0f)), side(-axis.y, axis.x);
    for (const bool onABody : { false, true }) {
        RigidWorld2D rigid;
        const int base = onABody ? rigid.add(floating(2.0f, 2.0f, 1.2f), box(1.0f, 1.0f, 5000.0f)) : 0; // a turned, heavy body, or the world
        const glm::vec2 start(4.0f, 4.0f);
        const int b = rigid.add(floating(start.x, start.y, 0.3f), box(0.5f, 0.5f));
        RigidWorld2D::JointDef slider;
        slider.type = RigidWorld2D::JointType::Slider;
        slider.a = base;
        slider.b = b;
        slider.anchor = start;
        slider.axis = axis;
        slider.limit = true;
        slider.lower = -1.0f;
        slider.upper = 2.0f;
        slider.motor = true;
        slider.motorSpeed = 1.5f;
        slider.maxMotor = 1000.0f;
        const int j = rigid.joint(slider);
        ASSERT_NE(j, 0);
        for (int i = 0; i < 30; ++i) rigid.step(kDt);
        EXPECT_NEAR(rigid.jointSpeed(j), 1.5f, 0.05f) << "on a body " << onABody;
        EXPECT_NEAR(glm::dot(rigid.position(b) - start, axis), 0.75f, 0.05f) << "on a body " << onABody; // half a second at 1.5
        EXPECT_NEAR(glm::dot(rigid.position(b) - start, side), 0.0f, 0.01f) << "on a body " << onABody;
        EXPECT_NEAR(rigid.angle(b), 0.3f, 0.01f); // it slides, it does not turn
        for (int i = 0; i < 120; ++i) rigid.step(kDt);
        EXPECT_NEAR(glm::dot(rigid.position(b) - start, axis), 2.0f, 0.03f) << "on a body " << onABody; // the upper limit
        rigid.setMotor(j, -1.5f);
        for (int i = 0; i < 240; ++i) rigid.step(kDt);
        EXPECT_NEAR(glm::dot(rigid.position(b) - start, axis), -1.0f, 0.03f) << "on a body " << onABody; // the lower limit
    }
}

TEST(RigidWorld2D, AWeldKeepsThePlaceAndAngleItWasMadeAt) {
    RigidWorld2D rigid;
    const int a = rigid.add(floating(4.0f, 4.0f, 0.5f), box(1.0f, 0.4f));
    const int b = rigid.add(floating(5.0f, 4.5f, -0.8f), box(0.6f, 0.6f));
    RigidWorld2D::JointDef weld;
    weld.type = RigidWorld2D::JointType::Weld;
    weld.a = a;
    weld.b = b;
    weld.anchor = glm::vec2(4.5f, 4.2f);
    ASSERT_NE(rigid.joint(weld), 0);
    auto inA = [&] { // b's centre as a sees it
        const glm::vec2 d = rigid.position(b) - rigid.position(a);
        const float c = std::cos(-rigid.angle(a)), s = std::sin(-rigid.angle(a));
        return glm::vec2(c * d.x - s * d.y, s * d.x + c * d.y);
    };
    const glm::vec2 before = inA();
    rigid.impulseAt(b, glm::vec2(0.5f, 1.0f), glm::vec2(5.3f, 4.5f)); // off centre: the pair drifts and turns
    for (int i = 0; i < 120; ++i) rigid.step(kDt);
    EXPECT_GT(std::abs(wrapAngle(rigid.angle(a) - 0.5f)), 0.2f); // it did turn
    EXPECT_NEAR(wrapAngle(rigid.angle(b) - rigid.angle(a)), -1.3f, 0.02f);
    EXPECT_NEAR(glm::length(inA() - before), 0.0f, 0.02f);
}

TEST(RigidWorld2D, ARopeWithLimitsStaysBetweenThem) {
    RigidWorld2D rigid;
    const glm::vec2 hook(5.0f, 10.0f);
    const int bob = rigid.add(at(6.5f, 10.0f), box(0.3f, 0.3f));
    RigidWorld2D::JointDef rope;
    rope.type = RigidWorld2D::JointType::Distance;
    rope.b = bob;
    rope.anchor = hook;
    rope.anchorB = glm::vec2(6.5f, 10.0f);
    rope.hertz = 1.0f; // a soft spring between the limits
    rope.damping = 0.2f;
    rope.limit = true;
    rope.lower = 1.0f;
    rope.upper = 3.0f;
    ASSERT_NE(rigid.joint(rope), 0);
    float longest = 0.0f, shortest = 99.0f;
    for (int i = 0; i < 300; ++i) {
        if (i == 150) rigid.setVelocity(bob, 12.0f * glm::normalize(hook - rigid.position(bob))); // thrown at the hook
        rigid.step(kDt);
        const float d = glm::length(rigid.position(bob) - hook);
        longest = std::max(longest, d);
        shortest = std::min(shortest, d);
    }
    EXPECT_GT(longest, 2.9f); // gravity stretched the spring to the upper limit
    EXPECT_LT(longest, 3.05f);
    EXPECT_GT(shortest, 0.95f);
    EXPECT_LT(shortest, 1.2f); // and the throw reached the lower one
}

TEST(RigidWorld2D, AOneWayLedgeHoldsWhatTurnsAroundJustAboveItAndKeepsHoldingIt) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    // The ledge's top is y = 6. A 0.6 box from the floor: this speed turns it around with its
    // bottom 0.15 above the ledge, so it comes down onto it slowly, the case a reused contact
    // could get wrong.
    RigidWorld2D::BodyDef thrown = at(7.5f, 1.4f);
    thrown.velocity = glm::vec2(0.0f, std::sqrt(2.0f * 30.0f * 5.05f));
    const int up = rigid.add(thrown, box(0.6f, 0.6f));
    for (int i = 0; i < 180; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.position(up).y, 6.3f, 0.03f);
    for (int i = 0; i < 600; ++i) tick(chars, rigid, m); // ten more seconds, long asleep
    EXPECT_NEAR(rigid.position(up).y, 6.3f, 0.03f);
    // A second box thrown up under it passes the ledge and lifts or joins the first: both end above the ledge.
    RigidWorld2D::BodyDef second = at(7.5f, 1.4f);
    second.velocity = glm::vec2(0.0f, 20.0f);
    const int next = rigid.add(second, box(0.6f, 0.6f));
    for (int i = 0; i < 300; ++i) tick(chars, rigid, m);
    EXPECT_GT(rigid.position(up).y, 6.25f);
    EXPECT_TRUE(rigid.position(next).y > 6.25f || std::abs(rigid.position(next).y - 1.3f) < 0.03f) << rigid.position(next).y;
}

TEST(RigidWorld2D, AFastThingGoesUpThroughAOneWayLedgeWithoutStalling) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    // 90 units a second is 1.5 a step, more than the ledge is thick: Box2D sweeps such a body
    // so it cannot skip a wall, and asks us separately whether the ledge counts for the sweep.
    RigidWorld2D::BodyDef thrown = at(7.5f, 1.4f);
    thrown.velocity = glm::vec2(0.0f, 90.0f);
    const int up = rigid.add(thrown, box(0.3f, 0.3f));
    for (int i = 0; i < 4; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.position(up).y, 1.4f + 4.0f * 1.5f - 0.07f, 0.05f); // free flight: 7.33 (stalled under the ledge: about 5)
    // And the same body coming down that fast is caught by it.
    rigid.setTransform(up, glm::vec2(6.5f, 7.6f), 0.0f);
    rigid.setVelocity(up, glm::vec2(0.0f, -90.0f));
    for (int i = 0; i < 60; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.position(up).y, 6.15f, 0.03f);
}

TEST(RigidWorld2D, ACapsuleAsShortAsItIsThickIsStillABody) {
    // Box2D 3.1 turned such a capsule into a circle; 3.2 makes no shape for it, which would
    // leave a body nothing can touch, falling through the floor.
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    RigidWorld2D::ShapeDef pill;
    pill.type = RigidWorld2D::ShapeDef::Type::Capsule;
    pill.size = glm::vec2(0.5f, 0.5f); // end to end the same as its thickness: round
    const int round = rigid.add(at(3.5f, 3.0f), pill);
    pill.size = glm::vec2(0.502f, 0.5f); // 2 mm longer than round: under Box2D's smallest length
    const int nearly = rigid.add(at(5.5f, 3.0f), pill);
    pill.size = glm::vec2(1.0f, 0.5f);
    const int longer = rigid.add(at(17.0f, 3.0f), pill);
    ASSERT_NE(round, 0);
    ASSERT_NE(nearly, 0);
    ASSERT_NE(longer, 0);
    for (int i = 0; i < 180; ++i) tick(chars, rigid, m);
    EXPECT_NEAR(rigid.position(round).y, 1.25f, 0.02f); // resting on the floor, not through it
    EXPECT_NEAR(rigid.position(nearly).y, 1.25f, 0.02f);
    EXPECT_NEAR(rigid.position(longer).y, 1.25f, 0.02f);
    EXPECT_NEAR(rigid.mass(round), 3.14159265f * 0.25f * 0.25f, 1e-3f); // a circle of radius 0.25
    EXPECT_GT(rigid.mass(longer), rigid.mass(round) * 1.5f);
}

TEST(RigidWorld2D, AContactSaysWhereAndWhichWay) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    const int crate = rigid.add(at(3.5f, 4.0f), box(0.8f, 0.8f));
    bool seen = false;
    for (int i = 0; i < 120 && !seen; ++i) {
        tick(chars, rigid, m);
        for (const auto& c : rigid.contacts()) {
            if (c.a != crate && c.b != crate) continue;
            seen = true;
            EXPECT_NEAR(std::abs(c.normal.y), 1.0f, 0.01f); // straight up or down
            EXPECT_NEAR(c.normal.x, 0.0f, 0.01f);
            EXPECT_NEAR(c.point.y, 1.0f, 0.05f); // on the floor's top
            EXPECT_GT(c.point.x, 3.05f);
            EXPECT_LT(c.point.x, 3.95f); // under the crate
            EXPECT_NEAR(c.speed, std::sqrt(2.0f * 30.0f * 2.6f), 1.0f); // fell 2.6 units
        }
    }
    EXPECT_TRUE(seen);
}

TEST(RigidWorld2D, ABodyWithFixedRotationNeverTurns) {
    const Tilemap m = room();
    World2D chars;
    RigidWorld2D rigid;
    RigidWorld2D::BodyDef def = at(3.5f, 3.0f);
    def.fixedRotation = true;
    const int crate = rigid.add(def, box(0.8f, 0.8f));
    const int free = rigid.add(at(12.0f, 3.0f), box(0.8f, 0.8f));
    for (int i = 0; i < 120; ++i) {
        if (i % 20 == 0) {
            rigid.impulseAt(crate, glm::vec2(0.6f, 1.0f), rigid.position(crate) + glm::vec2(0.4f, -0.4f)); // on a corner
            rigid.impulseAt(free, glm::vec2(0.6f, 1.0f), rigid.position(free) + glm::vec2(0.4f, -0.4f));
        }
        tick(chars, rigid, m);
        EXPECT_EQ(rigid.angle(crate), 0.0f);
        EXPECT_EQ(rigid.spin(crate), 0.0f);
    }
    EXPECT_GT(rigid.position(crate).x, 3.6f);          // it does move
    EXPECT_GT(std::abs(rigid.angle(free)), 0.05f);     // and the same knocks turn a free crate
}

TEST(RigidWorld2D, AMovingPlatformWakesTheSleepingCrateOnIt) {
    RigidWorld2D rigid;
    RigidWorld2D::BodyDef lift = at(5.0f, 2.0f);
    lift.kind = RigidWorld2D::Kind::Kinematic;
    const int platform = rigid.add(lift, box(3.0f, 0.4f));
    const int crate = rigid.add(at(5.0f, 2.6f), box(0.8f, 0.8f));
    int steps = 0;
    while (rigid.awake(crate) && steps < 600) {
        rigid.step(kDt);
        ++steps;
    }
    ASSERT_FALSE(rigid.awake(crate)) << "the crate never fell asleep";
    for (int i = 0; i < 60; ++i) {
        rigid.moveTo(platform, glm::vec2(5.0f, 2.0f + 2.0f * float(i + 1) / 60.0f), 0.0f, kDt);
        rigid.step(kDt);
    }
    EXPECT_NEAR(rigid.position(platform).y, 4.0f, 0.01f);
    EXPECT_NEAR(rigid.position(crate).y, 4.6f, 0.05f); // carried up, not left behind or sunk in
}

namespace {

// A pile with joints, built only from numbers a float holds exactly (eighths), so no compiler
// can round the inputs differently: 120 crates and balls in a pit, a hinged chain across it,
// a cart on sprung wheels.
uint64_t pinnedWorld(bool narrow, int steps) {
    RigidWorld2D rigid;
    rigid.forceNarrowSolver(narrow);
    auto fixed = [&](float x, float y, float w, float h) {
        RigidWorld2D::BodyDef b = at(x, y);
        b.kind = RigidWorld2D::Kind::Static;
        return rigid.add(b, box(w, h));
    };
    fixed(0.0f, -0.5f, 40.0f, 1.0f);
    fixed(-8.5f, 10.0f, 1.0f, 20.0f);
    fixed(8.5f, 10.0f, 1.0f, 20.0f);
    for (int i = 0; i < 120; ++i) {
        RigidWorld2D::BodyDef b = at(float((i * 37) % 97 - 48) * 0.125f, float(16 + i * 3) * 0.125f);
        b.angle = float(i % 16) * 0.125f;
        RigidWorld2D::ShapeDef s = box(float(3 + i % 4) * 0.125f, float(3 + (i / 4) % 3) * 0.125f);
        if (i % 3 == 0) {
            s.type = RigidWorld2D::ShapeDef::Type::Circle;
            s.radius = float(2 + i % 3) * 0.125f;
        }
        rigid.add(b, s);
    }
    int previous = 0;
    for (int i = 0; i < 16; ++i) {
        const int plank = rigid.add(at(-7.5f + float(i), 6.0f), box(1.0f, 0.125f));
        RigidWorld2D::JointDef hinge;
        hinge.a = previous;
        hinge.b = plank;
        hinge.anchor = glm::vec2(-8.0f + float(i), 6.0f);
        rigid.joint(hinge);
        previous = plank;
    }
    RigidWorld2D::JointDef end;
    end.a = previous;
    end.anchor = glm::vec2(8.0f, 6.0f);
    rigid.joint(end);
    const int chassis = rigid.add(at(0.0f, 1.0f), box(2.0f, 0.5f));
    for (const float dx : { -0.75f, 0.75f }) {
        RigidWorld2D::ShapeDef disc;
        disc.type = RigidWorld2D::ShapeDef::Type::Circle;
        disc.radius = 0.375f;
        RigidWorld2D::JointDef axle;
        axle.type = RigidWorld2D::JointType::Wheel;
        axle.a = chassis;
        axle.b = rigid.add(at(dx, 0.5f), disc);
        axle.anchor = glm::vec2(dx, 0.5f);
        axle.axis = glm::vec2(0.0f, 1.0f);
        axle.motor = true;
        axle.motorSpeed = -4.0f;
        axle.maxMotor = 16.0f;
        rigid.joint(axle);
    }
    for (int i = 0; i < steps; ++i) rigid.step(1.0f / 64.0f);
    return rigid.stateHash();
}

} // namespace

TEST(RigidWorld2D, TheWideAndTheNarrowSolverAgree) {
    // On a CPU with AVX2 this compares Box2D's 8-wide solver with its 4-wide one; on any other
    // it compares the 4-wide one with itself (and the next test still pins the number).
    for (const int steps : { 30, 120, 400 }) EXPECT_EQ(pinnedWorld(false, steps), pinnedWorld(true, steps)) << steps << " steps";
}

TEST(RigidWorld2D, APinnedWorldHashesTheSameOnEveryMachine) {
    // One number for every CPU, compiler and system kke builds for: what lets a 2D replay made
    // on one machine verify on another (docs/DETERMINISM.md). It changes when Box2D is updated
    // or when RigidWorld2D sets a body up differently; then it is replaced, on purpose, in the
    // commit that says why. A different number on ONE machine is a real finding: report it.
    EXPECT_EQ(pinnedWorld(false, 400), 0x50eb8f49d5acc27bull) << std::hex << pinnedWorld(false, 400); // Box2D v3.2.0
}

// The Lua side: twod.rigid and friends (kke::ScriptTwoD), without drawing.
#include "kke/ScriptTwoD.h"
#include "kke/ScriptVM.h"

TEST(ScriptTwoDRigid, LuaCratesJointsRaysAndASpriteThatTurnsWithItsBody) {
    kke::ScriptVM vm;
    kke::ScriptTwoD td(nullptr);
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        map = twod.tilemap { legend = "#", rows = { "#........#", "#........#", "#........#", "##########" } }
        crate = twod.rigid { pos = Vec(3, 3), size = Vec(1, 1), color = { 0.8, 0.5, 0.2 } }
        ball = twod.rigid { shape = "circle", radius = 0.25, pos = Vec(6, 3.5), bounce = 0.5 }
        pic = twod.sprite { rigid = ball, size = Vec(0.5, 0.5), z = 3 }
        lamp = twod.rigid { kind = "static", pos = Vec(8, 3.5), size = Vec(0.2, 0.2) }
        bob = twod.rigid { pos = Vec(8, 2.2), size = Vec(0.3, 0.3) }
        rope = twod.joint { type = "rope", a = lamp, b = bob }
        hero = twod.body { pos = Vec(1.5, 1.5), size = Vec(0.8, 0.9) }
        assert(twod.mass(crate) > 0.99 and twod.mass(crate) < 1.01)
        twod.spin(ball, -8)   -- rolls right
        assert(not pcall(twod.joint, { a = 999 }))
        assert(not pcall(twod.rigid, { shape = "star" }))
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    bool contacted = false;
    for (int i = 0; i < 120; ++i) {
        td.fixedUpdate(1.0f / 60.0f);
        td.update(1.0f / 60.0f);
        ASSERT_TRUE(vm.runString("c = twod.contacts(); landed = landed or #c > 0", "probe.lua")) << vm.errors().back().message;
        contacted = contacted || !td.rigid().contacts().empty();
    }
    EXPECT_TRUE(contacted);
    ASSERT_TRUE(vm.runString(R"(
        local p, a = twod.where(crate)
        assert(math.abs(p.y - 1.5) < 0.03, p.y)            -- on the floor
        local bp = twod.where(ball)
        assert(bp.x > 6.2, bp.x)                            -- rolled right
        local hp, n, id = twod.hit(Vec(1.2, 1.5), Vec(9, 1.5))
        assert(id == crate and math.abs(hp.x - 2.5) < 0.03 and n.x < -0.99, tostring(id))
        assert(#twod.pick(Vec(3, 1.5)) == 1)
        local d = twod.where(bob) - Vec(8, 3.5)
        assert(math.sqrt(d.x * d.x + d.y * d.y) < 1.31)    -- the rope holds it
        twod.push(crate, Vec(0, 12))                        -- up it goes
    )", "game.lua")) << vm.errors().back().message;
    td.fixedUpdate(1.0f / 60.0f);
    EXPECT_GT(td.rigid().velocity(td.rigid().ids()[0]).y, 5.0f);
    // The sprite on the ball turns with it; the crate is drawn as four flat triangles.
    std::vector<kke::ScriptTwoD::Quad> quads;
    td.update(1.0f / 60.0f);
    td.buildQuads(1.0f, quads);
    const kke::ScriptTwoD::Quad& pic = quads.back();
    const glm::vec2 edge = pic.corners[1] - pic.corners[0];
    EXPECT_GT(std::abs(edge.y), 0.01f); // not level: turned
    int flat = 0;
    for (const auto& q : quads) flat += q.color == glm::vec4(0.8f, 0.5f, 0.2f, 1.0f);
    EXPECT_EQ(flat, 4);
    EXPECT_NE(td.stateHash(), 0u);
    ASSERT_TRUE(vm.runString("twod.remove(crate)", "game.lua"));
    EXPECT_EQ(td.rigid().count(), 3u);
    td.release("game.lua");
    EXPECT_EQ(td.rigid().count(), 0u);
    EXPECT_EQ(td.stateHash(), 0u);
}

// Every twod function a game calls, through Lua: forces, joints of each kind,
// sensors, triggers, tile animation, sprite changes, gravity, and the errors.
TEST(ScriptTwoDRigid, LuaReachesEveryRigidAndSpriteCall) {
    kke::ScriptVM vm;
    kke::ScriptTwoD td(nullptr);
    td.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(R"(
        map = twod.tilemap { legend = "#~", rows = { "~........~", "##########" } }
        twod.tileAnim(map, 2, { frames = { 1, 2, 1 }, fps = 4, seconds = { 0.5 } })
        twod.tileAnim(map, 2) -- stops it
        twod.tileAnim(map, 2, { frames = { 1, 2 } })
        local gx, gy = twod.gravity()
        assert(gx == 0 and gy == -30, gy)
        assert(select(2, twod.gravity(0, -20)) == -20)
        crate = twod.rigid { pos = Vec(2, 3), size = Vec(1, 1) }
        wheel = twod.rigid { pos = Vec(5, 3), shape = "circle", radius = 0.4, kind = "dynamic" }
        lift = twod.rigid { pos = Vec(8, 2), size = Vec(2, 0.3), kind = "kinematic" }
        tri = twod.rigid { pos = Vec(3, 6), shape = "polygon", points = { Vec(0, 0), Vec(1, 0), Vec(0, 1) } }
        twod.shape(crate, { shape = "box", size = Vec(0.5, 0.5), offset = Vec(0.5, 0.5), turn = 0.3 })
        gate = twod.rigid { pos = Vec(6, 1.5), size = Vec(1, 1), kind = "static", sensor = true }
        twod.speed(wheel, Vec(-3, 0))
        assert(twod.speed(wheel).x == -3)
        twod.force(crate, Vec(0, 50))
        twod.force(crate, Vec(5, 0), Vec(2.4, 3.4))
        twod.torque(crate, 2)
        twod.twist(tri, 0.5)
        assert(twod.awake(crate))
        twod.moveTo(lift, Vec(8, 2.5))
        twod.moveTo(lift, Vec(8, 2.5), 0.1)
        hinge = twod.joint { type = "hinge", a = crate, b = 0, anchor = Vec(2, 3), limit = { -0.5, 0.5 }, motor = { 1, 20 } }
        twod.joint { type = "weld", a = tri, b = crate }
        twod.joint { type = "slider", a = lift, axis = Vec(0, 1), limit = { 0, 3 } }
        twod.joint { type = "wheel", a = wheel, axis = Vec(0, 1), motor = { 2 } }
        twod.joint { type = "rope", a = wheel, b = crate, length = 3 }
        twod.joint { type = "spring", a = wheel, b = tri, hertz = 4, damping = 0.5 }
        twod.motor(hinge, -1, 10)
        twod.motor(hinge, 0)
        hero = twod.body { pos = Vec(4, 3), size = Vec(0.8, 0.8) }
        coin = twod.body { pos = Vec(4, 1.5), size = Vec(0.5, 0.5), solid = false, static = true }
        torch = twod.light { pos = Vec(1, 2), radius = 4 }
        twod.lightAt(torch, Vec(4, 2))
        spr = twod.sprite { pos = Vec(0, 0) }
        twod.set(spr, { pos = Vec(3, 3), size = Vec(2, 2), frame = 4, flip = true, z = 3, rotation = 0.2, visible = false, color = { 1, 0, 0 } })
        twod.animate(spr, { frames = { 0, 1 } })
        twod.animate(spr) -- stops it
        assert(twod.ray(Vec(0, 9), Vec(1, 0), 0.5) == nil) -- nothing up there
    )", "game.lua")) << err();
    for (int i = 0; i < 120; ++i) {
        td.fixedUpdate(1.0f / 60.0f);
        td.update(1.0f / 60.0f);
        ASSERT_TRUE(vm.runString(R"(
            for _, s in ipairs(twod.sensed()) do assert(s.sensor == gate and type(s.begin) == "boolean"); sensedAny = true end
            for _, o in ipairs(twod.overlaps()) do assert(#o == 2); overlapAny = true end
        )", "game.lua")) << err();
    }
    ASSERT_TRUE(vm.runString(R"(
        assert(sensedAny, "the wheel rolls through the gate sensor")
        assert(overlapAny, "the hero lands on the coin trigger")
        local angle, speed = twod.jointAngle(hinge)
        assert(angle >= -0.51 and angle <= 0.51, angle)
        assert(type(speed) == "number")
        local p, n, id = twod.hit(Vec(0.5, 5), Vec(0.5, -1))
        assert(p and id == 0 and n.y > 0.9) -- the floor tiles
    )", "game.lua")) << err();
    // What a script gets wrong, said plainly.
    const std::pair<const char*, const char*> mistakes[] = {
        { "twod.rigid{ pos = Vec(0, 0), kind = 'floaty' }", "is not dynamic, static or kinematic" },
        { "twod.joint{ type = 'glue', a = crate }", "is not hinge, rope, spring, weld, slider or wheel" },
        { "twod.motor(999, 1)", "no joint 999" },
        { "twod.jointAngle(999)", "no joint 999" },
        { "twod.tileAnim(999, 1, {})", "no tilemap 999" },
        { "twod.set(999, {})", "twod.set" },
        { "twod.shape(crate, { shape = 'polygon', points = { Vec(0, 0) } })", "can't be made" },
    };
    for (const auto& [code, words] : mistakes) {
        EXPECT_FALSE(vm.runString(code, "game.lua")) << code;
        EXPECT_NE(err().find(words), std::string::npos) << code << ": " << err();
    }
    // A missing atlas image is nil and why, not an error.
    ASSERT_TRUE(vm.runString("local a, why = twod.atlas('x', 'nope.png', 2, 2); assert(a == nil and why:find('nope.png'), why)", "game.lua")) << err();
}
