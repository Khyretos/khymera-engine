// The sword form (khy/SwordForm.h): a one-handed sword's middle guard and cuts as hand paths about the
// shoulder, each cut starting where the blade is. Credit: original (see the header).
#include "khy/SwordForm.h"

#include "khy/ProceduralAnim.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace khy {
namespace {

glm::vec3 unit(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

// The blade's frame: z along the tip, y the edge square to it, x across.
glm::quat bladeFrame(const glm::vec3& tip, const glm::vec3& edge) {
    const glm::vec3 z = unit(tip, glm::vec3(0, 0, 1));
    glm::vec3 y = edge - z * glm::dot(edge, z);
    y = unit(y, std::abs(z.y) < 0.9f ? unit(glm::vec3(0, 1, 0) - z * z.y, glm::vec3(1, 0, 0)) : glm::vec3(1, 0, 0));
    const glm::vec3 x = glm::cross(y, z);
    return glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
}

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) r[k] = unit(r[k], glm::vec3(k == 0, k == 1, k == 2));
    return glm::normalize(glm::quat_cast(r));
}

// The shortest turn taking the way `a` onto the way `b` (both unit).
glm::quat turnBetween(const glm::vec3& a, const glm::vec3& b) {
    const float c = std::clamp(glm::dot(a, b), -1.0f, 1.0f);
    if (c > 0.99999f) return glm::quat(1, 0, 0, 0);
    glm::vec3 axis = glm::cross(a, b);
    if (glm::length(axis) < 1e-6f) axis = std::abs(a.x) < 0.9f ? glm::cross(a, glm::vec3(1, 0, 0)) : glm::cross(a, glm::vec3(0, 1, 0));
    return glm::angleAxis(std::acos(c), glm::normalize(axis));
}

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

SwordKey key(glm::vec3 hand, glm::vec3 tip, glm::vec3 edge) { return SwordKey{ hand, glm::normalize(tip), glm::normalize(edge) }; }

} // namespace

SwordKey swordGuard() {
    // The middle guard: the hand in front of the belly a little right of the middle (the shoulder is about a
    // third of an arm right of it), the blade up and ahead toward the other's throat, the edge down.
    return key({ -0.30f, -0.62f, 0.50f }, { -0.05f, 0.45f, 0.89f }, { 0.0f, -1.0f, 0.2f });
}

void swordCut(SwingFrom from, SwordKey out[3]) {
    switch (from) {
    case SwingFrom::Right:
        // The forehand diagonal: cocked by the right shoulder (the tip up and back), the arm out through the middle,
        // stopping low on the left (where the cut from the left is cocked).
        out[0] = key({ 0.10f, 0.15f, -0.05f }, { 0.35f, 0.55f, -0.75f }, { -0.4f, -0.4f, 0.8f });
        out[1] = key({ -0.35f, -0.25f, 0.80f }, { -0.45f, -0.35f, 0.82f }, { -0.75f, -0.6f, -0.2f });
        out[2] = key({ -0.65f, -0.65f, 0.30f }, { -0.70f, -0.55f, -0.45f }, { -0.3f, -0.8f, -0.5f });
        return;
    case SwingFrom::Left:
        // The cut from the left (a right hand's reverse cut), level: from beside the left hip across to the right,
        // stopping out on the right (under the overhead's chamber).
        out[0] = key({ -0.70f, -0.35f, 0.15f }, { -0.55f, 0.30f, -0.78f }, { 0.6f, 0.0f, 0.8f });
        out[1] = key({ -0.15f, -0.30f, 0.85f }, { 0.45f, -0.05f, 0.89f }, { 0.9f, 0.0f, -0.4f });
        out[2] = key({ 0.35f, -0.30f, 0.45f }, { 0.80f, 0.15f, -0.55f }, { 0.4f, 0.0f, -0.9f });
        return;
    case SwingFrom::Top:
        // The vertical cut: cocked over the head (the tip down the back), the arm out and down the middle.
        out[0] = key({ -0.25f, 0.45f, 0.10f }, { 0.0f, 0.55f, -0.83f }, { 0.0f, 0.5f, 0.85f });
        out[1] = key({ -0.30f, -0.20f, 0.85f }, { -0.10f, -0.15f, 0.98f }, { 0.0f, -1.0f, 0.1f });
        out[2] = key({ -0.30f, -0.70f, 0.45f }, { -0.10f, -0.80f, 0.55f }, { 0.0f, -0.5f, -0.8f });
        return;
    case SwingFrom::Thrust:
    case SwingFrom::Any:
        // The thrust: drawn back a little from the guard, then the arm straight out along the blade.
        out[0] = key({ -0.20f, -0.55f, 0.20f }, { -0.10f, 0.10f, 0.99f }, { 0.0f, -1.0f, 0.0f });
        out[1] = key({ -0.30f, -0.35f, 0.92f }, { -0.08f, 0.0f, 1.0f }, { 0.0f, -1.0f, 0.0f });
        out[2] = key({ -0.28f, -0.45f, 0.70f }, { -0.08f, 0.05f, 1.0f }, { 0.0f, -1.0f, 0.0f });
        return;
    }
}

SwordKey mixSwordKeys(const SwordKey& a, const SwordKey& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    SwordKey k;
    // The hand on an arc about the shoulder: its way turned, its reach eased (a straight line between two keys
    // either side of the body would go through it).
    const float la = glm::length(a.hand), lb = glm::length(b.hand);
    const glm::vec3 da = unit(a.hand, glm::vec3(0, 0, 1)), db = unit(b.hand, glm::vec3(0, 0, 1));
    const float dp = std::clamp(glm::dot(da, db), -1.0f, 1.0f);
    glm::vec3 dir;
    if (dp > 0.9995f) {
        dir = unit(glm::mix(da, db, t), da);
    } else {
        glm::vec3 axis = glm::cross(da, db);
        if (glm::length(axis) < 1e-5f) axis = glm::vec3(0, 1, 0); // opposite: round the front of the body
        dir = glm::angleAxis(std::acos(dp) * t, glm::normalize(axis)) * da;
    }
    k.hand = dir * glm::mix(la, lb, t);
    const glm::quat q = glm::slerp(bladeFrame(a.tip, a.edge), bladeFrame(b.tip, b.edge), t);
    k.tip = q * glm::vec3(0, 0, 1);
    k.edge = q * glm::vec3(0, 1, 0);
    return k;
}

void SwordForm::start(SwingFrom from, float windup, float active, float recovery) {
    m_from = m_now;
    swordCut(from, m_keys);
    m_windup = std::max(windup, 1e-3f);
    m_active = std::max(active, 1e-3f);
    m_recovery = std::max(recovery, 1e-3f);
    m_t = 0.0f;
    m_cutting = true;
}

void SwordForm::toGuard(float seconds) {
    m_from = m_now;
    m_back = std::max(seconds, 1e-3f);
    m_t = 0.0f;
    m_cutting = false;
}

void SwordForm::update(float dt) {
    m_t += std::max(dt, 0.0f);
    if (!m_cutting) {
        m_now = m_back > 0.0f ? mixSwordKeys(m_from, swordGuard(), smooth(m_t / m_back)) : swordGuard();
        return;
    }
    const float w = m_windup, a = m_active, follow = m_recovery / 3.0f, back = m_recovery - follow;
    float t = m_t;
    if (t < w) {
        m_now = mixSwordKeys(m_from, m_keys[0], smooth(t / w));
        return;
    }
    t -= w;
    if (t < a) {
        const float u = t / a;
        m_now = mixSwordKeys(m_keys[0], m_keys[1], u * u); // gathering speed into the strike
        return;
    }
    t -= a;
    if (t < follow) {
        const float u = t / follow;
        m_now = mixSwordKeys(m_keys[1], m_keys[2], 1.0f - (1.0f - u) * (1.0f - u)); // the follow-through slowing
        return;
    }
    t -= follow;
    if (t < back) {
        m_now = mixSwordKeys(m_keys[2], swordGuard(), smooth(t / back));
        return;
    }
    m_now = swordGuard();
    m_cutting = false;
    m_back = 0.0f;
}

void applySwordForm(const ModelData& rig, std::vector<glm::mat4>& bones, const TwoBoneChain& chain, const SwordKey& k,
                    const glm::vec3& alongInHand, const glm::vec3& edgeInHand, bool left, float weight) {
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (!chain.valid() || weight <= 0.0f || bones.size() != rig.bones.size()) return;
    const size_t up = static_cast<size_t>(chain.upper), lo = static_cast<size_t>(chain.lower), hand = static_cast<size_t>(chain.end);
    if (std::max({ up, lo, hand }) >= bones.size()) return;
    // The body's frame: ahead the way the model faces (level), up, and its right.
    const glm::vec3 F = unit(modelForward(rig) * glm::vec3(1, 0, 1), glm::vec3(0, 0, 1)), U(0, 1, 0);
    const glm::vec3 R = glm::cross(F, U);
    const float side = left ? -1.0f : 1.0f;
    auto toModel = [&](const glm::vec3& v) { return R * (v.x * side) + U * v.y + F * v.z; };
    const glm::vec3 S(bones[up][3]);
    const float L = glm::length(glm::vec3(bones[lo][3]) - S) + glm::length(glm::vec3(bones[hand][3]) - glm::vec3(bones[lo][3]));
    if (L < 1e-3f) return;
    // The elbow where the pole says, by the law of cosines (exact, whatever plane the clip's elbow bent in), then
    // the upper arm turned onto it and the forearm onto the target.
    const glm::vec3 target = glm::mix(glm::vec3(bones[hand][3]), S + toModel(k.hand) * L, weight);
    const float lu = glm::length(glm::vec3(bones[lo][3]) - S), lf = glm::length(glm::vec3(bones[hand][3]) - glm::vec3(bones[lo][3]));
    glm::vec3 d = target - S;
    const float dist = std::clamp(glm::length(d), std::abs(lu - lf) + 1e-3f, lu + lf - 1e-3f);
    d = unit(d, F);
    const float along = (lu * lu - lf * lf + dist * dist) / (2.0f * dist);
    const float out = std::sqrt(std::max(0.0f, lu * lu - along * along));
    glm::vec3 bend = toModel(glm::vec3(0.45f, -0.85f, -0.1f)); // the elbow down and out, a little back
    bend -= d * glm::dot(bend, d);
    bend = unit(bend, -U);
    const glm::vec3 elbow = S + d * along + bend * out, wrist = S + d * dist;
    Pose pose = poseFromModel(rig, bones);
    auto turnBone = [&](size_t b, const glm::vec3& from, const glm::vec3& to) {
        const glm::quat q = turnBetween(unit(from, F), unit(to, F));
        const int parentBone = rig.bones[b].parent;
        const glm::quat parentRot = parentBone >= 0 ? rotationOf(bones[static_cast<size_t>(parentBone)]) : glm::quat(1, 0, 0, 0);
        pose[b].r = glm::normalize(glm::inverse(parentRot) * q * rotationOf(bones[b]));
        bones = poseToModel(rig, pose);
    };
    turnBone(up, glm::vec3(bones[lo][3]) - S, elbow - S);
    turnBone(lo, glm::vec3(bones[hand][3]) - glm::vec3(bones[lo][3]), wrist - glm::vec3(bones[lo][3]));
    // The hand turned so the blade points along the key's tip, its edge leading.
    const glm::quat want = bladeFrame(toModel(k.tip), toModel(k.edge)) * glm::inverse(bladeFrame(alongInHand, edgeInHand));
    const glm::quat have = rotationOf(bones[hand]);
    const glm::quat turned = glm::slerp(have, glm::normalize(want), weight);
    const glm::quat parent = rotationOf(bones[lo]);
    pose[hand].r = glm::normalize(glm::inverse(parent) * turned);
    bones = poseToModel(rig, pose);
}

} // namespace khy
