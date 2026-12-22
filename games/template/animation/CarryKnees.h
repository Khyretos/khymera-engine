#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace starter {

// G409 (CB carry walk, n108: the knee went up to 141 mm into the crate held 0.14 m in front of the body, whatever the
// crate's height): a leg in the air with its knee in a carried piece is turned back at the hip, about the body's right,
// until the knee and the lower part of the thigh are out of the piece. The knee lifts less and the foot comes down a
// little shorter, so the stride is shorter while carrying, as a person's is.

// How deep (m) a point is inside a box `half` m each way round the middle of `box` (world, its axes the box's), the box
// grown `margin` all round; 0 or less: outside.
inline float carryKneeDepth(const glm::mat4& box, const glm::vec3& half, const glm::vec3& point, float margin) {
    const glm::vec3 p = glm::vec3(glm::inverse(box) * glm::vec4(point, 1.0f));
    const glm::vec3 in = half + glm::vec3(margin) - glm::abs(p);
    return std::min({ in.x, in.y, in.z });
}

// Whether the thigh from `hip` to `knee` has its knee, or a point 60 or 80 percent of the way down, in the box.
inline bool carryThighIn(const glm::mat4& box, const glm::vec3& half, const glm::vec3& hip, const glm::vec3& knee, float margin) {
    for (float along : { 0.6f, 0.8f, 1.0f })
        if (carryKneeDepth(box, half, hip + (knee - hip) * along, margin) > 0.0f) return true;
    return false;
}

// Degrees to turn the thigh back about `back` (a world axis through the hip; a + turn takes a knee ahead of the hip
// back and down: up x facing) so it is out of the box: 0 when it is already out, `most` when even that leaves it in.
inline float carryKneeTurn(const glm::mat4& box, const glm::vec3& half, const glm::vec3& hip, const glm::vec3& knee,
                           const glm::vec3& back, float margin, float most) {
    if (most <= 0.0f || !carryThighIn(box, half, hip, knee, margin)) return 0.0f;
    const glm::vec3 axis = glm::normalize(back);
    const auto inAt = [&](float degrees) {
        const glm::vec3 k = hip + glm::angleAxis(glm::radians(degrees), axis) * (knee - hip);
        return carryThighIn(box, half, hip, k, margin);
    };
    // The first whole degree out, then halved down to a tenth of one.
    float out = -1.0f;
    for (int dStep = 0; 1.0f + float(dStep) <= most + 1e-3f; ++dStep) {
        const float d = 1.0f + float(dStep);
        if (!inAt(d)) {
            out = d;
            break;
        }
    }
    if (out < 0.0f) return most;
    float in = out - 1.0f;
    while (out - in > 0.1f) {
        const float mid = 0.5f * (in + out);
        if (inAt(mid)) in = mid;
        else out = mid;
    }
    return out;
}

// This frame's turn from last frame's `was` and what the knee needs now: all of it at once while the knee comes into
// the piece (the need grows as the knee swings in, so it is smooth), easing out over `halfLife` s as it leaves.
inline float carryKneeEase(float was, float need, float dt, float halfLife) {
    const float decayed = halfLife > 0.0f && dt > 0.0f ? was * std::exp2(-dt / halfLife) : 0.0f;
    return std::max(need, decayed);
}

} // namespace starter
