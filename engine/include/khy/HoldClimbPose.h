#pragma once

// A body on a climbing wall: hands on their holds, feet on their footholds,
// the hips where the climber's logic put them (khy::Climber). Moved here from
// the climb race (games/climb_race/Body.cpp, 2026-12-01) so every body that
// climbs on holds (the shared player, the climb race's racers) poses the same.
//
// Each frame, after the clips: applyHoldClimb() moves the pelvis to the hips,
// solves the legs (knees out like a frog, never into the rock), then the arms
// with a person's joint ranges and the body's own shape (khy::solveHumanArm
// with khy::BodyShape), moving the whole body when a hand falls short, turns
// each hand onto its hold and closes the fingers on it (khy::wrapFingers).

#include "khy/AnimRig.h"
#include "khy/BodyShape.h"
#include "khy/ClimbWall.h"
#include "khy/Climber.h"
#include "khy/Equipment.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <functional>

namespace khy {

// How a hand sits on a hold (world space). The hold is a dome on the rock
// (ClimbWall::appendHold): a ring of about its size on the rock and an apex
// its depth out, so a ball through both (a crimp is wider: a capsule). The
// knuckles sit on its upper front and the fingers point on up over it, along
// its surface, so khy::wrapFingers curls them onto its top: over the lip of a
// jug or a crimp's thin edge, flat on a sloper.
struct HoldGrip {
    glm::vec3 knuckles{0.0f}; // where the middle finger's knuckle goes
    glm::vec3 fingers{0.0f};  // the way the fingers point from there
    GripSurface surface;      // what they close on: the hold and the rock
};
// `point` where the hand closes, `n` the rock's normal there, `skin` how far
// the knuckles stay off the hold (about a finger's radius).
HoldGrip gripOnHold(const glm::vec3& point, glm::vec3 n, ClimbHold::Kind kind, float size, float skin);

// The body's limbs, found once per skeleton.
struct HoldClimbRig {
    TwoBoneChain arm[2], leg[2]; // 0 left, 1 right
    HumanArm human[2];           // the arms with a person's joint ranges
    HandRig hands[2];            // palms and fingers (from the drawn mesh)
    BodyShape shape;             // the body the arms keep out of
    int pelvis = -1;
    // Each hand in the rest pose: which way the fingers point and the thumb
    // side faces (model space), to turn it onto a hold.
    struct Hand {
        glm::quat restModel{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 fingers{0.0f, 1.0f, 0.0f}, thumbSide{1.0f, 0.0f, 0.0f};
        float knuckles = 0.09f; // m from the wrist to the knuckles
        int middleKnuckle = -1; // the middle finger's first bone
    } hand[2];
    // Both arms, both legs and the pelvis were found.
    bool valid() const { return arm[0].valid() && arm[1].valid() && leg[0].valid() && leg[1].valid() && pelvis >= 0; }
    // `rig` the skeleton, `rest` its rest pose (AnimationSet::restPose),
    // `drawn` the model with its mesh (for the hands and the body's shape).
    static HoldClimbRig build(const ModelData& rig, const Pose& rest, const ModelData& drawn);
    // A climber with this body's reach (arm, hand and leg lengths, shoulder
    // and hip widths from the rest pose), on top of `base`.
    Climber::Settings proportions(const ModelData& rig, const Pose& rest, Climber::Settings base = {}) const;
};

// What the body does this frame (world space).
struct HoldClimbInput {
    bool climbing = false;      // on the rock (else on foot or in Locomotion's ledge hang)
    bool ledgeHang = false;     // Locomotion's own ledge hang: arms on, legs as animated
    float mantle = 0.0f;        // 0..1 over the top: arms then legs let go
    glm::vec3 in{0.0f, 0.0f, -1.0f}; // facing: into the rock
    glm::vec3 hips{0.0f};       // where the climber's hips are
    // Each hand: where it closes (the knuckles), the rock's normal there,
    // how closed the fingers are (0..1), whether it's on the rock (turned
    // onto it) and on a hold, and the hold's shape.
    glm::vec3 grip[2]{}, normal[2]{};
    float closed[2]{};
    bool onRock[2]{}, held[2]{};
    ClimbHold::Kind holdKind[2] = { ClimbHold::Kind::Jug, ClimbHold::Kind::Jug };
    float holdSize[2] = { 0.12f, 0.12f };
    glm::vec3 foot[2]{};
    float fingerTilt = 0.45f;    // Climber::Settings::fingerTilt (a hand not on a hold)
    float shoulderHalf = 0.18f; // Climber::Settings::shoulderHalf
    float kneeClear = 0.07f;    // a knee stays this far out of the rock (m)
    // How far a point (world) is inside the rock, < 0 outside; null: no knee check.
    std::function<float(const glm::vec3&)> intoRock;
};

// One body's state, frame to frame.
struct HoldClimbState {
    float armWeight = 0.0f, legWeight = 0.0f;
    float armSide[2] = { 1.0f, 1.0f }; // each arm's IK (a free hand hangs as animated)
    float grip[2] = {};                // fingers closed (0 open .. 1 closed)
    float handAim[2] = {};             // hand turned to its hold (0 = as animated)
    BodyAvoidState avoid[2];           // each arm's way round the body
    HoldGrip holdAt[2];                // last frame's grips (for checks)
};

// Poses `pose` (the clips' pose, local) onto the holds. `xf` the model's
// world transform. Does nothing (but ease the weights) when neither climbing
// nor hanging.
void applyHoldClimb(const ModelData& rig, const HoldClimbRig& body, HoldClimbState& state, Pose& pose, const glm::mat4& xf,
                    const HoldClimbInput& in, float dt);

} // namespace khy
