#pragma once
// Learned from (textbook): Ericson 2005, "Real-Time Collision Detection" (Morgan Kaufmann), 5.1.9: closest points of two segments. Idea only, no code taken.

#include "khy/BodyShape.h"
#include "khy/ModelAsset.h"
#include "khy/Ragdoll.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Hitboxes for melee (docs/HITBOXES.md): capsules (khy::Capsule, from
// BodyShape.h) that ride a skeleton's
// bones, so a hit lands on the arm, the head or the tail it touched, and
// strikes (a fist, a blade, a claw) that are swept from where they were
// last step to where they are now, so a fast swing can't pass through a
// thin arm between two steps. Plain maths, no physics engine: khy::Combat
// uses it, and unit tests and tools can drive it directly.
//
//   // once per model: a person from its fitted body (khy::BodyShape),
//   khy::HitboxSet set = khy::hitboxesFromBodyShape(khy::BodyShape::fit(model));
//   // an animal or a creature from its ragdoll, in any pose (model space):
//   khy::HitboxSet beast = khy::hitboxesFromRagdoll(rig, pose, khy::buildQuadrupedRagdoll(rig, pose));
//   // every step, from the animated pose:
//   khy::placeHitboxes(set, instanceTransform, models.boneWorld(id), hurt);
//   combat.get(fighter).setHurtBoxes(hurt);
//
// A sweep of 1,000 fighters x 16 capsules against 100 swings costs about
// 0.8 ms a step on one core (hitbox-bench in the project files).

// What part of a body a hurt box is. Games scale damage and poise by it
// (a head hit hurts more, a tail can be cut off) and pick the reaction.
enum class BodyZone : uint8_t { Body, Head, Arm, Leg, Tail, Weak };
const char* toString(BodyZone z); // "body", "head", "arm", "leg", "tail" or "weak spot"

// Which zones an attack can land on (AttackDesc::zones): a low sweep only
// the legs, a grab only the body. Bits of zoneBit(zone).
using ZoneMask = uint8_t;
// The bit of a body zone, for sets of zones.
constexpr ZoneMask zoneBit(BodyZone z) { return static_cast<ZoneMask>(1u << static_cast<unsigned>(z)); }
constexpr ZoneMask kAllZones = 0x3f;

// A hurt box placed in the world for this step.
struct HurtBox {
    Capsule shape;
    BodyZone zone = BodyZone::Body;
    int part = -1; // index into HitboxSet::capsules, -1 = none (the upright fallback)
    int bone = -1; // the bone it rides (BoneCapsule::bone), -1 = none: G1013 tests that bone's skin piece
    // What a clean hit here does, times the attack's damage, poise
    // damage and hit stun (BoneCapsule::damageScale, poiseScale, stunScale).
    float damageScale = 1.0f, poiseScale = 1.0f, stunScale = 1.0f;
};

// A capsule riding a bone: its ends in the bone's own space.
struct BoneCapsule {
    std::string name;  // "head", "lowerarm_l", "tail_2"
    int bone = -1;
    glm::vec3 a{0.0f}, b{0.0f};
    float radius = 0.05f; // model units
    BodyZone zone = BodyZone::Body;
    // A head hit hurts more, a horn less, a guard arm stuns less (see applyZoneScales).
    float damageScale = 1.0f, poiseScale = 1.0f, stunScale = 1.0f;
    // A part that breaks (a horn, a tail, a claw): the damage it takes
    // before it does. 0 = it doesn't. Combatant::setParts tracks it.
    float breakHealth = 0.0f;
    // Task 186, wounds (khy/Wounds.h): the damage from edged hits before the part is cut off (with every part further
    // out on its limb); 0 = never. And a vital point (the neck, the head): a thrust into it kills at once.
    float severHealth = 0.0f;
    bool vital = false;
    // Task 177, blade resistance: the energy (J) an edge spends cutting all the way through the part (flesh and bone);
    // an edged blow that carries more cuts through at once and goes on, one that carries less stops in it. 0 = no
    // resistance rule (the blade never stops).
    float cutResistance = 0.0f;
    // Not hit at all (a tail that was cut off): placeHitboxes skips it,
    // the other parts keep their numbers.
    bool off = false;
};

// A set of hit capsules on the bones.
struct HitboxSet {
    std::vector<BoneCapsule> capsules;
    int find(const std::string& name) const; // -1 if none
    bool empty() const { return capsules.empty(); } // no capsules
};

// Damage and poise scales by zone, for applyZoneScales. The defaults are
// a Monster Hunter-ish start: the head and weak spots hurt more and stagger
// more, limbs a little less, the tail about the same.
struct ZoneScales {
    float damage[6] = { 1.0f, 1.5f, 0.8f, 0.8f, 0.9f, 2.0f };
    float poise[6] = { 1.0f, 1.5f, 0.8f, 0.8f, 1.0f, 1.5f };
    float stun[6] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
};
// Sets every capsule's damageScale, poiseScale and stunScale from its zone.
void applyZoneScales(HitboxSet& set, const ZoneScales& scales = {});

// A person's hurt boxes: the 16 capsules of its BodyShape (fitted to the
// skinned mesh, so the hands and a broad chest are covered as drawn).
// Zones: head (and neck), arms (and hands), legs, the rest Body.
HitboxSet hitboxesFromBodyShape(const BodyShape& body);

// The hurt boxes of a body from its ragdoll (buildHumanoidRagdoll gives 11,
// buildQuadrupedRagdoll 12-13): each box becomes a capsule as long and as
// thick as the box, riding the first bone the body lists. A tail becomes
// one capsule per tail bone, so a curled tail is hit where it is.
// `boneModel` is the pose the ragdoll was built from, in the same space
// (model space is easiest: placeHitboxes adds the instance). Zones come
// from the body names: head, arms, legs (thigh, calf, upper/lower leg),
// tail, the rest Body.
HitboxSet hitboxesFromRagdoll(const ModelData& model, const std::vector<glm::mat4>& boneModel, const RagdollDesc& ragdoll);

// World hurt boxes for this pose. `boneModel` is each bone's model-space
// transform (ModelModule::boneWorld), `instance` the model's placement;
// radii scale with the instance. Capsules that are `off` are left out.
// Replaces `out`.
void placeHitboxes(const HitboxSet& set, const glm::mat4& instance, const std::vector<glm::mat4>& boneModel, std::vector<HurtBox>& out);

// A strike volume riding a bone: a fist, a knee, a blade from the hilt to
// the tip. Ends in the bone's space, like BoneCapsule.
struct StrikeVolume {
    std::string name;
    int bone = -1;
    glm::vec3 a{0.0f}, b{0.0f};
    float radius = 0.05f;
};
// A volume around the end of a limb: from `bone`'s origin, continued past
// it along the limb (`parent` -> `bone`) by `extend` of that limb's length,
// e.g. a fist from the hand bone, a foot from the foot bone. -1 bone if a
// bone is missing. Built from `boneModel` like hitboxesFromRagdoll.
StrikeVolume limbEndVolume(const ModelData& model, const std::vector<glm::mat4>& boneModel, const std::string& name, const std::string& parent,
                           const std::string& bone, float radius, float extend = 0.35f);
// A volume from model-space points (a weapon's hilt and tip as they sit
// in the hand in this pose).
StrikeVolume boneVolume(int bone, const std::vector<glm::mat4>& boneModel, const glm::vec3& modelA, const glm::vec3& modelB, float radius,
                        std::string name = {});
// The strike volume in the world for this pose (radius scaled with the instance); empty for a missing bone.
Capsule placeStrike(const StrikeVolume& v, const glm::mat4& instance, const std::vector<glm::mat4>& boneModel);

// ---- the maths

// Closest points of segments p1..q1 and p2..q2 (Ericson, Real-Time
// Collision Detection 5.1.9). Returns the squared distance.
float closestSegmentPoints(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2, glm::vec3& c1, glm::vec3& c2);
// Surface gap between two capsules (negative = overlapping), and where
// they touch (between the two closest points, on the surfaces' midpoint).
float capsuleGap(const Capsule& x, const Capsule& y, glm::vec3* contact = nullptr);
// capsuleGap <= 0: they overlap or just touch.
inline bool capsulesTouch(const Capsule& x, const Capsule& y, glm::vec3* contact = nullptr) { return capsuleGap(x, y, contact) <= 0.0f; }

// A strike moving from `from` to `to` over one step, against a still
// target. Tested at enough points along the way that neither end moves
// more than the two radii between two tests (at most `maxSteps`), so a
// thin blade can't skip over a thin arm. Returns the first touch: `when`
// 0..1 along the step and the contact point.
struct SweepHit {
    bool hit = false;
    float when = 0.0f;
    glm::vec3 point{0.0f};
};
// Sweeps a capsule from one place to another against a target.
SweepHit sweepCapsule(const Capsule& from, const Capsule& to, const Capsule& target, int maxSteps = 16);
// How many tests sweepCapsule makes for this motion against a target of
// `targetRadius` (1 = the strike didn't move far enough to need more).
int sweepSteps(const Capsule& from, const Capsule& to, float targetRadius, int maxSteps = 16);

// The smallest sphere-ish bound around a set of capsules (centre, radius).
void boundCapsules(const Capsule* caps, size_t n, glm::vec3& center, float& radius);

// ---- timing from the clip

// When in a clip a strike lands: the stretch where the striking bone is
// furthest out along `forward` (model space, e.g. khy::modelForward).
// Sampled at the clip's own frames; `bones` are the limbs that can strike
// (both fists for a punch: whichever reaches furthest). The active window
// is where the reach is within `share` of the clip's whole travel from its
// peak (0.8 = the last fifth of the extension and back), ending at most
// half the extension's length (but no less than 0.1 s) after the peak: a
// limb held out has stopped striking. As fractions of the clip, so a game
// can time the attack to the motion:
//   khy::StrikeTiming t = khy::strikeTiming(anims, clip, rig, { hand_l, hand_r }, khy::modelForward(rig));
//   attack = khy::timeAttack(attack, t.from, t.to, attack.windup + attack.active + attack.recovery);
struct StrikeTiming {
    bool found = false;
    float from = 0.0f, peak = 0.0f, to = 0.0f; // fractions of the clip, 0..1
    float reach = 0.0f;                        // how far the bone travels along forward (model units)
    int bone = -1;                             // the bone that reached furthest
};
// When in a swing the strike happens.
StrikeTiming strikeTiming(const AnimationSet& anims, int clip, const ModelData& model, const std::vector<int>& bones, const glm::vec3& forward,
                          float share = 0.8f);

} // namespace khy
