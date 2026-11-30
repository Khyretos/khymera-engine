#pragma once
// Arms in the air (G108, task 241): the free mannequin's jump clips (UAL 1 Jump_Start, Jump_Loop) hold both arms
// straight out to the side at shoulder height (measured: the hand 0.48 m out from the shoulder and level with it),
// which reads as a T-pose while the character is off the ground. lowerArmsInAir turns each upper arm down about the
// body's forward axis until the hand is at least `downDegrees` below the shoulder's level, keeping the clip's elbow
// and wrist; an arm already lower is left as it is. 52 degrees: Chaos Buddies' own jump arms (38 degrees from hanging down).
//
// Credit: original.
#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <vector>

namespace khy {

// Turns the arms of `pose` down (upperarm_l/_r, measured to hand_l/_r): `weight` 0..1 how far (0 leaves the pose),
// `downDegrees` how far below the shoulder's level the hand ends up at least.
void lowerArmsInAir(const ModelData& rig, Pose& pose, float weight, float downDegrees = 52.0f);
// The same on model-space bones (a ModelModule pose modifier).
void lowerArmsInAir(const ModelData& rig, std::vector<glm::mat4>& modelBones, float weight, float downDegrees = 52.0f);

// The body of a jump (task 241, Kees 2026-11-30: "the jumping is still bad"; the phases from GMB Fitness, gmb.io/jump,
// reimplemented): `armSwing` degrees turns both upper arms about the shoulders' line, forward and up for positive
// (back on the load: -45; up by the ears at take-off: about 150; forward for balance on landing: 30), and `trunkPitch`
// degrees leans the spine forward over the hips for positive (the hip hinge of the load, chest over the knees: 25;
// upright at full extension: -5). `armWeight` 0..1 how much of the swing the arms take (0 while the hands hold
// something). Applied after the clip and the legs' IK; the legs and feet are left where they are.
// Credit: the jump's phases from Ryan Hurst, "How to Jump", GMB Fitness (gmb.io/jump); the code is original.
void jumpBody(const ModelData& rig, Pose& pose, float armSwing, float trunkPitch, float armWeight = 1.0f);

} // namespace khy
