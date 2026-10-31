#include "kke/WindSway.h"

#include <algorithm>
#include <cmath>

namespace kke {

glm::vec3 windSwayOffset(const glm::vec3& localPos, const glm::mat4& model, float sway, const glm::vec4& wind) {
    if (sway <= 0.0f || wind.z <= 0.0f) return glm::vec3(0.0f);
    const float scaleY = glm::length(glm::vec3(model[1]));
    const float h = std::max(localPos.y * scaleY, 0.0f);
    const glm::vec3 base(model[3]);
    const float phase = base.x * 0.37f + base.z * 0.53f;
    const float t = wind.w;
    const float wave = 0.55f + 0.30f * std::sin(t * 1.9f + phase) + 0.15f * std::sin(t * 4.7f + phase * 2.3f);
    const float gust = 0.75f + 0.25f * std::sin(t * 0.37f + phase * 0.11f);
    const float bend = sway * wind.z * 0.05f * h * std::min(h, 1.0f) * wave * gust;
    return glm::vec3(wind.x, 0.0f, wind.y) * std::min(bend, 0.3f * h + 0.05f);
}

} // namespace kke
