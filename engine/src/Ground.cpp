#include "khy/Ground.h"

#include <algorithm>
#include <cmath>

namespace khy {

float groundGap(float viewDistance, float nearPlane) {
    const float d = std::max(0.0f, viewDistance);
    const float n = std::max(1e-4f, nearPlane);
    constexpr float kDepthStep = 5.9604645e-8f; // 2^-24: a float's step just below 1
    constexpr float kSteps = 8.0f;
    return std::max(kGroundGap, kSteps * kDepthStep * d * d / n);
}

} // namespace khy
