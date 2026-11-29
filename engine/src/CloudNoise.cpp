// Credit: see khy/CloudNoise.h.
#include "khy/CloudNoise.h"
#include "khy/Platform.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace khy {

namespace {

// Hash by David Hoskins (diharaw's hash_33): an integer lattice point to -1..1 per axis.
glm::vec3 hash33(const glm::vec3& p) {
    constexpr uint32_t k0 = 1597334673u, k1 = 3812015801u, k2 = 2798796415u;
    const glm::ivec3 i(p);
    glm::uvec3 q(static_cast<uint32_t>(i.x) * k0, static_cast<uint32_t>(i.y) * k1, static_cast<uint32_t>(i.z) * k2);
    const uint32_t n = q.x ^ q.y ^ q.z;
    q = glm::uvec3(n * k0, n * k1, n * k2);
    return glm::vec3(q) * (2.0f / 4294967295.0f) - 1.0f;
}

glm::vec3 wrap(const glm::vec3& p, float freq) { return glm::mod(p, glm::vec3(freq)); }

float remap(float x, float a, float b, float c, float d) { return (x - a) / (b - a) * (d - c) + c; }

// Gradient noise by Inigo Quilez, tileable every `freq` cells.
float gradientNoise(const glm::vec3& x, float freq) {
    const glm::vec3 p = glm::floor(x), w = x - p;
    const glm::vec3 u = w * w * w * (w * (w * 6.0f - 15.0f) + 10.0f);
    const auto g = [&](float a, float b, float c) {
        const glm::vec3 o(a, b, c);
        return glm::dot(hash33(wrap(p + o, freq)), w - o);
    };
    const float va = g(0, 0, 0), vb = g(1, 0, 0), vc = g(0, 1, 0), vd = g(1, 1, 0);
    const float ve = g(0, 0, 1), vf = g(1, 0, 1), vg = g(0, 1, 1), vh = g(1, 1, 1);
    return va + u.x * (vb - va) + u.y * (vc - va) + u.z * (ve - va) + u.x * u.y * (va - vb - vc + vd) + u.y * u.z * (va - vc - ve + vg) +
           u.z * u.x * (va - vb - ve + vf) + u.x * u.y * u.z * (-va + vb + vc - vd + ve - vf - vg + vh);
}

// Inverted Worley (cells): 1 at a feature point, lower between them; tileable.
float worleyNoise(const glm::vec3& uv, float freq) {
    const glm::vec3 id = glm::floor(uv), p = uv - id;
    float best = 10000.0f;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            for (int z = -1; z <= 1; ++z) {
                const glm::vec3 o(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                const glm::vec3 h = hash33(wrap(id + o, freq)) * 0.5f + 0.5f + o;
                const glm::vec3 d = p - h;
                best = std::min(best, glm::dot(d, d));
            }
    return 1.0f - best;
}

float perlinFbm(const glm::vec3& p, float freq, int octaves) {
    const float gain = std::exp2(-0.85f);
    float amp = 1.0f, noise = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        noise += amp * gradientNoise(p * freq, freq);
        freq *= 2.0f;
        amp *= gain;
    }
    return noise;
}

float worleyFbm(const glm::vec3& p, float freq) {
    return worleyNoise(p * freq, freq) * 0.625f + worleyNoise(p * freq * 2.0f, freq * 2.0f) * 0.25f + worleyNoise(p * freq * 4.0f, freq * 4.0f) * 0.125f;
}

// Into [0, 1) per axis, so the lattice stays non-negative (as the GPU original's texel centres are).
glm::vec3 tile(const glm::vec3& uvw) { return uvw - glm::floor(uvw); }

std::vector<uint8_t> bake(int size, glm::vec4 (*at)(const glm::vec3&)) {
    const size_t n = static_cast<size_t>(size);
    std::vector<uint8_t> out(n * n * n * 4);
    const auto slab = [&](int z0, int z1) {
        for (int z = z0; z < z1; ++z)
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x) {
                    const glm::vec4 v = glm::clamp(at((glm::vec3(x, y, z) + 0.5f) / static_cast<float>(size)), 0.0f, 1.0f);
                    const size_t i = ((static_cast<size_t>(z) * n + static_cast<size_t>(y)) * n + static_cast<size_t>(x)) * 4;
                    for (int c = 0; c < 4; ++c) out[i + static_cast<size_t>(c)] = static_cast<uint8_t>(std::lround(v[c] * 255.0f));
                }
    };
    const int threads = std::clamp(static_cast<int>(platform::usableCpuCount()), 1, std::max(size, 1));
    std::vector<std::thread> pool;
    for (int t = 1; t < threads; ++t) pool.emplace_back(slab, size * t / threads, size * (t + 1) / threads);
    slab(0, size / threads);
    for (std::thread& t : pool) t.join();
    return out;
}

} // namespace

glm::vec4 cloudShapeNoiseAt(const glm::vec3& uvw) {
    const glm::vec3 p = tile(uvw);
    float perlin = glm::mix(1.0f, perlinFbm(p, 4.0f, 7), 0.5f);
    perlin = std::abs(perlin * 2.0f - 1.0f); // billowy
    const float w0 = worleyFbm(p, 4.0f), w1 = worleyFbm(p, 8.0f), w2 = worleyFbm(p, 16.0f);
    return { remap(perlin, 0.0f, 1.0f, w0, 1.0f), w0, w1, w2 };
}

glm::vec4 cloudDetailNoiseAt(const glm::vec3& uvw) {
    const glm::vec3 p = tile(uvw);
    return { worleyFbm(p, 8.0f), worleyFbm(p, 16.0f), worleyFbm(p, 32.0f), 1.0f };
}

std::vector<uint8_t> makeCloudShapeNoise(int size) { return bake(std::max(size, 1), cloudShapeNoiseAt); }
std::vector<uint8_t> makeCloudDetailNoise(int size) { return bake(std::max(size, 1), cloudDetailNoiseAt); }

} // namespace khy
