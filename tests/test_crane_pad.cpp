// 218-15: the destruction demo's wrecking-ball crane driven by scripted pad input for 60 s: the rope's error, the ball's speed,
// whether the ball is still in the world. The crane here is the demo's (demos/destruction_demo, scene "Wrecking ball crane"):
// a kinematic trolley on the boom tip, a 2500 kg ball on a Spring-joint rope (a hard distance limit), the rope length changed by
// removing and adding the joint (updateCrane). KHY_CRANE_REPORT=1 prints a line a second.
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

struct Crane {
    khy::RigidWorld::BodyId trolley = khy::RigidWorld::kNoBody, ball = khy::RigidWorld::kNoBody;
    khy::RigidWorld::JointId rope = 0;
    glm::vec3 mast{10.0f, 0.0f, -14.25f};
    float height = 19.0f, yaw = 180.0f, reach = 5.0f, ropeLength = 11.0f;
    float ballRadius = 0.6f, ballMass = 2500.0f, turn = 20.0f;
    int ropeRebuilds = 0;
};

struct Report {
    float worstRopeError = 0.0f, worstSpeed = 0.0f, worstTrolleyJump = 0.0f;
    bool ballLost = false;
    int ropeRebuilds = 0;
    float lostAt = -1.0f;
};

void moveTrolley(khy::RigidWorld& w, Crane& c, float dt) {
    const float yaw = glm::radians(c.yaw);
    const glm::vec3 tip = c.mast + glm::vec3(std::cos(yaw) * c.reach, c.height, std::sin(yaw) * c.reach);
    w.moveKinematic(c.trolley, tip, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), std::max(dt, 1e-3f));
}

// The demo's updateCrane, input as numbers.
void drive(khy::RigidWorld& w, Crane& c, glm::vec2 stick, bool fire, bool aim, float dt, bool moveHere = true) {
    c.yaw += -stick.x * c.turn * dt;
    c.reach = std::clamp(c.reach + stick.y * 2.5f * dt, 4.0f, 18.0f);
    const float down = (fire ? 1.0f : 0.0f) - (aim ? 1.0f : 0.0f);
    if (down != 0.0f) {
        const float len = std::clamp(c.ropeLength + down * 2.0f * dt, 3.0f, c.height - 1.0f);
        if (std::fabs(len - c.ropeLength) > 1e-4f) {
            c.ropeLength = len;
            w.removeJoint(c.rope);
            khy::RigidWorld::JointDesc j;
            j.type = khy::RigidWorld::JointType::Spring;
            j.a = c.trolley;
            j.b = c.ball;
            j.anchor = glm::vec3(w.transform(c.trolley)[3]);
            j.anchorB = glm::vec3(w.transform(c.ball)[3]);
            j.limited = true;
            j.min = 0.0f;
            j.max = len - c.ballRadius;
            c.rope = w.addJoint(j);
            ++c.ropeRebuilds;
        }
    }
    if (moveHere) moveTrolley(w, c, dt);
}

Crane build(khy::RigidWorld& w, bool wall) {
    Crane c;
    if (wall) { // the three-floor building's mass beside the swing: the steel frame is never broken by the ball, only pressed
        khy::RigidWorld::BodyDesc bd;
        bd.motion = khy::RigidWorld::Motion::Static;
        bd.halfExtents = glm::vec3(3.5f, 5.25f, 5.25f);
        bd.position = glm::vec3(0.0f, 5.25f, -16.0f);
        w.add(bd);
    }
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(80.0f, 0.5f, 80.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    const glm::vec3 tip = c.mast + glm::vec3(-c.reach, c.height, 0.0f);
    khy::RigidWorld::BodyDesc t;
    t.shape = khy::RigidWorld::Shape::Sphere;
    t.radius = 0.15f;
    t.motion = khy::RigidWorld::Motion::Kinematic;
    t.position = tip;
    c.trolley = w.add(t);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = c.ballRadius;
    b.mass = c.ballMass;
    b.position = tip - glm::vec3(0.0f, c.ropeLength, 0.0f);
    b.friction = 0.4f;
    b.restitution = 0.05f;
    c.ball = w.add(b);
    khy::RigidWorld::JointDesc j;
    j.type = khy::RigidWorld::JointType::Spring;
    j.a = c.trolley;
    j.b = c.ball;
    j.anchor = tip;
    j.anchorB = b.position + glm::vec3(0.0f, c.ballRadius, 0.0f);
    j.limited = true;
    j.min = 0.0f;
    j.max = c.ropeLength - c.ballRadius;
    c.rope = w.addJoint(j);
    return c;
}

// A pad: sticks with a little noise, triggers read as held past a threshold. Frames come at frameHz, physics steps at a fixed 60 Hz
// from an accumulator, like the engine (Application.cpp): the demo's update() runs per frame, the Jolt step per fixed tick.
// fixedMove: the trolley is moved from the fixed tick (the fix) instead of from the frame.
Report padRun(float seconds, float frameHz, bool fixedMove) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld w(s);
    Crane c = build(w, false);
    Report r;
    const float dt = 1.0f / frameHz, fixedDt = 1.0f / 60.0f;
    float acc = 0.0f;
    uint32_t seed = 12345;
    auto noise = [&] {
        seed = seed * 1664525u + 1013904223u;
        return (static_cast<float>((seed >> 8) & 0xFFFF) / 65535.0f - 0.5f);
    };
    glm::vec3 lastTrolley = glm::vec3(w.transform(c.trolley)[3]);
    const int frames = static_cast<int>(seconds * frameHz);
    for (int f = 0; f < frames; ++f) {
        const float tt = static_cast<float>(f) * dt;
        glm::vec2 stick(0.85f * std::sin(6.2831853f * tt / 7.0f) + 0.05f * noise(), 0.9f * std::sin(6.2831853f * tt / 11.0f + 1.0f) + 0.05f * noise());
        const bool fire = 0.5f + 0.5f * std::sin(6.2831853f * tt / 5.0f) > 0.75f, aim = 0.5f + 0.5f * std::sin(6.2831853f * tt / 8.0f + 2.0f) > 0.8f;
        drive(w, c, stick, fire, aim, dt, !fixedMove);
        acc = std::min(acc + dt, fixedDt * 5.0f);
        while (acc >= fixedDt) {
            if (fixedMove) moveTrolley(w, c, fixedDt);
            w.step(fixedDt);
            acc -= fixedDt;
            const glm::vec3 tp(w.transform(c.trolley)[3]);
            r.worstTrolleyJump = std::max(r.worstTrolleyJump, glm::length(tp - lastTrolley));
            lastTrolley = tp;
        }
        const glm::vec3 bp(w.transform(c.ball)[3]), tp(w.transform(c.trolley)[3]);
        if (!std::isfinite(bp.x) || !std::isfinite(bp.y) || !std::isfinite(bp.z) || bp.y < -5.0f || glm::length(bp) > 500.0f) {
            r.ballLost = true;
            r.lostAt = tt;
            break;
        }
        const float dist = glm::length(tp - (bp + glm::vec3(0.0f, c.ballRadius, 0.0f)));
        r.worstRopeError = std::max(r.worstRopeError, std::max(0.0f, dist - (c.ropeLength - c.ballRadius)));
        r.worstSpeed = std::max(r.worstSpeed, glm::length(w.velocity(c.ball)));
        if (std::getenv("KHY_CRANE_REPORT") && f % int(frameHz) == 0)
            std::printf("[ crane ] t %5.1f ball %6.2f %6.2f %6.2f speed %6.2f rope %.2f err %.3f\n", double(tt), double(bp.x), double(bp.y), double(bp.z), double(glm::length(w.velocity(c.ball))), double(c.ropeLength), double(std::max(0.0f, dist - (c.ropeLength - c.ballRadius))));
    }
    r.ropeRebuilds = c.ropeRebuilds;
    return r;
}

} // namespace

// 218-15 (the trolley) and the engine side of it: a kinematic body driven once a frame follows its target at any frame rate.
TEST(CranePad, SixtySecondsOfPadDrivingKeepsTheBall) {
    for (float hz : { 60.0f, 144.0f, 240.0f, 30.0f })
        for (bool fixedMove : { false, true }) {
            const Report r = padRun(60.0f, hz, fixedMove);
            std::printf("[ crane ] %3.0f fps, trolley moved from the %s: ball lost %d (at %.1f s), worst rope error %.3f m, worst ball speed %.1f m/s, worst trolley step %.3f m, rope rebuilds %d\n", double(hz),
                        fixedMove ? "fixed tick" : "frame", r.ballLost ? 1 : 0, double(r.lostAt), double(r.worstRopeError), double(r.worstSpeed), double(r.worstTrolleyJump), r.ropeRebuilds);
            // Both ways must hold at every frame rate: the demo moves it per tick, and RigidWorld::moveKinematic itself no longer cares
            // how often it is called (khy/KinematicDriver.h).
            EXPECT_FALSE(r.ballLost) << hz << " fps";
            EXPECT_LT(r.worstRopeError, 0.5f) << hz << " fps";
            EXPECT_LT(r.worstSpeed, 40.0f) << hz << " fps";
            EXPECT_LT(r.worstTrolleyJump, 0.2f) << hz << " fps";
        }
}
