// Credit: see khy/ShadowMap.h.
#include "khy/ShadowMap.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace khy {

namespace {

// The up hint for looking along a directional light. A degenerate up
// vector (dir parallel to world-up) would make glm::lookAt produce a
// NaN/garbage matrix: genuinely possible for a light aimed straight
// down, which the default key light (Application.h's Lighting) is close
// to. Falls back to world-forward then, same trick used for camera-look
// code elsewhere.
glm::vec3 lightUp(const glm::vec3& dir) {
    return std::abs(glm::dot(dir, glm::vec3(0.0f, 1.0f, 0.0f))) > 0.999f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
}

// The centre moved to whole shadow texels across the light (resolution 0
// = as is): expressed in the light's rotation-only frame, its
// across-the-light coordinates rounded, and mapped back. A region that
// follows the camera then slides in texel steps, so edges don't shimmer.
glm::vec3 snapToTexels(const glm::vec3& lightDirection, const glm::vec3& center, float radius, uint32_t resolution) {
    if (resolution == 0) return center;
    const glm::vec3 dir = glm::normalize(lightDirection);
    const float texel = 2.0f * radius / static_cast<float>(resolution);
    const glm::mat4 rot = glm::lookAt(glm::vec3(0.0f), dir, lightUp(dir));
    glm::vec4 c = rot * glm::vec4(center, 1.0f);
    c.x = std::round(c.x / texel) * texel;
    c.y = std::round(c.y / texel) * texel;
    return glm::vec3(glm::inverse(rot) * c);
}

// The angle (radians) from unit `d` to the great-circle arc from unit `p` to unit `q` (under 180 degrees apart):
// to its nearer end, or to the foot of d on the arc's circle when that falls between them.
float angleToArc(const glm::vec3& d, const glm::vec3& p, const glm::vec3& q) {
    auto angle = [](const glm::vec3& a, const glm::vec3& b) { return std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)); };
    float best = std::min(angle(d, p), angle(d, q));
    const glm::vec3 n = glm::normalize(glm::cross(p, q));
    const glm::vec3 foot = d - glm::dot(d, n) * n;
    const float length = glm::length(foot);
    if (length > 1e-6f) {
        const glm::vec3 u = foot / length;
        if (glm::dot(glm::cross(p, u), n) >= 0.0f && glm::dot(glm::cross(u, q), n) >= 0.0f) best = std::min(best, angle(d, u));
    }
    return best;
}

} // namespace

glm::vec4 ShadowMap::tileRect(uint32_t tile) const {
    const float size = static_cast<float>(m_tile) / static_cast<float>(m_resolution);
    const uint32_t t = tile % (m_grid * m_grid);
    const uint32_t column = t % m_grid, row = t / m_grid;
    return { static_cast<float>(column) * size, static_cast<float>(row) * size, size, size };
}

PipelineConfig ShadowMap::casterConfig() {
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    // Slope factor does the work: bias grows with how steeply the
    // surface faces away from the light. The constant is tiny for D32
    // (it's scaled by the depth's exponent) and only covers flat floors.
    config.depthBiasConstant = 1.25f;
    config.depthBiasSlope = 1.75f;
    return config;
}

glm::mat4 ShadowMap::computeLightViewProj(const glm::vec3& lightDirection, const glm::vec3& sceneCenter, float sceneRadius,
                                          uint32_t shadowMapResolution) {
    glm::vec3 dir = glm::normalize(lightDirection);
    const glm::vec3 up = lightUp(dir);
    const glm::vec3 center = snapToTexels(dir, sceneCenter, sceneRadius, shadowMapResolution);
    // The light's own "camera" sits back along the reverse of its
    // direction, far enough that sceneRadius fits comfortably inside
    // the near/far range set on the ortho projection below.
    const glm::vec3 eye = center - dir * (sceneRadius * 3.0f);

    glm::mat4 view = glm::lookAt(eye, center, up);
    // Depth 0..1, Vulkan's clip range: glm::ortho's -1..1 put every caster
    // nearer the light than the centre below 0, where it was clipped.
    glm::mat4 proj = glm::orthoRH_ZO(-sceneRadius, sceneRadius, -sceneRadius, sceneRadius, 0.1f, sceneRadius * 6.0f);
    // Same Vulkan Y-flip every other projection matrix in this engine
    // already applies (see Application.h/Camera) — glm's ortho(), like
    // its perspective(), assumes OpenGL's clip space convention.
    proj[1][1] *= -1.0f;
    return proj * view;
}

float ShadowMap::cascadeSplit(uint32_t i, float nearPlane, float shadowDistance) {
    const float t = static_cast<float>(i) / static_cast<float>(kCascades);
    const float even = nearPlane + (shadowDistance - nearPlane) * t;
    const float log = nearPlane * std::pow(shadowDistance / nearPlane, t);
    return 0.8f * log + 0.2f * even;
}

std::array<glm::vec4, ShadowMap::kCascades> ShadowMap::cascadeSpheres(const glm::vec3& eye, const glm::vec3& forward, float tanHalfFovY,
                                                                      float aspect, float nearPlane, float shadowDistance) {
    const glm::vec3 fwd = glm::normalize(forward);
    // A frustum corner at distance d is d * sqrt(k2) off the axis.
    const float k2 = tanHalfFovY * tanHalfFovY * (1.0f + aspect * aspect);

    std::array<glm::vec4, kCascades> spheres{};
    for (uint32_t i = 0; i < kCascades; ++i) {
        const float n = cascadeSplit(i, nearPlane, shadowDistance);
        const float f = cascadeSplit(i + 1, nearPlane, shadowDistance);

        float centreDistance, radius;
        if (k2 >= (f - n) / (f + n)) {
            // Wide slice: the far rectangle's circle holds the near one.
            centreDistance = f;
            radius = f * std::sqrt(k2);
        } else {
            // The sphere through all eight corners, centred on the axis.
            centreDistance = 0.5f * (f + n) * (1.0f + k2);
            radius = 0.5f * std::sqrt((f - n) * (f - n) + 2.0f * (f * f + n * n) * k2 + (f + n) * (f + n) * k2 * k2);
        }
        spheres[i] = glm::vec4(eye + fwd * centreDistance, radius);
    }
    return spheres;
}

glm::vec4 ShadowMap::cascadeScaleOffset(const glm::mat4& farViewProj, const glm::vec3& lightDirection, float farRadius,
                                        const glm::vec3& center, float radius, uint32_t resolution) {
    const glm::vec3 snapped = snapToTexels(lightDirection, center, radius, resolution);
    const glm::vec4 c = farViewProj * glm::vec4(snapped, 1.0f);
    const float scale = farRadius / radius;
    return { scale, scale, -scale * c.x, -scale * c.y };
}

float ShadowMap::texelsPerMetre(const glm::mat4& lightViewProj, uint32_t tileResolution) {
    // Orthographic: clip x grows by the length of the matrix's first row per metre, and a tile spans 2 in clip x.
    const float clipPerMetre = glm::length(glm::vec3(lightViewProj[0][0], lightViewProj[1][0], lightViewProj[2][0]));
    return clipPerMetre * 0.5f * static_cast<float>(tileResolution);
}

glm::mat4 ShadowMap::cascadeViewProj(const glm::mat4& farViewProj, const glm::vec4& scaleOffset) {
    glm::mat4 t(1.0f);
    t[0][0] = scaleOffset.x;
    t[1][1] = scaleOffset.y;
    t[3][0] = scaleOffset.z;
    t[3][1] = scaleOffset.w;
    return t * farViewProj;
}

uint32_t ShadowMap::pointFace(const glm::vec3& toPoint) {
    const glm::vec3 a = glm::abs(toPoint);
    if (a.x >= a.y && a.x >= a.z) return toPoint.x > 0.0f ? 0u : 1u;
    if (a.y >= a.z) return toPoint.y > 0.0f ? 2u : 3u;
    return toPoint.z > 0.0f ? 4u : 5u;
}

uint32_t ShadowMap::spotFaces(const glm::vec3& axis, float outerDegrees) {
    if (!(outerDegrees > 0.0f) || !(glm::dot(axis, axis) > 1e-12f)) return kAllPointFaces;
    const glm::vec3 d = glm::normalize(axis);
    // A little past the cone: the shaders' 3x3 taps and normal offset read a texel or two beyond the lit edge.
    const float reach = glm::radians(std::min(outerDegrees, 89.0f) + kSpotFaceSlackDegrees);
    uint32_t faces = 0;
    for (uint32_t f = 0; f < kPointFaces; ++f) {
        if (pointFace(d) == f) { // the axis itself falls in this face
            faces |= 1u << f;
            continue;
        }
        // The face sees the directions whose largest axis is its own: on the sphere a square of four great-circle
        // arcs between its corners (+-1 on the other two axes). The cone reaches it when one arc is within reach.
        const int a = static_cast<int>(f / 2), b = (a + 1) % 3, c = (a + 2) % 3;
        constexpr float kRound[4][2] = { { 1.0f, 1.0f }, { -1.0f, 1.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f } };
        std::array<glm::vec3, 4> corner{};
        for (size_t k = 0; k < 4; ++k) {
            glm::vec3 v(0.0f);
            v[a] = f % 2 == 0 ? 1.0f : -1.0f;
            v[b] = kRound[k][0];
            v[c] = kRound[k][1];
            corner[k] = glm::normalize(v);
        }
        float nearest = 4.0f;
        for (size_t k = 0; k < 4; ++k) nearest = std::min(nearest, angleToArc(d, corner[k], corner[(k + 1) % 4]));
        if (nearest <= reach) faces |= 1u << f;
    }
    return faces;
}

glm::mat4 ShadowMap::pointFaceViewProj(const glm::vec3& lightPos, uint32_t face, float range, uint32_t tileResolution) {
    constexpr float kNear = 0.05f;
    glm::vec3 axis(0.0f);
    axis[static_cast<glm::length_t>(face / 2)] = face % 2 == 0 ? 1.0f : -1.0f;

    // Any up not along the axis works: the shaders look up with this same matrix.
    const glm::vec3 up = face / 2 == 1 ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

    const float res = static_cast<float>(tileResolution);
    const float tanHalf = res / (res - 2.0f * static_cast<float>(kPointFaceMargin));

    glm::mat4 proj = glm::perspectiveRH_ZO(2.0f * std::atan(tanHalf), 1.0f, kNear, std::max(range, 2.0f * kNear));
    proj[1][1] *= -1.0f;

    return proj * glm::lookAt(lightPos, lightPos + axis, up);
}

uint32_t ShadowMap::gridFor(uint32_t tiles) {
    uint32_t grid = 1;
    while (grid * grid < tiles) ++grid;
    return grid;
}

uint32_t ShadowMap::tileResolutionFor(uint32_t baseTile, uint32_t tiles) {
    return std::min(baseTile, kMaxResolution / gridFor(tiles));
}

} // namespace khy
