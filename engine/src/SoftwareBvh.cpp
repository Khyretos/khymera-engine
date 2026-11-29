#include "khy/SoftwareBvh.h"

// tinybvh (MIT, third_party/tinybvh/KHY_VENDORED.md): scalar, single-threaded,
// float only, so the same build runs on every CPU we ship to. This is the
// one file that compiles its implementation.
#define TINYBVH_IMPLEMENTATION
#define TINYBVH_NO_SIMD
#define NO_THREADED_BUILDS
#define NO_DOUBLE_PRECISION_SUPPORT
#define CWBVH_COMPRESSED_TRIS // tinybvh 1.9.2 turned this off by default; the GPU traversal reads the compressed triangle layout
#include "tiny_bvh.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace khy {

namespace {

// tinybvh calls exit() on a fatal error unless its handler throws first:
// a mesh it can't build becomes an empty one instead of ending the game.
[[noreturn]] void throwFatal(const char* message) { throw std::runtime_error(message); }

uint32_t asUint(float f) { return std::bit_cast<uint32_t>(f); }
float asFloat(uint32_t u) { return std::bit_cast<float>(u); }
uint32_t bfind(uint32_t v) { return 31u - static_cast<uint32_t>(std::countl_zero(v)); } // GLSL findMSB, v != 0
uint32_t popc(uint32_t v) { return static_cast<uint32_t>(std::popcount(v)); }       // GLSL bitCount
// 1 / x, but never infinite: the quantized box test multiplies it by distances (sw_rays.glsl safeRcp).
float safeRcp(float x) { return std::abs(x) > 1e-30f ? 1.0f / x : (std::signbit(x) ? -1e30f : 1e30f); }
glm::vec3 safeRcp(const glm::vec3& d) { return { safeRcp(d.x), safeRcp(d.y), safeRcp(d.z) }; }
// The four 8-bit values of w as 1 + q / 256 (tinybvh's unpack_q8x4).
glm::vec4 unpackQ8x4(uint32_t w) {
    constexpr uint32_t m = 0x007F8000u, b = 0x3F800000u;
    return { asFloat(((w << 15) & m) | b), asFloat(((w << 7) & m) | b), asFloat(((w >> 1) & m) | b), asFloat(((w >> 9) & m) | b) };
}

bool finite(const glm::vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }

// Möller-Trumbore, t in (0, tMax): the leaf test of the refitted BVH (sw_rays.glsl hitsTriangle).
bool hitsTriangle(const glm::vec3& o, const glm::vec3& d, float tMax, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 e1 = b - a, e2 = c - a;
    const glm::vec3 h = glm::cross(d, e2);
    const float det = glm::dot(e1, h);
    if (std::abs(det) < 1e-12f) return false;
    const float f = 1.0f / det;
    const glm::vec3 s = o - a;
    const float u = f * glm::dot(s, h);
    if (u < 0.0f || u > 1.0f) return false;
    const glm::vec3 q = glm::cross(s, e1);
    const float v = f * glm::dot(d, q);
    if (v < 0.0f || u + v > 1.0f) return false;
    const float t = f * glm::dot(e2, q);
    return t > 0.0f && t < tMax;
}

// The slab test against a box, t in [0, tMax].
bool hitsBox(const glm::vec3& o, const glm::vec3& rd, float tMax, const glm::vec3& lo, const glm::vec3& hi) {
    const glm::vec3 a = (lo - o) * rd, b = (hi - o) * rd;
    const glm::vec3 near = glm::min(a, b), far = glm::max(a, b);
    const float t0 = std::max(std::max(near.x, near.y), std::max(near.z, 0.0f));
    const float t1 = std::min(std::min(far.x, far.y), std::min(far.z, tMax));
    return t0 <= t1;
}

} // namespace

CompressedBvh buildCompressedBvh(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices) {
    CompressedBvh out;
    std::vector<tinybvh::bvhvec4> corners;
    corners.reserve(indices.size());
    bool first = true;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        if (indices[i] >= positions.size() || indices[i + 1] >= positions.size() || indices[i + 2] >= positions.size()) continue;
        const glm::vec3 a = positions[indices[i]], b = positions[indices[i + 1]], c = positions[indices[i + 2]];
        if (!finite(a) || !finite(b) || !finite(c) || glm::dot(glm::cross(b - a, c - a), glm::cross(b - a, c - a)) <= 0.0f) continue;
        for (const glm::vec3& p : { a, b, c }) {
            corners.emplace_back(p.x, p.y, p.z, 0.0f);
            out.lo = first ? p : glm::min(out.lo, p);
            out.hi = first ? p : glm::max(out.hi, p);
            first = false;
        }
    }
    if (corners.empty()) return out;
    tinybvh::tinybvh_set_fatal_error_handler(&throwFatal);
    tinybvh::BVH8_CWBVH bvh;
    try {
        bvh.Build(corners.data(), static_cast<uint32_t>(corners.size() / 3));
    } catch (const std::runtime_error&) {
        return CompressedBvh{};
    }
    out.nodes.resize(bvh.usedBlocks);
    std::memcpy(out.nodes.data(), bvh.bvh8Data, bvh.usedBlocks * sizeof(glm::vec4));
    out.tris.resize(bvh.usedTriBlocks);
    std::memcpy(out.tris.data(), bvh.bvh8Tris, bvh.usedTriBlocks * sizeof(glm::vec4));
    return out;
}

// tinybvh's isoccluded_cwbvh (kernels/traverse_cwbvh.cl, MIT; after
// AlanWBFT's CUDA code), line for line as engine/shaders/sw_rays.glsl has it.
bool compressedBvhOccluded(const CompressedBvh& bvh, const glm::vec3& o, const glm::vec3& d, float tMax) {
    if (bvh.nodes.empty()) return false;
    constexpr int kStack = 32;
    glm::uvec2 stack[kStack];
    int stackPtr = 0;
    const glm::vec3 rD = safeRcp(d);
    const uint32_t octinv4 = (7u - ((d.x < 0.0f ? 4u : 0u) | (d.y < 0.0f ? 2u : 0u) | (d.z < 0.0f ? 1u : 0u))) * 0x1010101u;
    const glm::vec3 rDs = rD * 256.0f;
    glm::uvec2 ngroup(0u, 0x80000000u), tgroup(0u);
    for (;;) {
        if (ngroup.y > 0x00FFFFFFu) {
            const uint32_t imask = ngroup.y;
            const uint32_t childBit = bfind(ngroup.y);
            const uint32_t childBase = ngroup.x;
            ngroup.y &= ~(1u << childBit);
            if (ngroup.y > 0x00FFFFFFu) {
                if (stackPtr == kStack) return true; // deeper than any tree we build: call it blocked rather than read past the stack
                stack[stackPtr++] = ngroup;
            }
            const uint32_t slot = (childBit - 24u) ^ (octinv4 & 255u);
            const uint32_t relative = popc(imask & ~(0xFFFFFFFFu << slot));
            const size_t at = (static_cast<size_t>(childBase) + relative) * 5u;
            const glm::vec4 n0 = bvh.nodes[at], n1 = bvh.nodes[at + 1], n2 = bvh.nodes[at + 2], n3 = bvh.nodes[at + 3], n4 = bvh.nodes[at + 4];
            const uint32_t e4 = asUint(n0.w);
            ngroup.x = asUint(n1.x);
            tgroup = glm::uvec2(asUint(n1.y), 0u);
            uint32_t hitmask = 0;
            const float idirx = asFloat((e4 & 255u) << 23) * rDs.x;
            const float idiry = asFloat(((e4 >> 8) & 255u) << 23) * rDs.y;
            const float idirz = asFloat(((e4 >> 16) & 255u) << 23) * rDs.z;
            const float origx = (n0.x - o.x) * rD.x - idirx;
            const float origy = (n0.y - o.y) * rD.y - idiry;
            const float origz = (n0.z - o.z) * rD.z - idirz;
            for (int half = 0; half < 2; ++half) {
                const uint32_t meta4 = asUint(half ? n1.w : n1.z);
                const uint32_t isInner4 = (meta4 & (meta4 << 1)) & 0x10101010u;
                const uint32_t innerMask4 = (isInner4 << 4) - (isInner4 >> 4);
                const uint32_t bitIndex4 = (meta4 ^ (octinv4 & innerMask4)) & 0x1F1F1F1Fu;
                const uint32_t childBits4 = (meta4 >> 5) & 0x07070707u;
                const float qxa = half ? n2.y : n2.x, qxb = half ? n3.w : n3.z;
                const float qya = half ? n2.w : n2.z, qyb = half ? n4.y : n4.x;
                const float qza = half ? n3.y : n3.x, qzb = half ? n4.w : n4.z;
                const glm::vec4 lox = unpackQ8x4(asUint(rD.x < 0.0f ? qxb : qxa)), hix = unpackQ8x4(asUint(rD.x < 0.0f ? qxa : qxb));
                const glm::vec4 loy = unpackQ8x4(asUint(rD.y < 0.0f ? qyb : qya)), hiy = unpackQ8x4(asUint(rD.y < 0.0f ? qya : qyb));
                const glm::vec4 loz = unpackQ8x4(asUint(rD.z < 0.0f ? qzb : qza)), hiz = unpackQ8x4(asUint(rD.z < 0.0f ? qza : qzb));
                for (int k = 0; k < 4; ++k) {
                    const float tmin = std::max(std::max(std::max(lox[k] * idirx + origx, loy[k] * idiry + origy), loz[k] * idirz + origz), 0.0f);
                    const float tmax = std::min(std::min(std::min(hix[k] * idirx + origx, hiy[k] * idiry + origy), hiz[k] * idirz + origz), tMax);
                    const uint32_t shift = 8u * static_cast<uint32_t>(k);
                    if (tmin <= tmax) hitmask |= ((childBits4 >> shift) & 255u) << ((bitIndex4 >> shift) & 31u);
                }
            }
            ngroup.y = (hitmask & 0xFF000000u) | (e4 >> 24);
            tgroup.y = hitmask & 0x00FFFFFFu;
        } else {
            tgroup = ngroup;
            ngroup = glm::uvec2(0u);
        }
        while (tgroup.y != 0u) {
            // Baldwin and Weber, "Fast Ray-Triangle Intersections by Coordinate Transformation" (2016).
            const uint32_t tri = bfind(tgroup.y);
            const size_t at = tgroup.x + tri * 4u;
            tgroup.y -= 1u << tri;
            const glm::vec4 t2 = bvh.tris[at + 2];
            const float transS = t2.x * o.x + t2.y * o.y + t2.z * o.z + t2.w;
            const float transD = t2.x * d.x + t2.y * d.y + t2.z * d.z;
            const float dist = -transS / transD;
            if (!(dist > 0.0f && dist < tMax)) continue;
            const glm::vec4 t0 = bvh.tris[at], t1 = bvh.tris[at + 1];
            const glm::vec3 p = o + dist * d;
            const float u = t0.x * p.x + t0.y * p.y + t0.z * p.z + t0.w;
            const float v = t1.x * p.x + t1.y * p.y + t1.z * p.z + t1.w;
            if (u >= 0.0f && v >= 0.0f && u + v < 1.0f) return true;
        }
        if (ngroup.y <= 0x00FFFFFFu) {
            if (stackPtr == 0) break;
            ngroup = stack[--stackPtr];
        }
    }
    return false;
}

RefitBvh buildRefitBvh(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices) {
    RefitBvh out;
    const size_t triangles = indices.size() / 3;
    if (triangles == 0) return out;
    std::vector<tinybvh::bvhvec4> corners;
    corners.reserve(triangles * 3);
    std::vector<size_t> real; // triangles with three different corners
    for (size_t t = 0; t < triangles; ++t)
        if (indices[t * 3] != indices[t * 3 + 1] || indices[t * 3] != indices[t * 3 + 2]) real.push_back(t);
    for (size_t t = 0, spare = 0; t < triangles; ++t) {
        // Every triangle stays (one that is flat in this pose may not be in the next); odd corners build as the origin.
        // Empty ones (one vertex three times: room for a mesh to grow) are placed where a real triangle is, one
        // after another, so they spread over the tree instead of piling into one leaf; refits leave them out.
        const bool empty = indices[t * 3] == indices[t * 3 + 1] && indices[t * 3] == indices[t * 3 + 2];
        const size_t from = empty && !real.empty() ? real[spare++ % real.size()] : t;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t i = indices[from * 3 + k];
            glm::vec3 p = i < positions.size() ? positions[i] : glm::vec3(0.0f);
            if (!finite(p)) p = glm::vec3(0.0f);
            corners.emplace_back(p.x, p.y, p.z, 0.0f);
        }
    }
    tinybvh::tinybvh_set_fatal_error_handler(&throwFatal);
    tinybvh::BVH bvh;
    try {
        bvh.Build(corners.data(), static_cast<uint32_t>(triangles));
    } catch (const std::runtime_error&) {
        return RefitBvh{};
    }
    out.nodes.resize(size_t(bvh.usedNodes) * 2);
    for (uint32_t n = 0; n < bvh.usedNodes; ++n) {
        const auto& node = bvh.bvhNode[n];
        out.nodes[static_cast<size_t>(n) * 2] = glm::vec4(node.aabbMin.x, node.aabbMin.y, node.aabbMin.z, asFloat(node.leftFirst));
        out.nodes[n * 2 + 1] = glm::vec4(node.aabbMax.x, node.aabbMax.y, node.aabbMax.z, asFloat(node.triCount));
    }
    out.prims.assign(bvh.primIdx, bvh.primIdx + bvh.idxCount);
    // Depth of every reachable node (node 1 is tinybvh's unused slot), the root first.
    std::vector<std::vector<uint32_t>> byDepth;
    std::vector<std::pair<uint32_t, uint32_t>> todo{ { 0u, 0u } };
    while (!todo.empty()) {
        const auto [n, depth] = todo.back();
        todo.pop_back();
        if (byDepth.size() <= depth) byDepth.resize(depth + 1);
        byDepth[depth].push_back(n);
        if (bvh.bvhNode[n].triCount == 0) {
            todo.push_back({ bvh.bvhNode[n].leftFirst, depth + 1 });
            todo.push_back({ bvh.bvhNode[n].leftFirst + 1, depth + 1 });
        }
    }
    for (const std::vector<uint32_t>& level : byDepth) {
        out.levels.push_back(static_cast<uint32_t>(out.order.size()));
        out.order.insert(out.order.end(), level.begin(), level.end());
    }
    out.levels.push_back(static_cast<uint32_t>(out.order.size()));
    out.lo = glm::vec3(out.nodes[0]);
    out.hi = glm::vec3(out.nodes[1]);
    return out;
}

void refitBvh(RefitBvh& bvh, const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices) {
    if (bvh.levels.size() < 2) return;
    auto vertex = [&](uint32_t tri, int k) {
        const uint32_t i = indices[tri * 3 + static_cast<uint32_t>(k)];
        return i < positions.size() ? positions[i] : glm::vec3(0.0f);
    };
    for (size_t d = bvh.levels.size() - 1; d-- > 0;) {
        for (uint32_t i = bvh.levels[d]; i < bvh.levels[d + 1]; ++i) {
            const uint32_t n = bvh.order[i];
            const uint32_t leftFirst = asUint(bvh.nodes[static_cast<size_t>(n) * 2].w), count = asUint(bvh.nodes[n * 2 + 1].w);
            glm::vec3 lo(1e30f), hi(-1e30f);
            if (count > 0) {
                for (uint32_t t = 0; t < count; ++t) {
                    const uint32_t tri = bvh.prims[leftFirst + t];
                    if (indices[static_cast<size_t>(tri) * 3] == indices[tri * 3 + 1] && indices[static_cast<size_t>(tri) * 3] == indices[tri * 3 + 2]) continue; // empty
                    for (int k = 0; k < 3; ++k) {
                        const glm::vec3 p = vertex(tri, k);
                        lo = glm::min(lo, p);
                        hi = glm::max(hi, p);
                    }
                }
            } else {
                lo = glm::min(glm::vec3(bvh.nodes[static_cast<size_t>(leftFirst) * 2]), glm::vec3(bvh.nodes[(static_cast<size_t>(leftFirst) + 1) * 2]));
                hi = glm::max(glm::vec3(bvh.nodes[leftFirst * 2 + 1]), glm::vec3(bvh.nodes[(leftFirst + 1) * 2 + 1]));
            }
            bvh.nodes[static_cast<size_t>(n) * 2] = glm::vec4(lo, bvh.nodes[static_cast<size_t>(n) * 2].w);
            bvh.nodes[n * 2 + 1] = glm::vec4(hi, bvh.nodes[n * 2 + 1].w);
        }
    }
    bvh.lo = glm::vec3(bvh.nodes[0]);
    bvh.hi = glm::vec3(bvh.nodes[1]);
}

bool refitBvhOccluded(const RefitBvh& bvh, const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices,
                      const glm::vec3& o, const glm::vec3& d, float tMax) {
    if (bvh.nodes.empty()) return false;
    const glm::vec3 rd = safeRcp(d);
    constexpr int kStack = 64;
    uint32_t stack[kStack];
    int stackPtr = 0;
    uint32_t n = 0;
    if (!hitsBox(o, rd, tMax, glm::vec3(bvh.nodes[0]), glm::vec3(bvh.nodes[1]))) return false;
    for (;;) {
        const uint32_t leftFirst = asUint(bvh.nodes[static_cast<size_t>(n) * 2].w), count = asUint(bvh.nodes[n * 2 + 1].w);
        if (count > 0) {
            for (uint32_t t = 0; t < count; ++t) {
                const uint32_t tri = bvh.prims[leftFirst + t];
                const glm::vec3 a = positions[indices[static_cast<size_t>(tri) * 3]], b = positions[indices[tri * 3 + 1]], c = positions[indices[tri * 3 + 2]];
                if (hitsTriangle(o, d, tMax, a, b, c)) return true;
            }
        } else {
            const bool l = hitsBox(o, rd, tMax, glm::vec3(bvh.nodes[static_cast<size_t>(leftFirst) * 2]), glm::vec3(bvh.nodes[leftFirst * 2 + 1]));
            const bool r = hitsBox(o, rd, tMax, glm::vec3(bvh.nodes[(static_cast<size_t>(leftFirst) + 1) * 2]), glm::vec3(bvh.nodes[(leftFirst + 1) * 2 + 1]));
            if (l && r) {
                if (stackPtr == kStack) return true;
                stack[stackPtr++] = leftFirst + 1;
            }
            if (l || r) {
                n = l ? leftFirst : leftFirst + 1;
                continue;
            }
        }
        if (stackPtr == 0) break;
        n = stack[--stackPtr];
    }
    return false;
}

void sunAxes(const glm::vec3& towardsSun, glm::vec3& u, glm::vec3& v, glm::vec3& s) {
    s = glm::length(towardsSun) > 0.0f ? glm::normalize(towardsSun) : glm::vec3(0, 1, 0);
    const glm::vec3 up = std::abs(s.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    u = glm::normalize(glm::cross(up, s));
    v = glm::cross(s, u);
}

SunGrid buildSunGrid(const std::vector<std::pair<glm::vec3, glm::vec3>>& bounds, const glm::vec3& towardsSun, const glm::vec3& centre,
                     float radius, uint32_t size) {
    SunGrid g;
    sunAxes(towardsSun, g.u, g.v, g.s);
    g.size = std::max(1u, size);
    radius = std::max(radius, 1.0f);
    g.cell = 2.0f * radius / static_cast<float>(g.size);
    g.u0 = glm::dot(centre, g.u) - radius;
    g.v0 = glm::dot(centre, g.v) - radius;
    const uint32_t cellCount = g.size * g.size;
    const uint32_t bigCells = std::max(1u, cellCount / 8);
    // Each instance's cell rectangle (or none), then a counting sort into the cells.
    struct Rect { int x0, y0, x1, y1; };
    std::vector<Rect> rects(bounds.size(), Rect{ 0, 0, -1, -1 });
    std::vector<uint32_t> everywhere;
    std::vector<uint32_t> counts(cellCount, 0);
    const float limit = static_cast<float>(g.size) - 1.0f;
    for (size_t i = 0; i < bounds.size(); ++i) {
        const auto& [lo, hi] = bounds[i];
        if (!finite(lo) || !finite(hi) || lo.x > hi.x) continue;
        float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 p(c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z);
            const float pu = glm::dot(p, g.u), pv = glm::dot(p, g.v);
            u0 = std::min(u0, pu); u1 = std::max(u1, pu); v0 = std::min(v0, pv); v1 = std::max(v1, pv);
        }
        const float x0 = (u0 - g.u0) / g.cell, x1 = (u1 - g.u0) / g.cell, y0 = (v0 - g.v0) / g.cell, y1 = (v1 - g.v0) / g.cell;
        if (x1 < 0.0f || y1 < 0.0f || x0 > limit + 1.0f || y0 > limit + 1.0f) continue; // no ray in the grid can meet it
        Rect r{ static_cast<int>(std::clamp(std::floor(x0), 0.0f, limit)), static_cast<int>(std::clamp(std::floor(y0), 0.0f, limit)),
                static_cast<int>(std::clamp(std::floor(x1), 0.0f, limit)), static_cast<int>(std::clamp(std::floor(y1), 0.0f, limit)) };
        const uint32_t covered = static_cast<uint32_t>((r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1));
        if (covered > bigCells) {
            everywhere.push_back(static_cast<uint32_t>(i));
            continue;
        }
        rects[i] = r;
        for (int y = r.y0; y <= r.y1; ++y)
            for (int x = r.x0; x <= r.x1; ++x) ++counts[static_cast<uint32_t>(y) * g.size + static_cast<uint32_t>(x)];
    }
    g.cells.resize(size_t(cellCount) * 2);
    uint32_t total = 0;
    for (uint32_t c = 0; c < cellCount; ++c) {
        g.cells[static_cast<size_t>(c) * 2] = total;
        g.cells[c * 2 + 1] = 0;
        total += counts[c];
    }
    g.entries.resize(total + everywhere.size());
    for (size_t i = 0; i < rects.size(); ++i) {
        const Rect& r = rects[i];
        for (int y = r.y0; y <= r.y1; ++y)
            for (int x = r.x0; x <= r.x1; ++x) {
                const uint32_t c = static_cast<uint32_t>(y) * g.size + static_cast<uint32_t>(x);
                g.entries[g.cells[static_cast<size_t>(c) * 2] + g.cells[c * 2 + 1]++] = static_cast<uint32_t>(i);
            }
    }
    g.everywhereFirst = total;
    g.everywhereCount = static_cast<uint32_t>(everywhere.size());
    std::copy(everywhere.begin(), everywhere.end(), g.entries.begin() + total);
    return g;
}

void sunGridCandidates(const SunGrid& g, const glm::vec3& p, std::vector<uint32_t>& out) {
    out.clear();
    const float x = std::floor((glm::dot(p, g.u) - g.u0) / g.cell), y = std::floor((glm::dot(p, g.v) - g.v0) / g.cell);
    if (x >= 0.0f && y >= 0.0f && x < static_cast<float>(g.size) && y < static_cast<float>(g.size)) {
        const uint32_t c = static_cast<uint32_t>(y) * g.size + static_cast<uint32_t>(x);
        out.insert(out.end(), g.entries.begin() + g.cells[static_cast<size_t>(c) * 2], g.entries.begin() + g.cells[static_cast<size_t>(c) * 2] + g.cells[c * 2 + 1]);
    }
    out.insert(out.end(), g.entries.begin() + g.everywhereFirst, g.entries.begin() + g.everywhereFirst + g.everywhereCount);
}

} // namespace khy
