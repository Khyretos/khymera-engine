// khy/CrowdShapes.h. Measured first in a Jolt bench (research/contact-theory.md sections 30 and 37); the rule is ours.
#include "khy/CrowdShapes.h"

#include <algorithm>
#include <cstdint>

namespace khy {

bool StandShape::wantWraps(const glm::vec3& feet, const glm::vec3& velocity, bool asksToMove) {
    const float across = glm::length(glm::vec2(velocity.x, velocity.z));
    if (!m_standing) {
        if (!asksToMove && across < m_settings.standSpeed) {
            m_standing = true;
            m_spot = feet;
        }
    } else {
        const glm::vec2 off(feet.x - m_spot.x, feet.z - m_spot.z);
        if (asksToMove || glm::length(off) > m_settings.leaveDistance) m_standing = false;
    }
    return m_standing;
}

std::vector<std::vector<glm::vec3>> limbWraps(const ModelData& model, const std::vector<glm::mat4>& boneWorld, const glm::mat4& toLocal,
                                              size_t maxLimbs, size_t maxPoints) {
    std::vector<std::vector<glm::vec3>> out;
    const size_t bones = model.bones.size();
    if (bones == 0 || boneWorld.size() < bones || maxLimbs == 0) return out;
    std::vector<glm::mat4> skin(bones);
    for (size_t b = 0; b < bones; ++b) skin[b] = boneWorld[b] * model.bones[b].inverseBind;
    // Each skinned vertex to the bone that moves it most.
    std::vector<std::vector<glm::vec3>> of(bones);
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        for (const ModelVertex& v : mesh.vertices) {
            int most = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[most]) most = k;
            const uint32_t b = v.joints[most];
            if (b >= bones || v.weights[most] <= 0.0f) continue;
            glm::vec3 p, n;
            skinVertex(v, skin, p, n);
            of[b].push_back(glm::vec3(toLocal * glm::vec4(p, 1.0f)));
        }
    }
    // Join the smallest group to its parent's (children before parents: a finger joins the hand, the hand the forearm)
    // until at most maxLimbs groups with points are left.
    std::vector<int> owner(bones);
    for (size_t b = 0; b < bones; ++b) owner[b] = static_cast<int>(b);
    const auto root = [&](int b) {
        while (owner[static_cast<size_t>(b)] != b) b = owner[static_cast<size_t>(b)];
        return b;
    };
    for (;;) {
        size_t groups = 0, smallest = 0;
        int pick = -1;
        for (size_t b = 0; b < bones; ++b) {
            if (owner[b] != static_cast<int>(b) || of[b].empty()) continue;
            ++groups;
            if (model.bones[b].parent >= 0 && (pick < 0 || of[b].size() < smallest)) {
                pick = static_cast<int>(b);
                smallest = of[b].size();
            }
        }
        if (groups <= maxLimbs || pick < 0) break;
        const int into = root(model.bones[static_cast<size_t>(pick)].parent);
        std::vector<glm::vec3>& to = of[static_cast<size_t>(into)];
        to.insert(to.end(), of[static_cast<size_t>(pick)].begin(), of[static_cast<size_t>(pick)].end());
        of[static_cast<size_t>(pick)].clear();
        owner[static_cast<size_t>(pick)] = into;
    }
    for (size_t b = 0; b < bones; ++b) {
        if (owner[b] != static_cast<int>(b) || of[b].size() < 4) continue;
        const std::vector<glm::vec3>& all = of[b];
        std::vector<glm::vec3> wrap;
        if (all.size() <= maxPoints) {
            wrap = all;
        } else { // the extremes along each axis kept, then evenly picked
            wrap.reserve(maxPoints);
            for (int a = 0; a < 3; ++a) {
                const auto [lo, hi] = std::minmax_element(all.begin(), all.end(), [a](const glm::vec3& x, const glm::vec3& y) { return x[a] < y[a]; });
                wrap.push_back(*lo);
                wrap.push_back(*hi);
            }
            const size_t rest = maxPoints > wrap.size() ? maxPoints - wrap.size() : 0;
            for (size_t i = 0; i < rest; ++i) wrap.push_back(all[i * all.size() / std::max<size_t>(rest, 1)]);
        }
        out.push_back(std::move(wrap));
    }
    return out;
}

} // namespace khy
