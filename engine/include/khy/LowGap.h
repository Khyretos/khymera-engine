#pragma once
// Low gaps (task G120, Kees 2026-11-26): how a character gets through an opening lower than itself.
//
// Kees's design: forward rays from the front of the head, the middle of the torso, the hips and the knees
// (a few a frame, cheap). Only the head ray hits: duck, the back and neck arched forward (to about 70 % of
// the height). The torso ray hits too: crouch (to about 50 %). The hips or knees hit: on the floor, on hands and
// knees, and under a gap too low for that (G120 part 2) flat on the belly, the army crawl (Prone).
// It is only a bug when the gap is big enough for one of these and the character still cannot pass.
//
// probeLowGap casts those four rays where the body is going, and up rays over the feet, just ahead and
// under the front edge of whatever a forward ray met, so `room` is the free height of the way in.
// choosePosture turns the room into a posture with the thresholds below, and duckHead bends a pose's
// spine and neck forward until its head fits under the room (the procedural duck, after the clip and IK).
//
// Credit: original (Kees's ray design); the room-to-posture ladder is task 122d's, moved here from the games.

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"
#include "khy/SettingRefs.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace khy {

// How low the body goes to get through: standing, ducking, crouch walking, crawling or flat on the belly.
enum class LowGapPosture { Stand = 0, Duck = 1, Crouch = 2, Crawl = 3, Prone = 4 };

// The sizes the low-gap rays and postures work with, in metres.
struct LowGapSettings {
    float height = 1.8f;      // m: the standing body (capsule) height
    float margin = 0.05f;     // m: kept between the head and the roof
    float reach = 0.85f;      // m: how far ahead the forward rays look (it ducks before its head gets there)
    // The forward rays, as shares of `height`: the front of the head, the torso, the hips, the knees.
    float rayAt[4] = { 0.93f, 0.65f, 0.5f, 0.28f };
    // Room each posture needs, m over the floor. Under standRoom it ducks (the capsule shortened to the
    // room, never below duckRoom); under duckRoom it crouches (the crouch walk, ducking further down to
    // crouchRoom); under crouchRoom it crawls on hands and knees (crawlCapsule + margin is the least).
    float standRoom = 1.85f, duckRoom = 1.3f, crouchRoom = 0.95f;
    float crouchCapsule = 1.2f, crawlCapsule = 0.75f;
    // G120 part 2: under proneRoom (no more than crawlCapsule + margin, where the hands-and-knees capsule no longer
    // fits) it lies flat: a proneCapsule tall capsule of proneRadius (narrower than the standing one, whose height is
    // never under twice its radius). Under proneCapsule + margin nothing gets through (lowGapPasses). prone = false:
    // no lying flat, the crawl is the lowest (before).
    bool prone = true;
    float proneRoom = 0.8f, proneCapsule = 0.45f, proneRadius = 0.2f;
    float capsuleStep = 0.05f; // m: the ducked capsule's height is rounded to this, so it is not rebuilt every frame
};

// What the rays found: the free height ahead and which forward rays hit.
struct LowGapProbe {
    float room = 99.0f;                 // m: free height over the floor along the way in (99 = open)
    bool hit[4] = { false, false, false, false };           // head, torso, hips, knees forward rays
    float hitDistance[4] = { 0.0f, 0.0f, 0.0f, 0.0f };      // m, when hit
};

// The rays. `feet` is the capsule's bottom, `ahead` the level direction it is going. `accept` filters
// what counts (pass the level only: a sparring partner leaning over you is not a roof, task 196b).
LowGapProbe probeLowGap(const RigidWorld& world, const glm::vec3& feet, const glm::vec3& ahead, const LowGapSettings& s,
                        const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& accept = {});

// The posture for that room (`crouchToggle`: the player's own crouch button keeps at least a crouch).
LowGapPosture choosePosture(float room, const LowGapSettings& s, bool crouchToggle = false);

// The capsule height the posture wants in that room.
float postureCapsule(LowGapPosture p, float room, const LowGapSettings& s);

// G876: every LowGapSettings number by name (prefix + "standRoom", "duckRoom", ...; the forward rays as "rayHead",
// "rayTorso", "rayHips", "rayKnees"), so a game tunes the low-gap ladder from its data file, Lua or the editor.
std::vector<SettingRef> lowGapSettingRefs(LowGapSettings& s, const std::string& prefix = "");

// G876: the walk's crouch speed for a posture (2 = on hands and knees: crawlSpeed); otherwise the crouch walk's
// crouchSpeed, eased towards crawlSpeed by crawlShare (0..1: how much the crawl still owns the body, getting up).
float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare);
// G120 part 2: the same with lying flat (posture 3: proneSpeed); on hands and knees the crawl's speed eases towards
// proneSpeed by proneShare (0..1: how far down on the belly the body is, going down or getting up).
float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare, float proneSpeed, float proneShare);

// The capsule radius the posture wants: proneRadius lying flat, else `standing` (the character's own).
float postureRadius(LowGapPosture p, float standing, const LowGapSettings& s);

// Whether the lowest posture there is (Prone, or Crawl with prone off) gets through that room at all: its capsule and
// the margin fit under it. False: the body stays where it is, in front of the gap.
bool lowGapPasses(float room, const LowGapSettings& s);

// The procedural duck: bends the spine forward and arches the neck (the head turned back up to look ahead) until the
// head bone is no higher than `maxHeadY` (the model's own space, its up axis +Y: the caller maps the room from the world
// with the inverse of the model's transform). A head already lower leaves the pose alone. The legs and hips are not
// touched, so foot IK done before stays. Returns the forward bend used (degrees, at most maxBend).
float duckHead(const ModelData& rig, Pose& pose, float maxHeadY, float weight = 1.0f, float maxBend = 70.0f);
float duckHead(const ModelData& rig, std::vector<glm::mat4>& modelBones, float maxHeadY, float weight = 1.0f, float maxBend = 70.0f); // the same on model-space bones

} // namespace khy
