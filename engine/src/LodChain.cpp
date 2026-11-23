// Learned from (textbook): Bayer 1973, "An optimum method for two-level rendition of continuous-tone pictures"
// (IEEE International Conference on Communications 1973): the ordered-dither matrix. Idea only, no code taken.
#include "kke/LodChain.h"

#include "kke/MeshLod.h"

#include <algorithm>
#include <cmath>

namespace kke {

// kke::modelcache::lodChain keeps what this makes on disk: a change to it (or
// to simplifyIndicesKeepSeams / simplifyIndicesFaceted) needs kLodVersion in ModelCache.cpp bumped.
std::vector<LodLevel> buildLodChain(const ModelMesh& mesh, const LodSettings& settings) {
    std::vector<LodLevel> chain;
    const size_t full = mesh.indices.size() / 3;
    if (full < settings.minTriangles) return chain;
    size_t before = full;
    float lastSwitch = 1.0f;
    const size_t levels = std::min(settings.ratios.size(), settings.errors.size());
    for (size_t i = 0; i < levels; ++i) {
        std::vector<uint32_t> indices = simplifyIndicesKeepSeams(mesh, settings.ratios[i], settings.errors[i]); // task 194: never across a seam
        // Task 194b: art with hard edges hardly simplifies that way (flat shading: every edge; auto-smoothed Synty:
        // many), so when the seam-keeping level falls well short of its target the faceted simplification
        // (MeshLod.h) is tried, which keeps colour borders and gives each merged face the closest normal at each
        // corner. It is used when it is clearly cheaper and lights its faces as themselves (curved art taken too
        // far is not).
        const float wanted = static_cast<float>(full) * settings.ratios[i];
        if (settings.faceted && static_cast<float>(indices.size() / 3) > wanted * 1.5f) {
            float bad = 0.0f;
            const float degrees = settings.facetedDegrees.empty() ? 20.0f : settings.facetedDegrees[std::min(i, settings.facetedDegrees.size() - 1)];
            std::vector<uint32_t> faceted = simplifyIndicesFaceted(mesh, settings.ratios[i], settings.errors[i], &bad, degrees);
            const float badLimit = settings.maxBadShare.empty() ? 0.03f : settings.maxBadShare[std::min(i, settings.maxBadShare.size() - 1)];
            if (bad <= badLimit && static_cast<float>(faceted.size()) < static_cast<float>(indices.size()) * 0.8f) indices = std::move(faceted);
        }
        const size_t triangles = indices.size() / 3;
        // Worth having only if it is clearly cheaper than the level before it.
        if (triangles == 0 || static_cast<float>(triangles) > static_cast<float>(before) * (1.0f - settings.minReduction)) continue;
        LodLevel level;
        level.ratio = static_cast<float>(triangles) / static_cast<float>(full);
        level.error = settings.errors[i];
        // error * height(px) <= tolerance  ->  height <= tolerance / (error * reference): the size it takes over at.
        level.switchBelow = std::min(lastSwitch * 0.9f, settings.pixelTolerance / (std::max(level.error, 1e-4f) * settings.referenceHeight));
        level.indices = std::move(indices);
        lastSwitch = level.switchBelow;
        before = triangles;
        chain.push_back(std::move(level));
    }
    return chain;
}

float busySceneLodBias(float bias, size_t copies, int busyCopies) {
    if (busyCopies <= 0 || copies <= static_cast<size_t>(busyCopies)) return bias;
    const float floor = std::min(bias, 1.0f);
    return std::max(floor, bias * std::sqrt(static_cast<float>(busyCopies) / static_cast<float>(copies)));
}

float lodScreenHeight(float radius, float distance, float tanHalfFov) {
    if (tanHalfFov <= 0.0f) return 1.0f;
    if (distance <= radius) return 10.0f; // the camera is inside it
    return radius / (distance * tanHalfFov); // 2r over the view's height 2 * d * tan(fov/2)
}

int selectLod(const std::vector<float>& switchBelow, float screenHeight, int current, float bias, float hysteresis) {
    const int levels = static_cast<int>(switchBelow.size());
    const float size = screenHeight * std::max(bias, 1e-3f);
    int lod = std::clamp(current, 0, levels);
    while (lod < levels && size < switchBelow[static_cast<size_t>(lod)] * (1.0f - hysteresis)) ++lod; // coarser
    while (lod > 0 && size > switchBelow[static_cast<size_t>(lod) - 1] * (1.0f + hysteresis)) --lod;  // finer
    return lod;
}

glm::vec2 lodFadeKeep(float t, bool incoming) {
    const float f = std::clamp(t, 0.0f, 1.0f);
    if (f >= 1.0f) return incoming ? lodKeepAll() : glm::vec2(2.0f, 2.0f); // done: the old level draws nothing
    return incoming ? glm::vec2(0.0f, f) : glm::vec2(f, 2.0f);
}

float lodDitherThreshold(int x, int y) {
    // The 4x4 Bayer matrix: neighbouring thresholds are as far apart as can be, so a part-faded level is an even
    // screen of pixels rather than clumps. Same table as model.frag's.
    static constexpr int kBayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    return (static_cast<float>(kBayer[(y & 3) * 4 + (x & 3)]) + 0.5f) / 16.0f;
}

float advanceLodFade(float t, float dt, float seconds) {
    if (seconds <= 0.0f) return 1.0f;
    return std::min(1.0f, t + std::max(dt, 0.0f) / seconds);
}

LodLimits lodLimits(const std::vector<float>& switchBelow, float tanHalfFov, float bias, float hysteresis) {
    LodLimits l;
    l.levels = static_cast<int>(std::min<size_t>(switchBelow.size(), LodLimits::kMax));
    l.bias = std::max(bias, 1e-3f);
    l.flat = tanHalfFov <= 0.0f;
    // lodScreenHeight's sizes that need no distance: 1 (no field of view) or 10 (inside the object).
    const float fixedSize = (l.flat ? 1.0f : 10.0f) * l.bias;
    for (int i = 0; i < l.levels; ++i) {
        const float down = switchBelow[static_cast<size_t>(i)] * (1.0f - hysteresis);
        const float up = switchBelow[static_cast<size_t>(i)] * (1.0f + hysteresis);
        const float c = down * tanHalfFov, f = up * tanHalfFov;
        l.coarser[static_cast<size_t>(i)] = c * c;
        l.finer[static_cast<size_t>(i)] = f * f;
        if (fixedSize < down) l.insideCoarser |= 1u << i;
        if (fixedSize > up) l.insideFiner |= 1u << i;
    }
    return l;
}

int selectLodExact(const LodLimits& l, const glm::vec3& centre, float radius, const glm::vec3& eye, int current, int levels) {
    const int top = std::clamp(std::min(levels, l.levels), 0, LodLimits::kMax);
    // gpu_cull.comp: the same operations in the same order (this file has contraction off).
    const float dx = centre.x - eye.x, dy = centre.y - eye.y, dz = centre.z - eye.z;
    const float xx = dx * dx, yy = dy * dy, zz = dz * dz;
    const float xy = xx + yy;
    const float d2 = xy + zz;
    const float rb = radius * l.bias;
    const float a = rb * rb;
    const bool fixed = l.flat || d2 <= radius * radius;
    int lod = std::clamp(current, 0, top);
    while (lod < top && (fixed ? ((l.insideCoarser >> lod) & 1u) != 0 : a < l.coarser[static_cast<size_t>(lod)] * d2)) ++lod;
    while (lod > 0 && (fixed ? ((l.insideFiner >> (lod - 1)) & 1u) != 0 : a > l.finer[static_cast<size_t>(lod) - 1] * d2)) --lod;
    return lod;
}

uint32_t lodLevelsPossible(const LodLimits& l, const glm::vec3& lo, const glm::vec3& hi, float rMin, float rMax, const glm::vec3& eye,
                           int levels) {
    const int top = std::clamp(std::min(levels, l.levels), 0, LodLimits::kMax);
    const uint32_t all = (2u << top) - 1u;
    // The nearest and furthest a centre in the box can be from the eye (squared).
    const glm::vec3 nearest = glm::clamp(eye, lo, hi);
    const glm::vec3 far = glm::max(glm::abs(lo - eye), glm::abs(hi - eye));
    const float d2Min = glm::dot(nearest - eye, nearest - eye), d2Max = glm::dot(far, far);
    // A copy the eye is inside of (or no field of view) takes the fixed sizes: any level, to be safe.
    if (l.flat || d2Min <= rMax * rMax * 1.01f) return all;
    // At rest selectLodExact's level L has (L == top or a >= coarser[L] d2) and (L == 0 or a <= finer[L-1] d2),
    // a = (r bias)^2: its loops stop nowhere else. A 1% margin each way covers the rounding.
    const float aMax = rMax * l.bias * rMax * l.bias * 1.01f, aMin = rMin * l.bias * rMin * l.bias * 0.99f;
    const float nearD2 = d2Min * 0.99f, farD2 = d2Max * 1.01f;
    uint32_t mask = 0;
    for (int i = 0; i <= top; ++i) {
        const bool coarseEnough = i == top || aMax >= l.coarser[static_cast<size_t>(i)] * nearD2;
        const bool fineEnough = i == 0 || aMin <= l.finer[static_cast<size_t>(i) - 1] * farD2;
        if (coarseEnough && fineEnough) mask |= 1u << i;
    }
    return mask;
}

std::vector<size_t> countLodLevels(const LodLimits& limits, const std::vector<glm::vec4>& spheres, const glm::vec3& eye, int levels,
                                   const std::vector<int>& last) {
    std::vector<size_t> out(size_t(std::max(levels, 0)) + 1, 0);
    for (size_t i = 0; i < spheres.size(); ++i) {
        const int from = i < last.size() ? last[i] : 0;
        const int l = selectLodExact(limits, glm::vec3(spheres[i]), spheres[i].w, eye, from, levels);
        ++out[size_t(std::clamp(l, 0, std::max(levels, 0)))];
    }
    return out;
}

} // namespace kke
