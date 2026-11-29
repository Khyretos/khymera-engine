// Held items (bug 218-34). Kees (2026-11-23): "you don't sway the arm that is holding that
// [a lantern, a hammer, a crate] ... like a gimbal", "a two-handed sword ... I shift my weight".
//
//  - steadyArms: a hand that holds something (CharacterIk::holdSteady) keeps the clip's hand
//    only on average, from the chest (its place, the model's turn). Two passes of exponential smoothing take the walk's
//    swing (about one a second) out; a heavier item is smoothed longer (Settings::Steady). The
//    hand's turn is smoothed the same way, so the item stays level like on a gimbal. A light item
//    keeps a little of the swing (lightKeep), a heavy one none.
//  - steadyShift: the pelvis moves against the held weight so the body's centre of mass stays
//    over the feet: the items' mass times how far the hands are from the pelvis, over the body's
//    and the items' mass (the lever rule), at most shiftMax, eased.
//
// Credit: original (two-pass exponential smoothing, the lever rule for the weight shift).
//
// Settings and their defaults: CharacterIk::Settings::Steady (kke/CharacterIk.h), and README.md here.
#include "kke/CharacterIk.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace kke {
namespace {

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) {
        const float len = glm::length(r[k]);
        if (len > 1e-8f) r[k] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

float fade(float dt, float rate) { return dt > 0.0f ? 1.0f - std::exp(-rate * dt) : 1.0f; }

// The share a half-life of `h` seconds moves in `dt`.
float halfLifeStep(float dt, float h) { return h > 0.0f && dt > 0.0f ? 1.0f - std::exp(-0.69314718f * dt / h) : 1.0f; }

} // namespace

void CharacterIk::steadyShift(const ModelData& rig, Pose& pose, float dt) {
    const Settings::Steady& s = m_s.steady;
    if (m_pelvis < 0) return;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 pelvis = positionOf(world[static_cast<size_t>(m_pelvis)]);
    // Moment of the held mass about the pelvis, over the ground (x, z).
    glm::vec3 moment(0.0f);
    float mass = 0.0f;
    for (int i = 0; i < 2; ++i) {
        if (!s.on || m_steady[i].kg <= 0.0f || !m_arm[i].valid()) continue;
        const glm::vec3 hand = positionOf(world[static_cast<size_t>(m_arm[i].chain.end)]);
        moment += m_steady[i].kg * glm::vec3(hand.x - pelvis.x, 0.0f, hand.z - pelvis.z);
        mass += m_steady[i].kg;
    }
    glm::vec3 want(0.0f);
    if (mass > 0.0f) {
        want = -moment / (std::max(1.0f, s.bodyKg) + mass);
        const float len = glm::length(want);
        if (len > s.shiftMax) want *= s.shiftMax / len;
    }
    m_steadyShift += (want - m_steadyShift) * halfLifeStep(dt, s.shiftHalfLife);
    if (glm::length(m_steadyShift) < 1e-5f) return;
    const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
    const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
    pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pelvis + m_steadyShift, 1.0f));
}

void CharacterIk::steadyArms(const ModelData& rig, Pose& pose, float dt) {
    const Settings::Steady& s = m_s.steady;
    const int chest = m_spine[2] >= 0 ? m_spine[2] : m_spine[1] >= 0 ? m_spine[1] : m_pelvis;
    if (chest < 0) return;
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    for (int i = 0; i < 2; ++i) {
        SteadyHand& h = m_steady[i];
        const float turning = s.turnFull > s.turnFrom ? std::clamp((m_turnRate - s.turnFrom) / (s.turnFull - s.turnFrom), 0.0f, 1.0f) : 0.0f;
        const bool free = s.on && m_arm[i].valid() && !m_hand[i].set && m_handW[i] <= 0.0f;
        const bool holding = free && h.kg >= 0.0f;
        if (holding) h.heldKg = h.kg;
        else if (free && turning > 0.0f) h.heldKg = 0.0f; // (steadied for the turn: weightless)
        const float want = holding ? 1.0f : free ? turning : 0.0f;
        h.w += (want - h.w) * fade(dt, s.blendIn);
        if (want <= 0.0f && h.w < 1e-3f) {
            h.w = 0.0f;
            h.have = false;
            continue;
        }
        if (!m_arm[i].valid()) continue;
        // The clip's hand from the chest, in the model's frame: the chest's place, not its turn
        // (the shoulders twist back and forth with the walk; a hand held in their frame swung 16 cm).
        const glm::mat4 chestModel = glm::translate(glm::mat4(1.0f), positionOf(world[static_cast<size_t>(chest)]));
        const glm::mat4 local = glm::inverse(chestModel) * world[static_cast<size_t>(m_arm[i].chain.end)];
        const glm::vec3 p = positionOf(local);
        const glm::quat q = rotationOf(local);
        if (!h.have) {
            h.pos[0] = h.pos[1] = p;
            h.rot[0] = h.rot[1] = q;
            h.have = true;
        }
        const float heavy = std::clamp(h.heldKg / std::max(0.1f, s.heavyKg), 0.0f, 1.0f);
        const float a = halfLifeStep(dt, s.halfLife + (s.heavyHalfLife - s.halfLife) * heavy);
        h.pos[0] += (p - h.pos[0]) * a;
        h.pos[1] += (h.pos[0] - h.pos[1]) * a;
        h.rot[0] = glm::normalize(glm::slerp(h.rot[0], q, a));
        h.rot[1] = glm::normalize(glm::slerp(h.rot[1], h.rot[0], a));
        const float keep = std::clamp(s.lightKeep, 0.0f, 1.0f) * (1.0f - heavy);
        const glm::vec3 target = h.pos[1] + (p - h.pos[1]) * keep;
        const glm::quat turn = glm::normalize(glm::slerp(h.rot[1], q, keep));
        ArmGoal goal;
        goal.hand = glm::vec3(chestModel * glm::vec4(target, 1.0f));
        goal.handRotation = glm::normalize(rotationOf(chestModel) * turn);
        goal.weight = h.w;
        if (m_body.valid()) solveHumanArm(rig, pose, m_arm[i], goal, m_body, m_s.avoid, &m_avoid[i], m_s.arm);
        else solveHumanArm(rig, pose, m_arm[i], goal, m_s.arm);
        world = poseToModel(rig, pose);
    }
}

} // namespace kke
