// No foot through the floor (task 46d-e): see kke/FootFloor.h.
#include "kke/FootFloor.h"

#include "kke/AnimRig.h"
#include "kke/ModelAsset.h"

#include <algorithm>

namespace kke {

namespace {

int findCanonical(const ModelData& model, const char* canonical) {
    for (size_t b = 0; b < model.bones.size(); ++b)
        if (canonicalBoneName(model.bones[b].name) == canonical) return int(b);
    return -1;
}

} // namespace

FootFloor::FootFloor(const ModelData& model) {
    m_hips = findCanonical(model, "pelvis");
    m_bones = { findCanonical(model, "foot_l"), findCanonical(model, "foot_r"), findCanonical(model, "ball_l"), findCanonical(model, "ball_r") };
    if (!usable()) return;
    // The chain: every bone on the way from a root to a foot (the hips' parents included), parents first.
    std::vector<char> in(model.bones.size(), 0);
    for (int b : { m_hips, m_bones[0], m_bones[1], m_bones[2], m_bones[3] })
        for (int at = b; at >= 0 && size_t(at) < in.size() && !in[size_t(at)]; at = model.bones[size_t(at)].parent) in[size_t(at)] = 1;
    for (size_t b = 0; b < in.size(); ++b)
        if (in[b]) m_chain.push_back(int(b));
    std::vector<glm::mat4> world(model.bones.size());
    // The floors: the lowest a clip puts each point. A clip whose feet go far lower than most clips'
    // (more than kOffFloor under the median of the clips' lowest: swimming, hanging, falling) isn't standing on the
    // floor; it is left out, and while it plays the floor isn't kept (offFloor).
    std::vector<glm::mat4> locals(model.bones.size());
    auto lowest = [&](std::array<float, 4>& low) {
        for (int b : m_chain) {
            const int p = model.bones[size_t(b)].parent;
            world[size_t(b)] = p >= 0 ? world[size_t(p)] * locals[size_t(b)] : locals[size_t(b)];
        }
        for (size_t k = 0; k < 4; ++k)
            if (m_bones[k] >= 0) low[k] = std::min(low[k], world[size_t(m_bones[k])][3].y);
    };
    for (size_t b = 0; b < model.bones.size(); ++b) locals[b] = model.bones[b].localRest;
    std::array<float, 4> rest{ 1e9f, 1e9f, 1e9f, 1e9f };
    lowest(rest);
    std::vector<std::array<float, 4>> clips(model.animations.size(), std::array<float, 4>{ 1e9f, 1e9f, 1e9f, 1e9f });
    for (size_t c = 0; c < model.animations.size(); ++c)
        for (const std::vector<glm::mat4>& frame : model.animations[c].frames) {
            for (int b : m_chain) locals[size_t(b)] = size_t(b) < frame.size() ? frame[size_t(b)] : model.bones[size_t(b)].localRest;
            lowest(clips[c]);
        }
    m_offFloor.assign(model.animations.size(), 0);
    for (size_t k = 0; k < 4; ++k) {
        std::vector<float> lows;
        for (const auto& c : clips)
            if (c[k] < 1e8f) lows.push_back(c[k]);
        if (lows.empty()) continue;
        std::nth_element(lows.begin(), lows.begin() + std::ptrdiff_t(lows.size() / 2), lows.end());
        const float median = lows[lows.size() / 2];
        for (size_t c = 0; c < clips.size(); ++c)
            if (clips[c][k] < median - kOffFloor) m_offFloor[c] = 1;
    }
    // From the clips that stand; the rest (bind) pose only when there are none (an FBX bind pose may not stand).
    // The ankle: the lowest any of them goes (a body lying on its side has its ankle lower than standing, and must not
    // float). The ball: where most clips put it on the ground (the median of their lowest, less 5 mm), since the sole
    // is under it by that much in every pose; a clip whose own toes go lower than that is held up too, as it clips.
    m_floor = { 1e9f, 1e9f, 1e9f, 1e9f };
    for (size_t k = 0; k < 4; ++k) {
        std::vector<float> lows;
        for (size_t c = 0; c < clips.size(); ++c)
            if (!m_offFloor[c] && clips[c][k] < 1e8f) lows.push_back(clips[c][k]);
        if (lows.empty()) {
            m_floor[k] = rest[k];
        } else if (k < 2) {
            m_floor[k] = *std::min_element(lows.begin(), lows.end());
        } else {
            std::nth_element(lows.begin(), lows.begin() + std::ptrdiff_t(lows.size() / 2), lows.end());
            m_floor[k] = lows[lows.size() / 2] - 0.005f;
        }
    }
    for (size_t k = 0; k < 4; ++k)
        if (m_bones[k] < 0) m_floor[k] = 0.0f;
}

float FootFloor::lift(const ModelData& model, std::vector<glm::mat4>& locals) const {
    if (!usable() || locals.size() < model.bones.size()) return 0.0f;
    thread_local std::vector<glm::mat4> world;
    world.resize(model.bones.size());
    for (int b : m_chain) {
        const int p = model.bones[size_t(b)].parent;
        world[size_t(b)] = p >= 0 ? world[size_t(p)] * locals[size_t(b)] : locals[size_t(b)];
    }
    float lift = 0.0f;
    for (size_t k = 0; k < 4; ++k)
        if (m_bones[k] >= 0) lift = std::max(lift, m_floor[k] - world[size_t(m_bones[k])][3].y);
    if (lift <= 1e-4f) return 0.0f;
    // Up in model space, said in the hips' parent's space (an FBX armature is often scaled and turned).
    const int parent = model.bones[size_t(m_hips)].parent;
    const glm::vec3 up = parent >= 0 ? glm::inverse(glm::mat3(world[size_t(parent)])) * glm::vec3(0.0f, lift, 0.0f) : glm::vec3(0.0f, lift, 0.0f);
    locals[size_t(m_hips)][3] += glm::vec4(up, 0.0f);
    return lift;
}

} // namespace kke
