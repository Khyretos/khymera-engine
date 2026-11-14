#pragma once

#include "kke/AnimRig.h"
#include "kke/BodyShape.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <optional>

namespace kke {

// The layers a person gets on top of their animation, in the order the
// big engines (and PointDown's SkeletonModifier3D video) run them:
//   1. the clip is the base: the Animator's pose carries the style and
//      the timing of every move;
//   2. contacts put the hands and feet where the world says they are:
//      feet on the ground under them (FootPlacer: heel, ball and toe, the
//      pelvis drops for a low foot), or planted on a ledge, a wall or the
//      top of a box; hands on an edge or a handle, solved as a human arm
//      (shoulder girdle, joint ranges: kke::solveHumanArm) that keeps out
//      of its own body (kke::BodyShape);
//   3. procedural fine-tuning: the upper body leans into speeding up,
//      slowing down and turning (a little: a run that never leans looks
//      like a mannequin on a rail).
// Weight (task 121), each part with its own switch in Settings:
//   - foot locking: a foot the clip has planted stays nailed where it
//     landed until the clip lifts it; when the body turns or shifts too
//     far over it, it takes a quick small step instead of sliding;
//   - turn order: the head turns first, then the chest, the hips last
//     (turnTo() gives the yaw to draw the body at);
//   - settle: the pelvis dips on landing and when braking hard, on a
//     spring, and comes back up with a little give.
// Contacts are set every frame, in world space; a hand or foot without
// one fades back to the clip (Settings::handBlend, footBlend), so a hand
// reaching for a ledge or a foot leaving a wall never pops.
//
// Pure CPU, unit-tested in tests/test_character_ik.cpp. Used by the
// walkable showcase (games/showcase) for walking, vaulting, climbing and
// hanging; docs/PROCEDURAL_ANIMATION.md has the walkthrough.
class CharacterIk {
public:
    enum Side : uint8_t { Left = 0, Right = 1 };

    struct Settings {
        float handBlend = 16.0f;     // 1/s: a hand contact fading in or out
        float footBlend = 12.0f;     // 1/s: the same for a planted foot
        float groundBlend = 10.0f;   // 1/s: feet on the ground switching on or off
        float lean = 1.6f;           // degrees of lean per m/s^2 (forward, back, into turns)
        float maxLean = 9.0f;        // degrees, at most
        float leanSmoothing = 7.0f;  // 1/s
        float footContactTilt = 70.0f; // degrees a planted foot may turn to lie on what it stands on (a wall: the ball of the foot on it)
        BodyAvoid avoid;             // arms (and what the hands hold) out of the body
        ArmLimits arm;
        FootPlacer::Settings feet;
        // Planted feet stay where they landed (on the ground only).
        struct FootLock {
            bool on = true;
            float plantSpeed = 0.45f;  // m/s: the clip's foot moving slower than this over the ground is planted
            float plantHeight = 0.05f; // m: and no higher than this above its rest height
            float maxStretch = 0.2f;   // m between the locked spot and where the clip has the foot: further lets go
            float lockIn = 30.0f;      // 1/s: taking hold
            float lockOut = 10.0f;     // 1/s: letting go (the foot glides back to the clip)
            float stepTime = 0.2f;     // s: the small step a standing foot takes when it has to let go
            float stepHeight = 0.06f;  // m: how high that step lifts
        } footLock;
        // Head first, hips last (turnTo).
        struct TurnOrder {
            bool on = true;
            float hipsHalfLife = 0.07f; // s: how far the hips trail a turn (0 = no trail)
            float maxTwist = 55.0f;     // degrees between the hips and the head at most
            // How the twist is shared up the body (sums to 1: the head looks where the character faces).
            float spine = 0.15f, chest = 0.2f, upperChest = 0.2f, neck = 0.15f, head = 0.3f;
        } turn;
        // The pelvis dips on landing and on braking.
        struct Settle {
            bool on = true;
            float perLandingSpeed = 0.022f; // m of dip per m/s falling speed at touch-down
            float perBraking = 0.004f;      // m of dip per m/s^2 of slowing down
            float maxDip = 0.11f;           // m
            float frequency = 2.6f;         // Hz the pelvis springs back at
            float damping = 0.6f;           // 1 = no bounce, lower = a little give
        } settle;
        // Measure foot slide (footSlide()): costs one pass over the bones a frame.
        bool measure = false;
    };

    // What foot slide looks like over the steps measured so far (Settings::measure).
    struct SlideStats {
        int steps = 0;            // plants that ended
        double meanCm = 0.0;      // how far a planted foot travelled over the ground, on average per plant
        double worstCm = 0.0;
        double totalCm = 0.0;
    };

    // The ground under a point, world space: `from` is above it, a ray
    // goes down. False = nothing there.
    using GroundQuery = std::function<bool(const glm::vec3& from, glm::vec3& hit, glm::vec3& normal)>;

    CharacterIk() = default;
    // `rig`: the bones the pose is for (and its clips); `skinned`: the
    // same skeleton with its mesh, to fit the body's capsules to (nullptr:
    // they come from the bones' proportions).
    explicit CharacterIk(const ModelData& rig, const ModelData* skinned = nullptr);
    CharacterIk(const ModelData& rig, const ModelData* skinned, const Settings& settings);
    bool valid() const { return m_feet.valid() || m_arm[0].valid() || m_arm[1].valid(); }

    // This frame's contacts, world space. A hand goes to `point` (its
    // palm), the elbow leaning toward `elbowToward` if given; a foot's
    // sole goes onto `point`, lying along `normal`.
    // `rotation`: the hand's world rotation (palm down on a top, fingers
    // over an edge), within the forearm and wrist ranges; none = the clip's.
    void hand(Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbowToward = std::nullopt,
              const std::optional<glm::quat>& rotation = std::nullopt);
    void foot(Side side, const glm::vec3& point, const glm::vec3& normal);
    // This frame's hand contact at full weight at once, not faded in: a
    // hand that would be inside a wall goes out of it this frame (task 121).
    void handNow(Side side) { m_handW[side] = 1.0f; m_handSnap[side] = true; }
    // Feet without a contact stand on the ground under them (FootPlacer);
    // off in the air, where they'd reach down for the floor. Default on.
    // It fades (Settings::groundBlend); `now` switches at once, for a clip
    // that places the feet itself (a climb: a fading ground pull drags the
    // rising body down toward the floor it left).
    void feetOnGround(bool on, bool now = false) {
        m_groundWanted = on;
        if (now) m_groundW = on ? 1.0f : 0.0f;
    }

    // Poses on top of the clip. `toWorld`: the character's transform (the
    // feet at its origin); `velocity`: how the character moves (world,
    // m/s), for the lean. Clears this frame's contacts.
    void apply(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, const glm::vec3& velocity, float dt);
    // Forget the lean and fade state (after a teleport).
    void reset();

    // Turn order: the yaw the character should face (degrees, the angle
    // of a turn about world +Y, as glm::rotate takes it); returns the yaw
    // to draw the body (its hips) at this frame. The
    // hips trail, and apply() turns the spine, neck and head the rest of
    // the way, the head most. Call once a frame before apply(); without
    // calls (or with TurnOrder::on false) nothing twists.
    // `trail` false: the hips go straight to the yaw (climbing, hanging:
    // the body squares up to the wall at once).
    float turnTo(float facingYawDegrees, float dt, bool trail = true);
    // Touch-down after a fall, `speed` m/s downward: the pelvis dips (Settle).
    void land(float speed);

    bool footLocked(Side side) const { return m_lock[side].state == LockState::Locked; }
    bool footStepping(Side side) const { return m_lock[side].state == LockState::Stepping; }
    float twistDegrees() const { return m_twist; }  // head ahead of the hips, degrees
    float settleDip() const { return m_dip; }        // m the pelvis is down now (Settle)
    const SlideStats& footSlide() const { return m_slide; }
    void clearFootSlide() { m_slide = SlideStats{}; }

    float handWeight(Side side) const { return m_handW[side]; }
    float footWeight(Side side) const { return m_footW[side]; }
    float groundWeight() const { return m_groundW; } // feet on the ground, 0..1 (fading)
    glm::vec3 leanDegrees() const { return m_lean; } // model space: the way the chest leans, its length in degrees
    const BodyShape& bodyShape() const { return m_body; }
    const HumanArm& arm(Side side) const { return m_arm[side]; }
    Settings& settings() { return m_s; }

private:
    void leanInto(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3& velocity, float dt);
    void plantFeet(const ModelData& rig, Pose& pose, const glm::mat4& toModel);
    void placeHands(const ModelData& rig, Pose& pose, const glm::mat4& toModel);
    void twistUp(const ModelData& rig, Pose& pose);
    void settleDown(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt);
    void lockFeet(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3 clipAnkle[2], const glm::vec3& velocity, float dt);
    void measureSlide(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2]);

    Settings m_s;
    FootPlacer m_feet;
    TwoBoneChain m_leg[2];
    HumanArm m_arm[2];
    BodyShape m_body;
    BodyAvoidState m_avoid[2];
    int m_spine[3] = { -1, -1, -1 };
    float m_ankleRest[2] = { 0.08f, 0.08f }; // the ankle above the sole at rest
    glm::vec3 m_forward{0.0f, 0.0f, 1.0f};

    // This frame's contacts, and the last ones (a fading limb holds on to them).
    struct HandContact { glm::vec3 point{0.0f}; std::optional<glm::vec3> elbow; std::optional<glm::quat> rotation; bool set = false; };
    struct FootContact { glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}; bool set = false; };
    HandContact m_hand[2], m_lastHand[2];
    FootContact m_foot[2], m_lastFoot[2];
    float m_handW[2] = { 0.0f, 0.0f }, m_footW[2] = { 0.0f, 0.0f };
    bool m_handSnap[2] = { false, false };
    bool m_groundWanted = true;
    float m_groundW = 1.0f;

    // Foot locking, per foot.
    enum class LockState : uint8_t { Free, Locked, Stepping };
    struct Lock {
        LockState state = LockState::Free;
        glm::vec3 at{0.0f};       // world: where it is held (Locked) or steps from (Stepping)
        float clipY = 0.0f;       // the clip's ankle height (model) when it took hold: a heel lifting later lifts the held foot too
        float weight = 0.0f;
        float step = 0.0f;        // 0..1 through a step
        glm::vec3 lastClip{0.0f}; // last frame's clip ankle, world
        bool haveLast = false;
        bool planted = false;     // the clip has it planted this frame
    };
    Lock m_lock[2];
    // Turn order.
    int m_neck = -1, m_head = -1, m_pelvis = -1;
    bool m_turning = false;
    float m_hipsYaw = 0.0f, m_hipsYawVel = 0.0f, m_twist = 0.0f;
    // Settle: the pelvis dip on a spring.
    float m_dip = 0.0f, m_dipVel = 0.0f;
    // Foot slide measuring.
    SlideStats m_slide;
    glm::vec3 m_slideFrom[2]{}, m_slideLast[2]{};
    double m_slidePath[2] = { 0.0, 0.0 };
    bool m_sliding[2] = { false, false };

    // The lean: smoothed velocity and lean (model-space degrees).
    glm::vec3 m_velocity{0.0f};
    bool m_haveVelocity = false;
    glm::vec3 m_lean{0.0f};
    glm::vec3 m_accel{0.0f}; // world, horizontal, from the smoothed velocity
};

} // namespace kke
