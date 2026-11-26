// Credit: see kke/HiZ.h.
#include "kke/HiZ.h"

#include <algorithm>
#include <cmath>

namespace kke {

HiZPyramid HiZPyramid::build(const std::vector<float>& depth, uint32_t width, uint32_t height) {
    HiZPyramid p;
    width = std::max(1u, width);
    height = std::max(1u, height);
    p.sizes.push_back({ width, height });
    p.levels.push_back(depth);
    p.levels[0].resize(size_t(width) * height, 1.0f);
    while (p.sizes.back().x > 1 || p.sizes.back().y > 1) {
        const glm::uvec2 src = p.sizes.back();
        const glm::uvec2 dst{ std::max(1u, src.x / 2), std::max(1u, src.y / 2) };
        std::vector<float> next(size_t(dst.x) * dst.y);
        const std::vector<float>& up = p.levels.back();
        for (uint32_t y = 0; y < dst.y; ++y)
            for (uint32_t x = 0; x < dst.x; ++x) {
                // hiz_build.comp: the last row or column takes the odd one out as well.
                const uint32_t nx = (x == dst.x - 1 && (src.x & 1u)) ? 3 : 2, ny = (y == dst.y - 1 && (src.y & 1u)) ? 3 : 2;
                float far = 0.0f;
                for (uint32_t j = 0; j < ny; ++j)
                    for (uint32_t i = 0; i < nx; ++i) {
                        const uint32_t sx = std::min(2 * x + i, src.x - 1), sy = std::min(2 * y + j, src.y - 1);
                        far = std::max(far, up[size_t(sy) * src.x + sx]);
                    }
                next[size_t(y) * dst.x + x] = far;
            }
        p.sizes.push_back(dst);
        p.levels.push_back(std::move(next));
    }
    return p;
}

bool HiZPyramid::occluded(const glm::mat4& viewProj, const glm::vec3& lo, const glm::vec3& hi) const {
    glm::vec2 mn(1.0f), mx(-1.0f);
    float nearest = 1.0f;
    for (int c = 0; c < 8; ++c) {
        const glm::vec3 corner((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z);
        const glm::vec4 q = viewProj * glm::vec4(corner, 1.0f);
        if (q.w <= 1e-4f) return false;
        const glm::vec3 n = glm::vec3(q) / q.w;
        mn = glm::min(mn, glm::vec2(n));
        mx = glm::max(mx, glm::vec2(n));
        nearest = std::min(nearest, n.z);
    }
    if (nearest <= 0.0f) return false;
    const glm::vec2 size(sizes[0]);
    const glm::vec2 a = glm::clamp((mn * 0.5f + 0.5f) * size - 1.0f, glm::vec2(0.0f), size - 1.0f);
    const glm::vec2 b = glm::clamp((mx * 0.5f + 0.5f) * size + 1.0f, glm::vec2(0.0f), size - 1.0f);
    const glm::vec2 span = glm::max(b - a, glm::vec2(1.0f));
    const int top = static_cast<int>(levels.size()) - 1;
    const int level = std::min(static_cast<int>(std::ceil(std::log2(std::max(span.x, span.y)))), top);
    const float scale = std::exp2(static_cast<float>(-level));
    const glm::ivec2 last = glm::ivec2(sizes[static_cast<size_t>(level)]) - 1;
    const glm::ivec2 t0 = glm::min(glm::ivec2(glm::floor(a * scale)), last), t1 = glm::min(glm::ivec2(glm::floor(b * scale)), last);
    const uint32_t l = static_cast<uint32_t>(level);
    const float far = std::max(std::max(at(l, uint32_t(t0.x), uint32_t(t0.y)), at(l, uint32_t(t1.x), uint32_t(t0.y))),
                               std::max(at(l, uint32_t(t0.x), uint32_t(t1.y)), at(l, uint32_t(t1.x), uint32_t(t1.y))));
    return nearest > far;
}

} // namespace kke
