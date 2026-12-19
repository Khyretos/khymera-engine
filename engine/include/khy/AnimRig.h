#pragma once

#include "khy/Animator.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <functional>
#include <optional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

// Posing on top of animation, in the model's own space (the space
// ModelModule draws bones in; the instance transform maps it to the
// world). Pure CPU, unit-tested in tests/test_anim_rig.cpp.
//
// These are "modifiers" in PointDown's sense (SkeletonModifier3D video):
// they run after the Animator has produced a pose, in a fixed order,
// and each one is small: foot placement, then hand targets.

// Model-space transform of every bone for this pose.
std::vector<glm::mat4> poseToModel(const ModelData& model, const Pose& pose);
// Keeps `world` (poseToModel of `pose`) up to date after the pose changed
// at `bone` only: that bone and every bone below it are computed again,
// the rest is left as it is. It goes through the same code as
// poseToModel, so `world` ends up bit for bit what poseToModel would
// return, at the cost of one branch of the skeleton (a hand: its 16
// finger bones, not all 66). bone < 0: every bone. The IK below has
// overloads that keep a `world` like this instead of computing every
// bone again after each step (task PF2b: 17 whole skeletons a tennis
// player a frame became 1).
void updateModelBelow(const ModelData& model, const Pose& pose, int bone, std::vector<glm::mat4>& world);

// ---------------------------------------------------------------------
// Two-bone IK (thigh-calf-foot, upperarm-lowerarm-hand). Analytic: the
// law of cosines sets the bend, then the chain swings to the target.
// `pole` is a model-space point the knee/elbow bends toward. `weight`
// blends from the animated pose (0) to the full solve (1). An
// unreachable target straightens the chain toward it.
struct TwoBoneChain {
    int upper = -1, lower = -1, end = -1;
    // True when all three bones were found.
    bool valid() const { return upper >= 0 && lower >= 0 && end >= 0; }
};
// Finds a chain of three bones by name.
TwoBoneChain findChain(const ModelData& model, const std::string& upper, const std::string& lower, const std::string& end);
// Bends a two-bone chain (an arm, a leg) so its end reaches a target.
void solveTwoBone(const ModelData& model, Pose& pose, const TwoBoneChain& chain, const glm::vec3& target, const glm::vec3& pole,
                  float weight = 1.0f);
// The same, given `world` = poseToModel(model, pose) and keeping it so.
void solveTwoBone(const ModelData& model, Pose& pose, const TwoBoneChain& chain, const glm::vec3& target, const glm::vec3& pole, float weight,
                  std::vector<glm::mat4>& world);

// ---------------------------------------------------------------------
// A person's arm: two-bone IK that keeps to what a human arm can do.
// solveTwoBone bends a chain any way the pole says and swings it by the
// shortest turn, which lets an arm reach through its own back, bend its
// elbow backwards or leave the upper arm twisted. solveHumanArm instead
// places the elbow the way anthropomorphic-limb IK does it (Tolani,
// Goswami & Badler 2000): the elbow's "swivel" round the shoulder-hand
// line, starting from where it hangs naturally (down, a little out and
// back), then builds each bone's rotation from its direction and the
// elbow's hinge axis, so the elbow is a hinge and bends only forward.
// Ranges (ArmLimits, the usual joint ranges of motion):
//   - shoulder: the hand's direction from the shoulder, measured in the
//     chest's own frame (the line between the shoulders, so a turned
//     torso turns the range with it), from `acrossChest` toward the other
//     side to `behind` back past the side;
//   - elbow: straight to `elbowMaxFlex`, never backwards;
//   - forearm: `pronation` either way (the twist is the forearm's, not the
//     wrist's);
//   - wrist: bends at most `wristBend`, twists at most `wristTwist`.
// A target outside them is moved to the nearest place the arm can reach;
// the result says where the hand went.
struct ArmLimits {
    float elbowMaxFlex = 145.0f;    // degrees from straight
    float acrossChest = 70.0f;      // degrees from straight ahead toward the other side, arm long
    float acrossChestBent = 115.0f; // the same with the elbow fully bent (a hand on the other shoulder)
    float behind = 135.0f;          // degrees from straight ahead back past the side (90 = out to the side)
    float swivel = 70.0f;           // degrees the elbow may swing round from where it hangs
    float pronation = 90.0f;        // forearm twist either way
    // Forearm twist the palm-up way (supination; Kees 2026-11-29: a hand under a carried board, palm up, stopped
    // 34 degrees short and came out rolled off the other hand). Negative: the same as pronation. The palm-up way is
    // + about the forearm's axis for the right arm and - for the left one on a mirrored rig (measured on the KD
    // mannequin: palm up under a board took +103 right, -139 left) [theory for other rigs].
    float supination = -1.0f;
    float wristBend = 70.0f;        // any direction
    float wristTwist = 15.0f;
    // Raised overhead the range closes in: the hand can't go as far
    // across or behind as it can at shoulder height (degrees, arm
    // straight up; between, the range blends with the elevation).
    float acrossOverhead = 35.0f;
    float behindOverhead = 100.0f;
    // The shoulder girdle (scapulohumeral rhythm): a person raising an arm
    // overhead lifts the collarbone too, about one degree for every two
    // the arm goes past shoulder height, and reaches forward with it. An
    // arm raised by the shoulder joint alone pinches the mesh there and
    // looks dislocated. Degrees the clavicle turns at most (0 = off; the
    // rig needs a clavicle bone, HumanArm::clavicle).
    float shoulderShrug = 30.0f;    // up, with the arm overhead
    float shoulderReach = 14.0f;    // forward, with the arm reaching out ahead (half of it back, behind)
    // The most the collarbone may point up from level (clavicle to shoulder, degrees), the clip's own lift and the
    // girdle's together: a hang clip raised the shoulders into the head (CB, Kees 2026-12-15 20:36: "the shoulder blades
    // should have a limit in movement"). 0 or less: no cap. KHY_SHOULDER_LIFT_MAX=<deg> overrides (A/B).
    float shoulderLiftMax = 25.0f;
};

// Built once per rig: each bone's own axis and the elbow's hinge in bone
// space, from the rest pose. `other` is the other arm (its upper bone
// gives the shoulders' line); invalid = the chest is the model's own frame.
struct HumanArm {
    TwoBoneChain chain;
    int otherShoulder = -1;
    int clavicle = -1;               // the upper arm's parent when it is a clavicle / shoulder bone (the girdle)
    bool left = false;               // the character's left arm
    glm::vec3 upperAxis{0.0f}, upperHinge{0.0f}; // upper arm's local frame
    glm::vec3 lowerAxis{0.0f}, lowerHinge{0.0f}; // forearm's local frame
    glm::quat handRest{1, 0, 0, 0};  // the hand's rest rotation in the forearm (the wrist's neutral)
    glm::vec3 forward{0, 0, 1};      // modelForward
    // True when the arm is set up.
    bool valid() const { return chain.valid(); }
};
// Sets up a human arm from its chain (and the other arm).
HumanArm makeHumanArm(const ModelData& model, const TwoBoneChain& arm, const TwoBoneChain& other = TwoBoneChain{});

// Where a hand should go and how.
struct ArmGoal {
    glm::vec3 hand{0.0f};                     // model space
    std::optional<glm::vec3> elbowToward;     // model-space point the elbow leans to (within `swivel`)
    std::optional<glm::quat> handRotation;    // model-space rotation for the hand (within the forearm and wrist ranges)
    float weight = 1.0f;                      // 0 = the animated pose, 1 = the goal
    // The clip's elbow side, not the natural one, where the arm hangs straight and the natural side is not defined (a hand under the
    // shoulder): a climb's pinned hands pass there as the body goes over them, and the natural side turns half a circle in a few frames.
    bool elbowFromClip = false;
    // Degrees the elbow turns further round the shoulder-hand line, +
    // up and out (away from the body), still within `swivel`. The body
    // awareness in khy/BodyShape.h uses it to keep the arm out of the torso.
    float swivelOffset = 0.0f;
};
// Where the hand ended up.
struct ArmResult {
    glm::vec3 hand{0.0f};   // where the hand went (model space)
    glm::quat handRotation{1, 0, 0, 0}; // the hand's rotation (model space)
    bool limited = false;   // the goal was outside the arm's ranges
};
// Moves a human arm to a goal within limits; returns where the hand went.
ArmResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits = ArmLimits{});
// The same, given `world` = poseToModel(model, pose) and keeping it so
// (updateModelBelow): no whole skeleton is computed.
ArmResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits,
                        std::vector<glm::mat4>& world);
// Where solveHumanArm would put the shoulder, elbow and hand (model
// space) for these posed bones, without posing anything: cheap enough to
// try many elbow positions.
struct ArmPoints {
    glm::vec3 shoulder{0.0f}, elbow{0.0f}, hand{0.0f};
    bool limited = false;
};
// The points of an arm for a goal, for drawing or checking.
ArmPoints humanArmPoints(const std::vector<glm::mat4>& world, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits = ArmLimits{});

// Any joint's range as swing and twist (the usual split, as khy::PoseCheck measures it): `local` the
// joint's rotation in its parent's space, `rest` the same at rest, `twistAxis` the bone's own axis in
// the parent's space (the forearm for a wrist). The turn from rest is split into the twist about
// that axis and the swing (bend) off it; each is cut back to its limit in degrees. Returns the
// nearest rotation in range (`local` itself when it already is). For a wrist: ArmLimits::wristBend
// and pronation + wristTwist.
glm::quat clampSwingTwist(const glm::quat& local, const glm::quat& rest, const glm::vec3& twistAxis, float maxSwingDegrees, float maxTwistDegrees);

// ---------------------------------------------------------------------
// Foot placement: each foot keeps its animated height above the ground
// under it (so steps still lift), the pelvis drops when a foot must go
// lower than the capsule's floor, two-bone IK bends the legs, and each
// foot tilts to lie along the slope under it (up to maxTilt). Smoothed
// over frames, so stepping onto a stair isn't a snap.
// The ground is asked for under the heel, the ball and the tip of each
// foot (the ball is the foot bone's child, when the rig has one), and the
// highest of them counts: a foot half over a step stands on the step, not
// in it. A planted foot never goes into the ground while the smoothing
// catches up; only a foot still in the air above it eases in.
// One per character: the smoothing is state, so a FootPlacer shared by
// several characters carries one's steps into the next one's legs (in
// a race, another player's jump moved your hips). Copy a set-up one.
class FootPlacer {
public:
    // model-space point -> the ground below it (model space). False = none.
    using GroundQuery = std::function<bool(const glm::vec3& from, glm::vec3& ground)>;
    // Same, plus the ground's normal there (model space, unit length).
    using SurfaceQuery = std::function<bool(const glm::vec3& from, glm::vec3& ground, glm::vec3& normal)>;

    // How the foot placer behaves: how far it may drop or raise, how fast it follows and how far a foot may tilt.
    struct Settings {
        float maxDrop = 0.45f;    // how far the pelvis may go down
        float maxRaise = 0.45f;   // how far a foot may go up
        float maxSunk = 0.15f;    // m: a sole this far under the model's floor plane is seen and lifted out of the ground (0 = not seen)
        float stairsRaiseExtra = 0.3f; // m more over a flight of stairs (the body lags the treads at a jog); 0 = none
        float probeUp = 0.5f;     // ground ray starts this far above the foot
        float smoothing = 14.0f;  // 1/s: how fast offsets follow the ground
        float maxTilt = 30.0f;    // degrees a foot may tilt to match a slope
        float riseSmoothing = 40.0f; // 1/s going up (onto a step): quicker than going down
        float tipLength = 0.4f;   // the toe tip lies this share of the ankle-to-ball length past the ball
        float heelLength = 0.25f; // and the heel this share behind the ankle
        // A foot in the air (the clip has lifted it) is raised onto a step
        // no faster than this (m/s): lifted at once, the knee snapped 30-50
        // degrees in one frame on the starter game's stairs (task 121). A
        // planted foot still comes out of the ground at once. 0 = no limit.
        float swingRiseSpeed = 3.0f;
        // Task 122h: a foot whose floor comes up more than this (m) in one frame rises at
        // swingRiseSpeed too, even with the clip's sole still down (a swing starting with the toes
        // on the floor, slid over the next stair's edge). Under it, at once (a planted foot's fit).
        float stepUpAtOnce = 0.04f;
        float swingRiseAccel = 60.0f; // m/s^2: the rise speeds up to swingRiseSpeed this fast (0 = at once)
        // s: a foot in the air comes down to lower ground (the next tread down, off a kerb) on a critically damped spring
        // with this half-life: it speeds up and slows down, the same path at any frame rate. Followed at riseSmoothing
        // instead it went at full speed at once: 8-10 cm in one frame at 60 fps and the whole 20 cm tread in one at 15 fps,
        // every step walking down stairs (Kees 2026-12-07: "when he plants the step, he kind of jerks into the spot"). 0 = off.
        float swingDropHalfLife = 0.04f;
        // ... and it looks for the step where it is going this many seconds
        // ahead (its motion over the body), so it starts to rise in time. 0 = off.
        float lookAhead = 0.3f;
        // A foot in the air over higher ground clears it by its swing height
        // or this (m), the smaller; it isn't lifted by its whole swing on top
        // (task 121b: the trailing foot walking down stairs). < 0 = off.
        float swingClearance = 0.06f;
        // ... and it never comes closer to its hip than this share of the
        // leg's length (folded flat, the knee's side is a guess and flipped
        // 50-100 degrees from one frame to the next). 0 = off.
        float minReach = 0.5f;
        // A foot the clip has nearly down (its sole within this of the
        // floor, m) is put flush on the floor; from half of it up the pull
        // fades out, so a foot lifting off leaves smoothly. Task 122c (Kees:
        // "it feels like the character is floating"): UAL's walk keeps the
        // standing sole 1-2 cm up, which the old "never into the ground"
        // rule left as it was. 0 = off.
        float soleSnap = 0.0f;
        // 1/s: the flush pull comes on this quickly (it goes at once). By sole height alone it took 1.5 cm in 1-2 frames as the
        // foot landed and the calf twitched (6 of the walk's 12 twitch frames). 0 = by height only. 15 by default since P2 (Kees
        // chose the smoother walk, 2026-11-26).
        float soleSnapIn = 15.0f;
        // Task 122c: on a slope the floor under a foot is the plane under its
        // ball (heel and toe only count as a step above it). Off: the
        // highest of heel, ball and toe, which stood a foot 5-7 cm over a
        // 14 degree slope going up.
        bool slopePlane = true;
        // Task 122c: the look-ahead's step is wanted only while the foot
        // rises (until the clip brings it down). Off: to the end of the swing.
        bool lookAheadUntilDown = true;
        // Task 122c: a foot within this of its floor (m) whose toe alone is
        // over a higher step moves back off the edge rather than up onto
        // it (the ball's tread is its floor). 0 = off (up onto it).
        float toeBackOff = 0.12f;
        // Task 122d (Kees: "on the stairs I can clearly see it floating"):
        // a foot near the floor across a stair's edge, its ball on
        // one tread and its heel over the other, moves forward up to this
        // (m) so the whole foot stands on the ball's tread; the heel no
        // longer hangs over the step below (or stands on the one above,
        // the ball in the air). Only near the floor, as toeBackOff. 0 = off.
        float heelOnTread = 0.22f;
        // m/s^2: the pelvis coming back up (the foot that held it down on a
        // lower stair lifting off) speeds up at most this fast. Task 122d:
        // it came up 4 cm a frame, every joint of the body at 140-200 m/s^2
        // in one frame, the stairs' twitches. Lower is always safe (a leg
        // reaches less far, never too far). 0 = off.
        float pelvisRiseAccel = 20.0f;
        // Bug 218-34 (Kees: on a 5 cm kerb "the hips drop at once, then the legs over-reach"): m/s the pelvis goes
        // down at most for a lower foot (stepping off a kerb it eased 10 cm down in 0.15 s, 1.2 m/s). The foot
        // still reaches its floor: the leg stretches a little more meanwhile (within its length). 0 = no limit.
        float pelvisDropSpeed = 0.6f;
        // Task 122g (Kees: "the feet are not planted ... they're actually
        // floating under stairs"): footstep planning, after Johansen 2009
        // ("Automated Semi-Procedural Animation for Character Locomotion",
        // ch. 5: the footstep is predicted when the foot lifts, and the
        // swing goes to it). As a foot leaves the ground its landing spot is
        // predicted (where the clip put it down last time, carried on by the
        // body's motion over the rest of the swing); on stairs (a riser of at
        // least 4 cm within reach) the ground along the walk is sampled and
        // the landing moves forward or back, at most this far (m), to the
        // nearest spot where the whole foot, heel to toe, stands on one
        // tread, preferring a tread the other foot is not on. The move grows
        // over the first part of the swing, so the foot comes down straight
        // onto the step instead of sliding along it at the end
        // (toeBackOff and heelOnTread stay as the fallback). 0 = off.
        float planFoothold = 0.2f;
        float planMargin = 0.035f;     // m clear of a tread's edges at both ends of the foot (the landing guess is off by up to 4 cm)
        float planHeelBack = 0.06f;    // m from the ankle back to the heel's end
        float planReach = 0.65f;       // share of the swing by which the move is all there
    };

    FootPlacer() = default;
    FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis);
    FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis, const Settings& s);
    // True when it is set up.
    bool valid() const { return m_left.valid() && m_right.valid() && m_pelvis >= 0; }

    // `weight` 0 = off (e.g. in the air, where feet must not reach down).
    void apply(const ModelData& model, Pose& pose, const SurfaceQuery& ground, float dt, float weight = 1.0f);
    // Flat feet: every ground counts as level.
    void apply(const ModelData& model, Pose& pose, const GroundQuery& ground, float dt, float weight = 1.0f);
    // The (smoothed, clamped) ground normal each foot is tilted to; 0 = left.
    glm::vec3 footNormal(int foot) const { return m_footNormal[foot & 1]; }
    float pelvisOffset() const { return m_pelvisOffset; } // m, model space: how far the pelvis is moved for the feet
    float footOffset(int foot) const { return m_footOffset[foot & 1]; } // m, model space: how far the foot is moved up (- down) for the ground
    Settings& settings() { return m_s; } // to change
    // The body's velocity in model space this frame (m/s), for the footstep
    // planning (Settings::planFoothold): where a lifted foot will land.
    void setBodyVelocity(const glm::vec3& modelSpace) { m_bodyVelocity = modelSpace; }
    // How far the model's origin went up in the world since the last frame
    // (model space, m). Task 122g: the feet's offsets are smoothed in model
    // space, so a body rising up a step (the floor going down under it in
    // model space) left a landing foot 3-5 cm over the tread, smoothing down
    // after a floor that only seemed to move, and the foot lock held it
    // there. The offsets are moved by the rise first: the ground stays put.
    void setBodyRise(float modelSpace) { m_bodyRise = modelSpace; }
    // How far the footstep planning moves foot `foot` this frame (model space, m), and
    // how many landings it has moved since the start (tests, the stats).
    glm::vec3 plannedShift(int foot) const { return m_planApplied[foot & 1]; }
    int plannedLandings() const { return m_plannedLandings; } // (see plannedShift)
    // Task 122i: a step plan saw a riser (stairs) within the last second.
    bool onStairs() const { return m_stairsAge < 1.0f; }

private:
    TwoBoneChain m_left, m_right;
    int m_pelvis = -1;
    int m_ball[2] = { -1, -1 };         // the foot bones' first child (ball / toes), or -1
    float m_ankleRest[2] = { 0.0f, 0.0f }; // rest-pose heights above the floor (model y = 0)
    float m_ballRest[2] = { 0.0f, 0.0f };
    Settings m_s;
    float m_footOffset[2] = { 0.0f, 0.0f };
    float m_snapNow[2] = { 0.0f, 0.0f }; // the flush pull applied (soleSnapIn)
    float m_riseSpeed[2] = { 0.0f, 0.0f }; // m/s each foot is rising at (swingRiseAccel)
    float m_dropVel[2] = { 0.0f, 0.0f };   // m/s each foot in the air is coming down at (swingDropHalfLife), <= 0
    glm::vec3 m_backOff[2]{};
    glm::vec3 m_lastFoot[2]{};      // last frame's animated ankles (model space), for lookAhead
    bool m_haveLastFoot = false;
    float m_aheadFloor[2] = { -1e9f, -1e9f }; // the highest step the look-ahead saw this swing
    float m_pelvisOffset = 0.0f;
    float m_pelvisSpeed = 0.0f;     // m/s of m_pelvisOffset last frame (pelvisRiseAccel)
    glm::vec3 m_footNormal[2] = { glm::vec3(0, 1, 0), glm::vec3(0, 1, 0) };
    // Footstep planning (Settings::planFoothold).
    glm::vec3 planFootstep(int foot, const glm::vec3& clipAnkle, float soleAbove, const SurfaceQuery& ground, float dt);
    float planShift(int foot, const glm::vec3& landing, const glm::vec3& forward, const SurfaceQuery& ground, float otherFloor, bool otherDown,
                    bool* stairs, const float* keepTread, float* tread) const;
    glm::vec3 m_bodyVelocity{0.0f};
    float m_bodyRise = 0.0f;
    glm::vec3 m_forward{0.0f, 0.0f, 1.0f}; // the model's forward (when it stands still)
    float m_footFront[2] = { 0.2f, 0.2f }; // m from the ankle to the toe tip along the foot, at rest
    bool m_air[2] = { false, false };
    float m_airTime[2] = { 0.0f, 0.0f };
    float m_swingTime[2] = { 0.0f, 0.0f };    // the last swings' length (s), 0 = none yet
    glm::vec3 m_landAt[2]{};                   // where the clip put the ankle down last time (model space)
    bool m_haveLand[2] = { false, false };
    int m_plans[2] = { 0, 0 };                 // plans made this swing (one as it lifts, one at 40 %)
    glm::vec3 m_plan[2]{}, m_planApplied[2]{};
    bool m_planStairs[2] = { false, false };  // this swing's plan found a step's edge
    float m_planTread[2] = { 0.0f, 0.0f };     // the chosen tread's height over the other foot's floor
    float m_planFloor[2] = { 0.0f, 0.0f };     // the planned landing's tread (model space), this frame
    bool m_planFloorOk[2] = { false, false };
    int m_plannedLandings = 0;
    float m_stairsAge = 1e9f; // s since a plan last saw a riser (onStairs)
};

// ---------------------------------------------------------------------
// Retargeting: play one skeleton's clips on another (UAL's mannequin
// clips on a Synty character). Bones pair up by name, forgivingly
// (case, "mixamorig:" style prefixes, Synty's "indexFinger" / "finger"
// for index / middle). Each matched bone copies the source's rotation
// *change from its rest pose*, in model space, so bones whose axes point
// differently still move the same way; the pelvis also copies its
// motion, scaled by leg length. Unmatched target bones stay at rest.
//
// Rest matching (on by default): skeletons modelled in different rest
// poses (an A-pose character, arms 45 degrees down, playing T-pose
// clips) would otherwise keep that difference in every frame, arms
// through the hips. Each arm and leg bone (clavicle to forearm, thigh and
// calf) is first turned to point the way the source's points at rest, so
// the source's rest pose becomes the target's and every clip lines up;
// hands turn with the forearm, feet stay flat, the spine keeps its curve.
//
// The one contract (PointDown, "Importing animated 3D characters"): a
// clip only means something for the skeleton it was made for. The match
// lists what didn't pair up, so a silent half-working retarget shows.
struct BoneMatch {
    std::vector<int> sourceOf;               // per target bone: source bone or -1
    std::vector<std::string> unmatchedTarget; // target bones left at rest
    int matched = 0;
};
// A bone name in a standard form, so names from different rigs match.
std::string canonicalBoneName(const std::string& name);
// A bone's key, what a saved link (a pose's "bone:<key>" turn) names it by: its canonical name, else its own, with
// "#2", "#3"... when bones before it in the rig have the same one, so two bones that share a name are still told
// apart (Kees 2026-11-29: pick by the bone, never by a name that two things can have). The editor picks by index.
std::string boneKey(const ModelData& rig, int bone);
// The bone a key names: boneKey's, a bone's own name, or any spelling canonicalBoneName knows; -1 for none.
int boneOfKey(const ModelData& rig, const std::string& key);
// Keeps some bones still (khy/Interactions.h Entry::stillBones: a held hammer's arm while running): each named bone
// takes its turn from `still` (the standing pose) instead of `pose`, blended by `weight` (0 none .. 1 all). Names as
// boneOfKey reads them; an unknown name is skipped. Its children follow it, so a still forearm carries the hand. Returns
// how many bones were held.
int holdBonesStill(const ModelData& rig, Pose& pose, const Pose& still, const std::vector<std::string>& bones, float weight = 1.0f);
// Swings an arm out from the body by `degrees` about `axis` (model space, through the shoulder: the body's forward for a
// sideways swing), whichever way takes `hand` farther from the up line through `centre` (model space): a hanging arm and
// what it holds kept clear of the legs as they swing. `upperArm` and `hand` are bone indices. False when they are not
// valid. Its children follow it.
// Turns each named bone (boneOfKey spellings) by its degrees (pitch about x, yaw about y, roll about z, in the bone's own
// axes) on top of the pose, times `weight`: a held thing's hold pose (interact::Entry::holdPose). Returns how many turned.
int turnBones(const ModelData& rig, Pose& pose, const std::map<std::string, glm::vec3>& turns, float weight = 1.0f);
// Turns the arm from upperArm out about axis through centre by degrees, keeping the hand's own turn; false if the bones are missing.
bool swingArmOut(const ModelData& rig, Pose& pose, int upperArm, int hand, const glm::vec3& centre, const glm::vec3& axis, float degrees);
// The shared humanoid skeleton every rig is matched through: true for the
// canonical names (UE mannequin style) canonicalBoneName gives a person's
// bones: root, pelvis, spine_01..05, neck_01/02, head, and per side
// (_l/_r) clavicle, upperarm, lowerarm, hand, thigh, calf, foot, ball and
// the fingers thumb/index/middle/ring/pinky _01.._03. A bone that is none
// of these (a twist bone, a prop socket) retargets only by its exact name.
bool isHumanBoneName(const std::string& canonical);
// Which way the character faces in its model space (horizontal unit
// vector), from where its left and right thighs (or upper arms) are in
// the rest pose. UAL's mannequin faces -Z, Synty characters +Z: a
// retarget turns the motion by the difference, and a game turns the
// model so this points where the character walks. (0,0,1) if unknown.
glm::vec3 modelForward(const ModelData& model);
// Matches a source model's bones to a target's by name (canonicalBoneName: forgiving of prefixes and spelling).
BoneMatch matchBones(const ModelData& source, const ModelData& target);
// The same, with names a rig's own file gives bones that the forgiving
// match can't place (a "Hip_Ctrl" that is the pelvis): file name -> the
// canonical name it stands for (canonicalBoneName's: "pelvis", "thigh_l",
// "upperarm_r", "hand_l"...). Either map may be empty.
using BoneAliases = std::unordered_map<std::string, std::string>;
// Matches a source model's bones to a target's by name, with each rig's aliases.
BoneMatch matchBones(const ModelData& source, const ModelData& target, const BoneAliases& sourceAliases, const BoneAliases& targetAliases);

// ---------------------------------------------------------------------
// Mirroring: a clip played on the other side (a left-handed swing from a
// right-handed one, a turn left from a turn right). Bones pair up by
// canonical name (thigh_l <-> thigh_r, index_01_l <-> index_01_r); each
// bone takes its partner's *change from rest*, reflected through the
// character's own middle plane (from modelForward), so it works whatever
// way the rig's bone axes point, as long as the rest pose is symmetric.
// Bones without a partner (spine, head) mirror onto themselves; root
// travel to the side flips too.
// Each bone's partner (itself when it has none).
std::vector<int> mirrorBones(const ModelData& model, const BoneAliases& aliases = BoneAliases{});
ModelAnimation mirrorAnimation(const ModelData& model, const ModelAnimation& clip, const BoneAliases& aliases = BoneAliases{});
// Every source clip as a clip for the target skeleton.
std::vector<ModelAnimation> retargetAnimations(const ModelData& source, const ModelData& target, const BoneMatch& match, bool matchRest = true);

// The same retarget, one pose at a time: drives a second skeleton from
// the poses a first one is given every frame (IK and all), so a game can
// keep its procedural animation on one rig and draw any matching
// character with it (Climb Race's and Tennis's Synty people).
class PoseRetarget {
public:
    PoseRetarget() = default;
    PoseRetarget(const ModelData& source, const ModelData& target);
    PoseRetarget(const ModelData& source, const ModelData& target, const BoneMatch& match, bool matchRest = true);
    // True when it is set up.
    bool valid() const { return m_match.matched > 0; }
    // Which bones matched.
    const BoneMatch& match() const { return m_match; }
    // sourceLocals: each source bone's local transform (a Pose made
    // into matrices, ModelModule::boneLocals); out: the target's.
    void apply(const std::vector<glm::mat4>& sourceLocals, std::vector<glm::mat4>& targetLocals) const;
    // The target's model matrix relative to the source's: turned to face
    // the same way and scaled to the source's height. Draw it at
    // sourceTransform * placement().
    const glm::mat4& placement() const { return m_placement; }
    // The largest rest-pose difference rest matching turned a bone by,
    // in degrees (0 with it off, or for skeletons resting alike).
    float restDifferenceDegrees() const { return m_restDifference; }

private:
    BoneMatch m_match;
    std::vector<int> m_sourceParent, m_targetParent;
    std::vector<glm::vec3> m_sourceRestPos;
    std::vector<glm::quat> m_sourceRestRot, m_targetRestRot;
    std::vector<glm::quat> m_restFix; // per target bone, model space: its rest direction onto the source's
    float m_restDifference = 0.0f;
    std::vector<glm::mat4> m_targetRest;
    std::vector<BoneTRS> m_targetLocalRest;
    std::vector<bool> m_moves;
    float m_travel = 1.0f;
    glm::quat m_turn{1, 0, 0, 0};
    glm::mat4 m_placement{1.0f};
};

// Adds `source`'s clips to `rig` when both use the same skeleton but the
// files list the bones in a different order or with extras (a second
// animation library for the same mannequin, animation-only FBX files for
// a Sidekick character): each rig bone takes the source bone of the same
// name, bones the source lacks stay at rest. No retargeting: use
// retargetAnimations for a different skeleton. Returns the clips added.
size_t appendClipsByBoneName(ModelData& rig, const ModelData& source);

} // namespace khy
