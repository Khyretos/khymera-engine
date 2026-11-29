#include "PlayerFingers.h"

#include "khy/AnimRig.h"
#include "khy/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace starter {

namespace {

int boneIndex(const khy::ModelData& m, const char* canonical) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (khy::canonicalBoneName(m.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

// A finger off the top by more than this is "off the edge" (skin resting
// on it is 0, pressed a little is below 0); one in it deeper than this is "in it".
constexpr float kOffM = 0.005f;
constexpr float kInM = 0.003f;

khy::EdgeSolid toModel(const glm::mat4& toWorld, const glm::vec3& corner, const glm::vec3& out) {
    const glm::mat4 inv = glm::inverse(toWorld);
    khy::EdgeSolid e;
    e.corner = glm::vec3(inv * glm::vec4(corner, 1.0f));
    e.up = glm::normalize(glm::mat3(inv) * glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 o = glm::mat3(inv) * out;
    o -= e.up * glm::dot(o, e.up);
    e.out = glm::length(o) > 1e-6f ? glm::normalize(o) : glm::vec3(0.0f, 0.0f, 1.0f);
    return e;
}

} // namespace

void PlayerBody::handsOf(Fingers& f, const khy::ModelData& rig) {
    if (f.haveHands) return;
    f.hands[0] = khy::makeHandRig(rig, true);
    f.hands[1] = khy::makeHandRig(rig, false);
    f.haveHands = true;
}

PlayerBody::Fingers::Fingers() {
    if (const char* e = std::getenv("KHY_EDGE_FINGERS"); e && (e[0] == '0' || e[0] == '1') && e[1] == '\0') on = e[0] == '1';
}

void PlayerBody::noteEdge(int l, const glm::vec3& corner, const glm::vec3& out, float hold) {
    Fingers& f = *m_fingers;
    f.hold[l] = std::clamp(hold, 0.0f, 1.0f);
    f.corner[l] = corner;
    f.out[l] = out;
    f.haveEdge[l] = true;
}

// After the arm IK: each hand that holds the edge puts its fingers on it;
// a hand that lets go gets the clip's fingers back at the joints' speeds.
void PlayerBody::placeFingers(khy::Pose& pose, bool contact, float dt) {
    Fingers& f = *m_fingers;
    if (!contact) f.hold[0] = f.hold[1] = 0.0f;
    if (!f.on || !m_weight.fixes || !m_models) {
        f.hold[0] = f.hold[1] = 0.0f;
        f.haveDrawnHand[0] = f.haveDrawnHand[1] = false;
        return;
    }
    if (!f.haveEdge[0] && !f.haveEdge[1]) return;
    handsOf(f, m_rig);
    const glm::mat4 toWorld = m_models->transform(m_instance);
    std::vector<glm::mat4> world = khy::poseToModel(m_rig, pose);
    for (int l = 0; l < 2; ++l) {
        // The hand's turn as the arm IK drew it (within the wrist's range,
        // it may be less than gripEdge asked): next frame's knuckles use it,
        // and a new hold turns from it.
        if (const int hb = f.hands[l].hand; hb >= 0) {
            glm::mat3 r = glm::mat3(toWorld) * glm::mat3(world[static_cast<size_t>(hb)]);
            for (int c = 0; c < 3; ++c) r[c] = glm::normalize(r[c]);
            f.drawnHand[l] = glm::normalize(glm::quat_cast(r));
            f.haveDrawnHand[l] = true;
        }
        if (!f.haveEdge[l]) continue;
        const khy::EdgeSolid es = toModel(toWorld, f.corner[l], f.out[l]);
        f.placer.apply(m_rig, pose, f.hands[l], l, es, f.hold[l], dt, world);
    }
    // Read again by gripEdge next frame: a hand that holds sets it then.
    f.hold[0] = f.hold[1] = 0.0f;
}

// The drawn pose's fingers on the edge (stats; with KHY_EDGE_FINGERS=0 too).
void PlayerBody::measureFingers(const khy::Pose& drawn) {
    Fingers& f = *m_fingers;
    if (!m_models || drawn.empty()) return;
    handsOf(f, m_rig);
    const glm::mat4 toWorld = m_models->transform(m_instance);
    const std::vector<glm::mat4> world = khy::poseToModel(m_rig, drawn);
    for (int l = 0; l < 2; ++l) {
        if (!f.haveEdge[l] || !m_gripHave[l] || m_moveW[l] > 0.5f) continue;
        const khy::EdgeFingers::Contact c = khy::EdgeFingers::measure(f.hands[l], toModel(toWorld, f.corner[l], f.out[l]), world);
        FingerStats& s = f.stats;
        ++s.frames;
        bool off = false, in = false;
        for (int k = 0; k < 5; ++k) {
            const float gap = c.gap[static_cast<size_t>(k)], inside = c.inside[static_cast<size_t>(k)];
            if (k < 4) {
                // The four fingers lie on the top; the thumb may hang free beside the palm.
                off = off || gap > kOffM;
                f.gapSumMm += double(std::max(0.0f, gap)) * 1000.0;
                ++f.gapCount;
                s.worstGapMm = std::max(s.worstGapMm, gap * 1000.0f);
            }
            in = in || inside > kInM;
            s.worstInsideMm = std::max(s.worstInsideMm, inside * 1000.0f);
        }
        s.offFrames += off ? 1u : 0u;
        s.insideFrames += in ? 1u : 0u;
        s.gapMeanMm = f.gapCount ? static_cast<float>(f.gapSumMm / double(f.gapCount)) : 0.0f;
    }
}

std::optional<glm::vec3> PlayerBody::knuckleOffset(int l, const glm::quat& handWorld) {
    Fingers& f = *m_fingers;
    if (!f.on || !m_weight.fixes) return std::nullopt;
    handsOf(f, m_rig);
    const khy::HandRig& h = f.hands[l];
    if (!h.valid() || h.finger[1][0] < 0) return std::nullopt;
    return (f.haveDrawnHand[l] && m_gripHave[l] ? f.drawnHand[l] : handWorld) * (h.fingers * h.knuckles);
}

glm::vec3 PlayerBody::knuckleOnLip(int l, const glm::vec3& corner, const glm::vec3& in) {
    const Fingers& f = *m_fingers;
    const khy::HandRig& h = f.hands[l];
    // The knuckle joint just in over the edge, the palm's skin on the
    // corner below it: up by the finger's radius and the knuckle's skin.
    return corner + in * kKnuckleIn + glm::vec3(0.0f, h.fingerRadius + f.knuckleUp, 0.0f);
}

void PlayerBody::handoffBegin(bool clipOwns, const std::vector<glm::mat4>& lastLocals) {
    Fingers& f = *m_fingers;
    const bool starts = clipOwns && !f.clipOwned;
    f.clipOwned = clipOwns;
    if (!clipOwns) {
        f.handoffT[0] = f.handoffT[1] = 1.0f;
        return;
    }
    if (!starts || !f.on || !m_weight.fixes || lastLocals.size() < m_rig.bones.size()) return;
    for (int l = 0; l < 2; ++l) {
        f.handoffT[l] = 1.0f;
        const int hb = boneIndex(m_rig, l == 0 ? "hand_l" : "hand_r");
        // Only a hand a layer moved (the arm IK still has weight on it).
        if (hb < 0 || m_ik.handWeight(static_cast<khy::CharacterIk::Side>(l)) < 0.01f) continue;
        glm::mat4 m(1.0f);
        std::vector<int> chain;
        for (int b = hb; b >= 0; b = m_rig.bones[static_cast<size_t>(b)].parent) chain.push_back(b);
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) m = m * lastLocals[static_cast<size_t>(*it)];
        f.handoffFrom[l] = glm::vec3(m[3]);
        f.handoffT[l] = 0.0f;
        f.haveGap[l] = false;
    }
}

glm::vec3 PlayerBody::handoffOffset(int l, const std::vector<glm::mat4>& model, const glm::mat4& toWorld) {
    Fingers& f = *m_fingers;
    if (f.handoffT[l] >= 1.0f || m_limb[l] < 0 || static_cast<size_t>(m_limb[l]) >= model.size()) return glm::vec3(0.0f);
    const glm::vec3 clip(model[static_cast<size_t>(m_limb[l])][3]);
    if (!f.haveGap[l]) {
        f.handoffGap[l] = f.handoffFrom[l] - clip;
        f.haveGap[l] = true;
    }
    f.handoffT[l] = std::min(1.0f, f.handoffT[l] + m_dt / kHandoffSeconds);
    const float t = f.handoffT[l], left = 1.0f - t * t * (3.0f - 2.0f * t);
    return glm::mat3(toWorld) * (f.handoffGap[l] * left);
}

PlayerBody::FingerStats PlayerBody::fingerStats() const { return m_fingers->stats; }

void PlayerBody::logFingerStats(const char* when) const {
    const FingerStats& s = m_fingers->stats;
    khy::log::get("Player")->info("fingers on the edge {}: {} hand frames holding, {} with a finger off it (> 5 mm), {} with one in it (> 3 mm); "
                                  "gap {:.1f} mm mean, {:.1f} mm worst; deepest {:.1f} mm ({})",
                                  when, s.frames, s.offFrames, s.insideFrames, s.gapMeanMm, s.worstGapMm, s.worstInsideMm,
                                  m_fingers->on && m_weight.fixes ? "placed" : "the clip's fingers");
}

} // namespace starter
