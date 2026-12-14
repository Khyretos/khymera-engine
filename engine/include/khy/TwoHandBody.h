#pragma once

#include "khy/AnimRig.h"
#include "khy/BodyShape.h"
#include "khy/Equipment.h"
#include "khy/ModelAsset.h"
#include "khy/TwoHandTool.h"

#include <array>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace khy {

// A long tool in both hands (a sledgehammer): the body's part of carrying and swinging it, shared by every
// game (Kees 2026-11-25: one sledgehammer animation set, no game-owned copies). TwoHandSwing
// (khy/TwoHandTool.h) says where the tool is in body space each frame; these turn the bones for it and say
// where the hands, elbows and the tool go. A game's own body (its walk, run and jump) calls them each frame
// after the clips, in this order, then hands `hand`/`elbow`/`handTurn` to its arm IK (CharacterIk::hand) and
// draws the tool at `itemWorld`:
//
//     swing.setHold(pace, firstPerson);  swing.advance(dt);
//     steady = khy::steadyChest(rig, pose, swing, facing, toWorld, steady, dt);
//     khy::twistSpine(rig, pose, swing);
//     khy::bendForLowBlow(rig, pose, swing, facing, toWorld);
//     const khy::TwoHandTargets t = khy::twoHandTargets(swing, held, frame);
//
// Bones are found by their canonical names (canonicalBoneName): pelvis, spine_01..03, thigh_l/r, upperarm_l/r.
// `facing` is the body's forward in the world (Locomotion::facing()); `toWorld` the model's transform.

// The walk and run clips turn the shoulders against the hips with each step; carrying in both hands people
// keep the chest square to the tool. Turns spine_02/03 back by `share` of the shoulder line's yaw off
// `facing`, eased out (6 per second) while a swing turns the chest itself. Pass the value it returned last
// frame as `steadyNow` (start at 0).
float steadyChest(const ModelData& rig, Pose& pose, const TwoHandSwing& swing, glm::vec3 facing, const glm::mat4& toWorld,
                  float steadyNow, float dt, float share = 0.85f);
// The swing turns the hips first and the chest after (TwoHandSwing::twistAhead): pelvis and spine_01..03,
// the thighs turned back so the feet stay put.
void twistSpine(const ModelData& rig, Pose& pose, const TwoHandSwing& swing);
// A low blow (TwoHandSwing::lowNow): the spine bows at the hips and the pelvis drops (the feet's IK then
// bends the knees).
void bendForLowBlow(const ModelData& rig, Pose& pose, const TwoHandSwing& swing, glm::vec3 facing, const glm::mat4& toWorld);
// The same bow by hand: spine_01..03 tipped `degrees` forward about the body's right (40/35/25% each), the pelvis
// `drop` m down and a little back (the feet's IK bends the knees). Kreative Destruction: leaning in to a hand's reach.
void bowSpine(const ModelData& rig, Pose& pose, glm::vec3 facing, const glm::mat4& toWorld, float degrees, float drop);
// G335 (KD barrow tip): the whole body leaned forward from the ankles, `degrees` about the body's right, as a pusher
// leans into grips above and ahead of the shoulders (a waist bow only lowers the shoulders). The pelvis and all above
// it turn about the line through the ankles' middle (foot_l/foot_r), so the shoulders go forward by about their height
// times sin(degrees); the feet bones are turned back so the soles stay as they were (the feet's IK then puts them back
// where they stand). Needs the pelvis and both feet; does nothing on a rig without them.
void leanFromFeet(const ModelData& rig, Pose& pose, glm::vec3 facing, const glm::mat4& toWorld, float degrees);
// The least lean (degrees, 0..maxDegrees, in steps of a quarter degree) that brings `shoulder` within `reach` m of
// `grip`, leaned about the ankles' middle `ankles` round `right` (the body's right; any frame, all four in the same
// one): 0 when it is in reach already; when no lean up to maxDegrees reaches, the one that comes nearest.
float leanToReach(glm::vec3 ankles, glm::vec3 shoulder, glm::vec3 grip, float reach, glm::vec3 right, float maxDegrees);

// What is held: the item with its grips (grips[0] the top hand's, grips[support] the lower hand's, at the
// handle's end), the hands' equipment (palms), which hand is on top (0 left, 1 right), the item's own face
// direction (its striking face, item space) and the length from grips[0] to the head's middle.
struct TwoHandHeld {
    const Equipment* equip = nullptr;
    const Equippable* item = nullptr;
    int topSide = 1;
    int support = 1;
    glm::vec3 face{ 0.0f, 0.0f, 1.0f };
    float length = 0.7f;
    // Kees 2026-11-26 (R11): the hands are anchors on the item, not animated. How far (m) the lower hand may slide along
    // the handle from its grip (a hammer loosened a little on impact); 0 = none (the default). itemFromHands reports
    // the slide; past this the motion verifier's Socket check fails.
    float gripSlide = 0.0f;
};
// This frame: the body's facing and transform, how far the tool is taken out (0 hanging at the side .. 1 in
// the hands), and the shoulders as drawn last frame with each arm's reach (the reach guard: a grip past
// its arm's reach brings the whole tool in; armReach 0 turns it off).
struct TwoHandFrame {
    glm::vec3 facing{ 0.0f, 0.0f, -1.0f };
    glm::mat4 toWorld{ 1.0f };
    float raise = 1.0f;
    glm::vec3 shoulderWorld[2]{};
    float armReach[2] = { 0.0f, 0.0f };
    // Each forearm as the hand bone sees it at rest: the way from the elbow to the wrist in the hand bone's own
    // space, and its length (m). Given (length > 0), each elbow's hint is where that forearm puts the elbow for the
    // hand's planned turn, so the wrist stays in its range (a sledge's top hand at the hit was turned past it, its
    // palm off the handle); 0 = the old hint, below the hand and out to its side. khy::forearmInHand measures it.
    glm::vec3 forearmInHand[2]{};
    float forearmLength[2] = { 0.0f, 0.0f };
    // A script holds the tool still (Kees 2026-11-29: a crowbar wedged in a joint, "socketed grips so the hands stay
    // stuck to it"): when set, the tool goes to this world transform, blended in by pinWeight (0..1, eased by the
    // game), and the reach guard leaves it there; the hands go to its grips as far as the arms reach. nullptr = the swing.
    const glm::mat4* itemPin = nullptr;
    float pinWeight = 1.0f;
};
// The forearm as the hand bone sees it at rest (TwoHandFrame::forearmInHand): `rest` the rest pose in model space,
// `elbow` and `hand` the bones. Returns the length (m, 0 if a bone is missing) and sets `dirInHand`.
float forearmInHand(const std::vector<glm::mat4>& rest, int elbow, int hand, glm::vec3& dirInHand);
// Where things go (world space unless it says model): the tool, each hand (0 left, 1 right) with its turn
// and its elbow's hint (where its forearm puts the elbow for that turn, or below the hand and out to its side), the hands in model space and the tool's
// capsule (for PoseCheck::Wanted), the body's axes in model space, and `raised` (the eased raise; the
// lower hand takes hold past 0.6, both hands count as on it at 1).
struct TwoHandTargets {
    glm::mat4 itemWorld{ 1.0f };
    glm::vec3 hand[2]{};
    glm::quat handTurn[2]{ glm::quat(1.0f, 0.0f, 0.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f) };
    glm::vec3 elbow[2]{};
    glm::vec3 handModel[2]{};
    Capsule toolModel;
    glm::vec3 forwardModel{ 0.0f, 0.0f, 1.0f }, upModel{ 0.0f, 1.0f, 0.0f };
    float raised = 1.0f;
};
// Where both hands, the chest and the hips go this frame for a two-handed swing.
TwoHandTargets twoHandTargets(const TwoHandSwing& swing, const TwoHandHeld& held, const TwoHandFrame& frame);

// Kees 2026-11-26 (R11, "the hands are your anchor points"): the item as the drawn hands hold it, after the arms'
// IK. It sits rigidly on the top hand (that hand's grip exactly where the hand is, turned with it), its handle
// turned about that grip toward the lower hand, so both hands are on it whatever the arms could reach. Model space:
// `topHand` the top hand bone's transform, `lowerHand` the lower hand bone's place. `slide` is how far the lower hand
// sits along the handle from its own grip (m, + toward the top hand); the game draws the item at `itemModel`.
struct TwoHandFit {
    glm::mat4 itemModel{ 1.0f };
    float slide = 0.0f;
};
// The fit above: where the item goes so both drawn hands hold it.
TwoHandFit itemFromHands(const TwoHandHeld& held, const glm::mat4& topHand, const glm::vec3& lowerHand);

// Kees 2026-11-28 (grip order: the slots, the hands on them, each palm turned to the best tangent within the wrist's
// range, then the fingers): after itemFromHands, each hand turns about its own bone so its palm lies on the handle
// at `itemModel`. A round handle can be held at any roll about its line, so `rolls` rolls are tried (every 360/n
// degrees), each cut back to the wrist's range (clampSwingTwist with `limits`: wristBend, pronation + wristTwist,
// from the rest pose `rest`), and the one whose palm ends nearest the handle's line wins (then the least turn).
// Rotation only: the bones stay where the fit put them. `world` = poseToModel(rig, pose) before; `handBone` the
// hand bones (0 left, 1 right). Returns each palm's distance from the handle's line after (m, -1 for a hand left).
std::array<float, 2> handsOntoGrips(const ModelData& rig, Pose& pose, const std::vector<glm::mat4>& world, const TwoHandHeld& held,
                                    const glm::mat4& itemModel, const int handBone[2], const Pose& rest, const ArmLimits& limits, int rolls = 24);

// Where to stand for an aimed swing and the target in body space (D-46/D-51): a swing whose face meets
// `targetWorld` looking `faceWorld` (zero: from the chest to the target). The stance is square to the way
// the face looks, the hands (the contact pose's grip) swing.stanceReach in front of the feet at the hit.
// `stand` is that place; `distance` how far it is from `feet`. A game walks there first when distance is
// over 0.5 m (up to about 3 m), else steps there in the wind-up: `stepTo` is the one step (at most 0.5 m;
// none under 0.2 m: the arms take that up). `targetBody`/`faceBody` are what TwoHandSwing::aim takes, from
// `stepTo` and `facing`. Without this a swing gets no target and lands ahead and to the side (CB, b41 films).
struct TwoHandStance {
    glm::vec3 facing{ 0.0f, 0.0f, -1.0f };
    glm::vec3 stand{ 0.0f }, stepTo{ 0.0f };
    float distance = 0.0f;
    glm::vec3 targetBody{ 0.0f }, faceBody{ 0.0f, 0.0f, 1.0f };
};
// The stance and body-space target for a swing at targetWorld (see TwoHandStance).
TwoHandStance twoHandStance(const TwoHandSwing& swing, const glm::vec3& feet, const glm::vec3& facing, const glm::vec3& targetWorld,
                            glm::vec3 faceWorld, float length, float faceOffset);
// The same body-space target and face for feet already where they will stand (after a walk-up).
TwoHandStance twoHandStanceHere(const glm::vec3& feet, const glm::vec3& facing, const glm::vec3& targetWorld, glm::vec3 faceWorld);

} // namespace khy
