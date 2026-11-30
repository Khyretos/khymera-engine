#include "khy/HoldInHand.h"

#include "khy/AnimRig.h"
#include "khy/Interactions.h"
#include "khy/ModelAsset.h"

#include <algorithm>

namespace khy {

void HoldInHand::set(const ModelData& rig, const interact::Entry* entry, int side) {
    std::vector<std::string> still = entry ? entry->stillBones : std::vector<std::string>{};
    std::map<std::string, glm::vec3> pose = entry ? entry->holdPose : std::map<std::string, glm::vec3>{};
    const bool same = still == m_still && pose == m_pose && side == m_side;
    m_still = std::move(still);
    m_pose = std::move(pose);
    m_side = side == 0 ? 0 : 1;
    m_upperArm = boneOfKey(rig, m_side == 0 ? "upperarm_l" : "upperarm_r");
    m_hand = boneOfKey(rig, m_side == 0 ? "hand_l" : "hand_r");
    m_pelvis = boneOfKey(rig, "pelvis");
    if (!same) {
        m_standing.clear();
        m_stillW = m_swing = m_swingVel = 0.0f;
    }
}

void HoldInHand::clear() {
    m_source = {};
    m_still.clear();
    m_pose.clear();
    m_standing.clear();
    m_stillW = m_swing = m_swingVel = 0.0f;
}

float HoldInHand::apply(const ModelData& rig, Pose& pose, float dt, bool moving, bool allowed,
                     const std::function<float(const Pose&)>& inBody) {
    if (m_source && (m_recheck -= dt) <= 0.0f) {
        m_recheck = 0.25f;
        set(rig, m_source(), m_side); // keeps the eased state when nothing changed
    }
    if (!active()) return 0.0f;
    if (!allowed || m_still.empty()) {
        m_stillW = 0.0f;
        m_swing = m_swingVel = 0.0f;
        if (allowed) turnBones(rig, pose, m_pose);
        return 0.0f;
    }
    // Eased in over a quarter second as it starts moving, out as it stops (round 6: letting go at once popped the hand).
    m_stillW = std::clamp(m_stillW + (moving ? dt : -dt) * 4.0f, 0.0f, 1.0f);
    if (!moving && m_stillW <= 0.0f) m_standing = pose;
    if (m_standing.size() != pose.size() || m_stillW <= 0.0f) {
        turnBones(rig, pose, m_pose); // standing: the hold's arm, posed as set for this thing
        return 0.0f;
    }
    const float w = m_stillW * m_stillW * (3.0f - 2.0f * m_stillW);
    holdBonesStill(rig, pose, m_standing, m_still, w);
    turnBones(rig, pose, m_pose);
    if (!inBody || m_pelvis < 0 || m_upperArm < 0 || m_hand < 0) return w;
    // Out as far as keeps the held thing out of the body (8 degrees at least, 40 at most): 4 degree steps up, then back
    // to the degree (round 7: a fixed swing left a hammer in the other calf; round 8: 4 degree steps ticked).
    const glm::vec3 centre(poseToModel(rig, pose)[static_cast<size_t>(m_pelvis)][3]);
    const glm::vec3 forward(0.0f, 0.0f, 1.0f);
    auto clear = [&](float degrees) {
        Pose trial = pose;
        swingArmOut(rig, trial, m_upperArm, m_hand, centre, forward, degrees * w);
        return inBody(trial) < 0.003f;
    };
    float need = 8.0f;
    while (need < 40.0f && !clear(need)) need += 4.0f;
    while (need > 8.0f && clear(need - 1.0f)) need -= 1.0f;
    m_swingTo = need;
    // A critically damped spring toward it: no overshoot, no corners (about a sixth of a second to settle).
    constexpr float kOmega = 12.0f;
    const float h = std::min(dt, 1.0f / 30.0f);
    m_swingVel += (kOmega * kOmega * (m_swingTo - m_swing) - 2.0f * kOmega * m_swingVel) * h;
    m_swing = std::clamp(m_swing + m_swingVel * h, 0.0f, 40.0f);
    swingArmOut(rig, pose, m_upperArm, m_hand, centre, forward, m_swing * w);
    return w;
}

} // namespace khy
