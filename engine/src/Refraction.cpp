// Credit: see shaders/translucent.glsl.
#include "khy/Refraction.h"

#include <algorithm>
#include <cmath>

namespace khy {

RefractionSample refractedSample(const glm::mat4& viewProj, const glm::vec3& cameraPos, const glm::vec3& worldPos, const glm::vec3& normal,
                                 float ior, const std::function<float(const glm::vec2&)>& behindDistance, float maxDepth) {
    auto uvOf = [&](const glm::vec3& p) {
        const glm::vec4 c = viewProj * glm::vec4(p, 1.0f);
        return glm::vec2(c) / c.w * 0.5f + 0.5f;
    };
    RefractionSample out;
    out.uv = uvOf(worldPos);
    const glm::vec3 toSurface = worldPos - cameraPos;
    const float glass = glm::length(toSurface);
    const glm::vec3 r = glm::refract(toSurface / glass, glm::normalize(normal), 1.0f / std::max(ior, 1.0f));
    if (glm::dot(r, r) < 1e-6f) return out; // total internal reflection
    // As far as what the straight-through pixel shows behind the glass (the sky: maxDepth).
    const float behind = behindDistance(out.uv);
    const float depth = behind > 0.0f ? std::clamp(behind - glass, 0.0f, maxDepth) : maxDepth;
    const glm::vec2 uv = uvOf(worldPos + r * depth);
    if (uv.x < 0.0f || uv.y < 0.0f || uv.x > 1.0f || uv.y > 1.0f) return out;
    const float there = behindDistance(uv);
    if (there > 0.0f && there < glass) return out; // in front of the glass: not seen through it
    out.uv = uv;
    out.bent = true;
    return out;
}

namespace {
float schlick(float NdotV) { // F0 = 0.04
    const float m = 1.0f - NdotV;
    return 0.04f + 0.96f * m * m * m * m * m;
}
glm::vec3 absorbed(const glm::vec3& tint, float density, float path) {
    const glm::vec3 t = glm::clamp(tint, glm::vec3(0.002f), glm::vec3(1.0f));
    const float e = std::max(density, 0.0f) * path;
    return { std::pow(t.x, e), std::pow(t.y, e), std::pow(t.z, e) };
}
} // namespace

glm::vec3 bodyTransmittance(const glm::vec3& tint, float density, float milkiness, float NdotV) {
    const float c = std::clamp(NdotV, 0.12f, 1.0f); // translucentNdotV
    return absorbed(tint, density, 1.0f / c) * (1.0f - schlick(c)) * (1.0f - 0.85f * std::clamp(milkiness, 0.0f, 1.0f));
}

glm::vec3 thinPaneTransmittance(const glm::vec3& tint, float density, float NdotV) {
    const float c = std::clamp(NdotV, 0.0f, 1.0f);
    const float cosInside = std::sqrt(std::max(1.0f - (1.0f - c * c) / 2.25f, 0.05f));
    const float F = schlick(c);
    return absorbed(tint, density, 1.0f / cosInside) * (1.0f - F) * (1.0f - F);
}

} // namespace khy
