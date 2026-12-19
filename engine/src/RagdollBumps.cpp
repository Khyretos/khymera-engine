// Bodies react to each other (khy/RagdollBumps.h, task 176).
#include "khy/RagdollBumps.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

// The closest point to `p` on the segment a..b.
glm::vec3 onSegment(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 1e-12f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return a + ab * t;
}

// The axis point a part's capsule is nearest `p` on (see distanceToPart).
glm::vec3 partAxisPoint(const glm::mat4& part, const glm::vec3& half, const glm::vec3& p) {
    const glm::vec3 c(part[3]);
    glm::vec3 y(part[1]);
    const float yl = glm::length(y);
    y = yl > 1e-6f ? y / yl : glm::vec3(0.0f, 1.0f, 0.0f);
    return c + y * std::clamp(glm::dot(p - c, y), -half.y, half.y);
}

} // namespace

float distanceToPart(const glm::mat4& part, const glm::vec3& half, const glm::vec3& p) {
    return std::max(0.0f, glm::length(p - partAxisPoint(part, half, p)) - std::max(half.x, half.z));
}

std::optional<RagdollBump> findBump(const BumpBody& mover, const BumpBody& struck, float dt, const BumpRules& rules) {
    if (!(dt > 0.0f)) return std::nullopt;
    std::optional<RagdollBump> best;
    const size_t n = std::min({ mover.parts.size(), mover.before.size(), mover.halfExtents.size() });
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 at(mover.parts[i][3]);
        const glm::vec3 v = (at - glm::vec3(mover.before[i][3])) / dt;
        if (glm::length(v) < rules.minSpeed) continue;
        const glm::vec3& h = mover.halfExtents[i];
        const float reach = std::max(h.x, h.z); // the part's own thickness
        // The struck body's nearest place: one of its parts, or its standing capsule.
        int struckPart = -1;
        glm::vec3 nearest(0.0f);
        float gap = 1e9f;
        glm::vec3 struckV(0.0f);
        const size_t m = std::min(struck.parts.size(), struck.halfExtents.size());
        if (m > 0) {
            for (size_t j = 0; j < m; ++j) {
                const float d = distanceToPart(struck.parts[j], struck.halfExtents[j], at);
                if (d < gap) {
                    gap = d;
                    struckPart = int(j);
                    nearest = partAxisPoint(struck.parts[j], struck.halfExtents[j], at);
                }
            }
            if (struckPart >= 0 && size_t(struckPart) < struck.before.size())
                struckV = (glm::vec3(struck.parts[size_t(struckPart)][3]) - glm::vec3(struck.before[size_t(struckPart)][3])) / dt;
        } else {
            const glm::vec3 top = struck.feet + glm::vec3(0.0f, std::max(struck.height - struck.radius, struck.radius), 0.0f);
            nearest = onSegment(at, struck.feet + glm::vec3(0.0f, struck.radius, 0.0f), top);
            gap = std::max(0.0f, glm::length(at - nearest) - struck.radius);
        }
        if (gap > reach) continue;
        // Closing in: the part's speed toward the struck body, less the struck part's own the same way.
        glm::vec3 toward = nearest - at;
        const float tl = glm::length(toward);
        toward = tl > 1e-5f ? toward / tl : glm::normalize(v);
        const float closing = glm::dot(v - struckV, toward);
        if (closing < rules.minSpeed) continue;
        if (best && closing <= best->closing) continue;
        RagdollBump b;
        b.closing = closing;
        // On the struck body's skin, on the way from the part to it.
        const float skin = struckPart >= 0 ? std::max(struck.halfExtents[size_t(struckPart)].x, struck.halfExtents[size_t(struckPart)].z) : struck.radius;
        b.point = at + toward * std::max(0.0f, tl - skin);
        const float speed = std::min(rules.most, closing * rules.share);
        b.push = glm::normalize(v) * speed;
        b.moverPart = int(i);
        b.struckPart = struckPart;
        best = b;
    }
    return best;
}

} // namespace khy
