// Credit: see khy/ScreenGi.h.
#include "khy/ScreenGi.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace khy {

uint32_t screenGiSectors(float t0, float t1) {
    if (t1 <= t0) return 0u; // a sample seen exactly edge-on covers nothing
    const int i0 = std::clamp(static_cast<int>(std::floor(t0 * 32.0f)), 0, 32);
    const int i1 = std::clamp(static_cast<int>(std::ceil(t1 * 32.0f)), 0, 32);
    if (i1 <= i0) return 0u;
    const uint32_t run = i1 - i0 == 32 ? 0xffffffffu : (1u << (i1 - i0)) - 1u;
    return run << i0;
}

float screenGiSector(float a, float n) {
    // Equal steps of sin(a - n) hold equal cosine-weighted solid angle in the slice.
    const float h = std::clamp(a - n, -1.5707963f, 1.5707963f);
    return 0.5f + 0.5f * std::sin(h);
}

glm::vec3 screenGiViewPos(const ScreenGiView& view, float x, float y, float depth) {
    const float ndcX = (x + 0.5f) / static_cast<float>(view.width) * 2.0f - 1.0f;
    const float ndcY = 1.0f - (y + 0.5f) / static_cast<float>(view.height) * 2.0f;
    const float aspect = static_cast<float>(view.width) / static_cast<float>(view.height);
    return glm::vec3(ndcX * aspect * view.tanHalfFovY * depth, ndcY * view.tanHalfFovY * depth, -depth);
}

namespace {

// AO-B: the 16 rays of the shade-only mode over the cosine-weighted hemisphere (tangent space, golden-angle spiral), the
// same table as kRay in engine/shaders/screen_gi.glsl.
const glm::vec3 kShadeRays[16] = {
    glm::vec3(0.17678f, 0.00000f, 0.98425f),
    glm::vec3(-0.22577f, 0.20683f, 0.95197f),
    glm::vec3(0.03456f, -0.39377f, 0.91856f),
    glm::vec3(0.28457f, 0.37117f, 0.88388f),
    glm::vec3(-0.52222f, -0.09237f, 0.84779f),
    glm::vec3(0.49470f, -0.31468f, 0.81009f),
    glm::vec3(-0.16547f, 0.61553f, 0.77055f),
    glm::vec3(-0.31556f, -0.60759f, 0.72887f),
    glm::vec3(0.68464f, 0.25003f, 0.68465f),
    glm::vec3(-0.71226f, 0.29401f, 0.63738f),
    glm::vec3(0.34335f, -0.73373f, 0.58630f),
    glm::vec3(0.25373f, 0.80893f, 0.53033f),
    glm::vec3(-0.76475f, -0.44319f, 0.46771f),
    glm::vec3(0.89713f, -0.19723f, 0.39528f),
    glm::vec3(-0.54751f, 0.77877f, 0.30619f),
    glm::vec3(-0.12649f, -0.97609f, 0.17678f)
};

// The shade-only mode (after CORTAO, MIT, Daniel Isheden 2026): each depth sample on a fixed spiral is a ball the size of
// its pixel step that blocks the rays it covers; shade = free rays / 16. No bounce light. Mirrors the shader.
ScreenGiResult shadeOnly(const ScreenGiView& view, int x, int y, const glm::vec3& normal, const ScreenGiSettings& s, float depth) {
    ScreenGiResult out;
    const glm::vec3 p = screenGiViewPos(view, static_cast<float>(x), static_cast<float>(y), depth) + normal * (0.002f * depth);
    const float focal = 0.5f * static_cast<float>(view.height) / view.tanHalfFovY;
    const float radiusPx = s.radius * focal / depth;
    const glm::vec3 up = std::abs(normal.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
    const glm::vec3 tx = glm::normalize(glm::cross(up, normal)), ty = glm::cross(normal, tx);
    uint32_t blocked = 0u;
    const int samples = s.slices * s.steps * 2; // as many as the bounce pass takes
    for (int k = 0; k < samples; ++k) {
        const float f = (static_cast<float>(k) + 0.5f) / static_cast<float>(samples);
        const float dist = std::max(1.5f, radiusPx * f * f);
        const float ang = static_cast<float>(k) * 2.39996323f;
        const int sx = static_cast<int>(std::floor(static_cast<float>(x) + std::cos(ang) * dist + 0.5f));
        const int sy = static_cast<int>(std::floor(static_cast<float>(y) - std::sin(ang) * dist + 0.5f));
        if (sx < 0 || sy < 0 || sx >= view.width || sy >= view.height) continue;
        const float sd = view.depth(sx, sy);
        if (sd <= 0.0f) continue;
        const glm::vec3 sp = screenGiViewPos(view, static_cast<float>(sx), static_cast<float>(sy), sd);
        const float rs = 0.5f * dist * depth / focal + 0.01f;
        const glm::vec3 centre = sp + glm::normalize(sp) * rs - p;
        const float len = glm::length(centre);
        if (len > s.radius || len < 1e-4f) continue;
        const glm::vec3 dir = centre / len;
        const float cosA = std::sqrt(std::max(0.0f, 1.0f - std::min(1.0f, (rs * rs) / (len * len))));
        for (int i = 0; i < 16; ++i) {
            const glm::vec3 rd = kShadeRays[i].x * tx + kShadeRays[i].y * ty + kShadeRays[i].z * normal;
            if (glm::dot(rd, dir) > cosA) blocked |= 1u << i;
        }
    }
    out.visibility = 1.0f - static_cast<float>(std::popcount(blocked)) / 16.0f;
    return out;
}

} // namespace

ScreenGiResult screenGi(const ScreenGiView& view, int x, int y, const glm::vec3& normal, const ScreenGiSettings& s) {
    ScreenGiResult out;
    const float depth = view.depth(x, y);
    if (depth <= 0.0f || s.slices <= 0 || s.steps <= 0) return out;
    if (s.shadeOnly) return shadeOnly(view, x, y, normal, s, depth);
    // Lifted a hair off its surface, so the surface itself never occludes.
    const glm::vec3 p = screenGiViewPos(view, static_cast<float>(x), static_cast<float>(y), depth) + normal * (0.002f * depth);
    const glm::vec3 v = glm::normalize(-p);
    const float focal = 0.5f * static_cast<float>(view.height) / view.tanHalfFovY;
    const float radiusPx = s.radius * focal / depth;
    glm::vec3 bounce(0.0f);
    float visible = 0.0f, weight = 0.0f;
    for (int i = 0; i < s.slices; ++i) {
        // Fixed directions, the same for every pixel and frame.
        const float phi = (static_cast<float>(i) + 0.5f) * 3.14159265f / static_cast<float>(s.slices);
        const glm::vec3 dir(std::cos(phi), std::sin(phi), 0.0f);
        const glm::vec3 side = dir - v * glm::dot(dir, v);
        if (glm::length(side) < 1e-5f) continue;
        const glm::vec3 t = glm::normalize(side);
        const glm::vec3 axis = glm::cross(v, t);
        const glm::vec3 np = normal - axis * glm::dot(normal, axis);
        const float len = glm::length(np);
        if (len < 1e-4f) continue;
        const float n = std::atan2(glm::dot(np, t), glm::dot(np, v));
        uint32_t occluded = 0u;
        glm::vec3 light(0.0f);
        for (int sideSign : { 1, -1 }) {
            for (int k = 0; k < s.steps; ++k) {
                const float f = static_cast<float>(k + 1) / static_cast<float>(s.steps);
                const float dist = std::max(static_cast<float>(k + 1), radiusPx * f * f);
                const int sx = static_cast<int>(std::lround(static_cast<float>(x) + static_cast<float>(sideSign) * dir.x * dist));
                const int sy = static_cast<int>(std::lround(static_cast<float>(y) - static_cast<float>(sideSign) * dir.y * dist));
                if (sx < 0 || sy < 0 || sx >= view.width || sy >= view.height) break;
                const float sd = view.depth(sx, sy);
                if (sd <= 0.0f) continue; // sky: occludes nothing
                const glm::vec3 sp = screenGiViewPos(view, static_cast<float>(sx), static_cast<float>(sy), sd);
                const glm::vec3 front = sp - p;
                if (glm::length(front) > s.radius) continue;
                const glm::vec3 back = sp + glm::normalize(sp) * s.thickness - p;
                const float tf = screenGiSector(std::atan2(glm::dot(front, t), glm::dot(front, v)), n);
                float t0, t1;
                if (s.horizonOnly) {
                    // Infinitely thick: everything from the sample to the slice's end on its side.
                    t0 = sideSign > 0 ? tf : 0.0f;
                    t1 = sideSign > 0 ? 1.0f : tf;
                } else {
                    const float tb = screenGiSector(std::atan2(glm::dot(back, t), glm::dot(back, v)), n);
                    t0 = std::min(tf, tb);
                    t1 = std::max(tf, tb);
                }
                const uint32_t bits = screenGiSectors(t0, t1);
                const uint32_t fresh = bits & ~occluded;
                if (fresh != 0u) light += view.light(sx, sy) * (static_cast<float>(std::popcount(fresh)) / 32.0f);
                occluded |= bits;
            }
        }
        // Each slice counts by how much of the normal lies in its plane.
        bounce += light * len;
        visible += (1.0f - static_cast<float>(std::popcount(occluded)) / 32.0f) * len;
        weight += len;
    }
    if (weight <= 0.0f) return out;
    out.bounce = bounce / weight;
    out.visibility = visible / weight;
    return out;
}

} // namespace khy
