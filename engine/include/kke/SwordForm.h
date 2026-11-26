#pragma once
// The sword form: a one-handed sword's guard and cuts as hand paths, for a body whose clips swing a
// sword badly (Kees 2026-11-26, the dungeon spar: the guard held the sword inward, "if somebody kicks the
// person, he could cut himself"; the cuts made "some weird backhand swing" and "a very strange double
// movement"; "you hold the sword in front of you, and if you swing, you kind of extend your arm out, and
// then you swing inwards"; a combo goes on from where the last cut left the arm).
//
// Measured on the clips the spar played (UAL 2 Sword_Regular_A/B): each light cut first took the blade back
// behind the body (its tip pointing backward) and only then cut, and the next cut wound up again the same
// way. Here a cut is three keys around the sword shoulder: the chamber (where the blade is cocked), the
// strike (the arm out, the blade through the target's line) and the end (where it stops, on the other
// side). The wind-up goes from wherever the blade is to the chamber, so a cut that follows another
// starts where that one ended: a cut from the right ends low on the left, which is where the cut from the
// left is cocked; that ends on the right, under the overhead's chamber. Between cuts, and when the fight is
// idle, the blade is in the middle guard: the hand in front of the belly, the tip toward the other's throat.
//
// The keys are in the body's frame (x to its right, y up, z ahead) from the sword shoulder, in arm lengths,
// for a right hand; a left hand mirrors x. applySwordForm puts the arm there (two-bone IK, the elbow down and
// out) and turns the hand so the blade points along the key and its edge leads the cut.
//
// Credit: original. The guard and the cut lines follow the common names of the longsword's and the
// one-handed sword's basic guards and cuts (middle guard; the forehand diagonal, the reverse cut, the
// vertical cut and the thrust); no source's numbers are copied.
#include "kke/AnimRig.h"
#include "kke/Combat.h"
#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <vector>

namespace kke {

// One moment of the form: where the hand is (from the shoulder, in arm lengths, the body's frame), which way the
// blade points (its tip) and which way its edge faces (the way it cuts).
struct SwordKey {
    glm::vec3 hand{0.0f, -0.6f, 0.4f};
    glm::vec3 tip{0.0f, 0.5f, 0.85f};
    glm::vec3 edge{0.0f, -1.0f, 0.0f};
};

// The form's keys: the middle guard, and a cut's chamber, strike and end.
SwordKey swordGuard();
// The three keys of the cut that comes `from` that side (Any = the guard's own thrust).
void swordCut(SwingFrom from, SwordKey out[3]);
// Between two keys: the hand on an arc about the shoulder (its way turned, its reach eased), the tip and the
// edge turned. `t` 0..1.
SwordKey mixSwordKeys(const SwordKey& a, const SwordKey& b, float t);

// Where the form is: a cut's phases (from the combat's wind-up, strike and recovery times) or the guard.
class SwordForm {
public:
    // A cut begins now, from wherever the blade is: wind-up to the chamber over `windup` seconds, to the strike
    // over `active`, to the end over the first third of `recovery`, then back to the guard over the rest.
    void start(SwingFrom from, float windup, float active, float recovery);
    // Back to the guard from where it is (a block, a stagger, a cancelled swing), over `seconds`.
    void toGuard(float seconds = 0.25f);
    void update(float dt);                       // moves the form on by dt seconds
    const SwordKey& now() const { return m_now; } // the key this frame
    bool cutting() const { return m_cutting; }    // in a cut (not settling to or holding the guard)

private:
    SwordKey m_now = swordGuard(), m_from = swordGuard();
    SwordKey m_keys[3];
    float m_windup = 0.0f, m_active = 0.0f, m_recovery = 0.0f, m_t = 0.0f, m_back = 0.0f;
    bool m_cutting = false;
};

// Puts the sword arm in `key` on model-space bones (ModelModule's pose modifier): `chain` the arm (upper arm,
// forearm, hand), `alongInHand` and `edgeInHand` the blade's length and its edge in the hand bone's frame,
// `left` a left-handed form (x mirrored), `weight` 0..1 how much of the clip's arm it takes over.
void applySwordForm(const ModelData& rig, std::vector<glm::mat4>& bones, const TwoBoneChain& chain, const SwordKey& key,
                    const glm::vec3& alongInHand, const glm::vec3& edgeInHand, bool left, float weight);

} // namespace kke
