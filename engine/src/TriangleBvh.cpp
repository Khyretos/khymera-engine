#include "khy/TriangleBvh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace khy {

namespace {

float area(const glm::vec3& lo, const glm::vec3& hi) {
    const glm::vec3 d = glm::max(hi - lo, glm::vec3(0.0f));
    return 2.0f * (d.x * d.y + d.y * d.z + d.z * d.x);
}

constexpr int kBins = 12;
constexpr uint32_t kLeaf = 4;

} // namespace

void TriangleBvh::build(std::vector<glm::vec3> corners) {
    m_corners = std::move(corners);
    m_corners.resize(m_corners.size() / 3 * 3);
    m_nodes.clear();
    m_order.clear();
    const uint32_t n = static_cast<uint32_t>(m_corners.size() / 3);
    if (n == 0) return;
    std::vector<glm::vec3> lo(n), hi(n), centre(n);
    for (uint32_t t = 0; t < n; ++t) {
        const glm::vec3 &a = m_corners[static_cast<size_t>(t) * 3], &b = m_corners[t * 3 + 1], &c = m_corners[t * 3 + 2];
        lo[t] = glm::min(a, glm::min(b, c));
        hi[t] = glm::max(a, glm::max(b, c));
        centre[t] = (lo[t] + hi[t]) * 0.5f;
    }
    m_order.resize(n);
    for (uint32_t t = 0; t < n; ++t) m_order[t] = t;
    m_nodes.reserve(size_t(n) * 2);
    m_nodes.push_back({});
    // Each entry: a node to fill with triangles [first, first + count) of m_order.
    struct Job { uint32_t node, first, count; };
    std::vector<Job> jobs{ { 0, 0, n } };
    while (!jobs.empty()) {
        const Job job = jobs.back();
        jobs.pop_back();
        glm::vec3 nlo(std::numeric_limits<float>::max()), nhi(-std::numeric_limits<float>::max());
        glm::vec3 clo = nlo, chi = nhi;
        for (uint32_t i = job.first; i < job.first + job.count; ++i) {
            const uint32_t t = m_order[i];
            nlo = glm::min(nlo, lo[t]);
            nhi = glm::max(nhi, hi[t]);
            clo = glm::min(clo, centre[t]);
            chi = glm::max(chi, centre[t]);
        }
        m_nodes[job.node].lo = nlo;
        m_nodes[job.node].hi = nhi;
        // The best split over 12 bins on each axis, by the surface area heuristic.
        int bestAxis = -1, bestBin = 0;
        float bestCost = float(job.count) * area(nlo, nhi);
        if (job.count > kLeaf)
            for (int axis = 0; axis < 3; ++axis) {
                const float extent = chi[axis] - clo[axis];
                if (extent <= 1e-6f) continue;
                std::array<glm::vec3, kBins> blo, bhi;
                std::array<uint32_t, kBins> bcount{};
                blo.fill(glm::vec3(std::numeric_limits<float>::max()));
                bhi.fill(glm::vec3(-std::numeric_limits<float>::max()));
                for (uint32_t i = job.first; i < job.first + job.count; ++i) {
                    const uint32_t t = m_order[i];
                    const int b = std::min(kBins - 1, int((centre[t][axis] - clo[axis]) / extent * kBins));
                    ++bcount[size_t(b)];
                    blo[size_t(b)] = glm::min(blo[size_t(b)], lo[t]);
                    bhi[size_t(b)] = glm::max(bhi[size_t(b)], hi[t]);
                }
                std::array<float, kBins> leftArea{}, rightArea{};
                std::array<uint32_t, kBins> leftCount{}, rightCount{};
                glm::vec3 l0(std::numeric_limits<float>::max()), l1(-std::numeric_limits<float>::max());
                uint32_t c = 0;
                for (int b = 0; b < kBins; ++b) {
                    c += bcount[size_t(b)];
                    if (bcount[size_t(b)]) {
                        l0 = glm::min(l0, blo[size_t(b)]);
                        l1 = glm::max(l1, bhi[size_t(b)]);
                    }
                    leftCount[size_t(b)] = c;
                    leftArea[size_t(b)] = c ? area(l0, l1) : 0.0f;
                }
                l0 = glm::vec3(std::numeric_limits<float>::max());
                l1 = glm::vec3(-std::numeric_limits<float>::max());
                c = 0;
                for (int b = kBins - 1; b >= 0; --b) {
                    c += bcount[size_t(b)];
                    if (bcount[size_t(b)]) {
                        l0 = glm::min(l0, blo[size_t(b)]);
                        l1 = glm::max(l1, bhi[size_t(b)]);
                    }
                    rightCount[size_t(b)] = c;
                    rightArea[size_t(b)] = c ? area(l0, l1) : 0.0f;
                }
                for (int b = 0; b < kBins - 1; ++b) {
                    if (!leftCount[size_t(b)] || !rightCount[size_t(b) + 1]) continue;
                    const float cost = float(leftCount[size_t(b)]) * leftArea[size_t(b)] + float(rightCount[size_t(b) + 1]) * rightArea[size_t(b) + 1];
                    if (cost < bestCost) {
                        bestCost = cost;
                        bestAxis = axis;
                        bestBin = b;
                    }
                }
            }
        if (bestAxis < 0) {
            m_nodes[job.node].first = job.first;
            m_nodes[job.node].count = job.count;
            continue;
        }
        const float extent = chi[bestAxis] - clo[bestAxis];
        const auto mid = std::partition(m_order.begin() + job.first, m_order.begin() + job.first + job.count, [&](uint32_t t) {
            return std::min(kBins - 1, int((centre[t][bestAxis] - clo[bestAxis]) / extent * kBins)) <= bestBin;
        });
        const uint32_t leftCount = static_cast<uint32_t>(mid - (m_order.begin() + job.first));
        const uint32_t left = static_cast<uint32_t>(m_nodes.size());
        m_nodes.push_back({});
        m_nodes.push_back({});
        m_nodes[job.node].first = left;
        m_nodes[job.node].count = 0;
        jobs.push_back({ left, job.first, leftCount });
        jobs.push_back({ left + 1, job.first + leftCount, job.count - leftCount });
    }
}

TriangleBvh::Hit TriangleBvh::intersect(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const {
    Hit best;
    if (m_nodes.empty()) return best;
    const glm::vec3 inv(1.0f / (std::abs(dir.x) > 1e-12f ? dir.x : 1e-12f), 1.0f / (std::abs(dir.y) > 1e-12f ? dir.y : 1e-12f),
                        1.0f / (std::abs(dir.z) > 1e-12f ? dir.z : 1e-12f));
    float tMax = maxDistance;
    auto boxHit = [&](const Node& nd) {
        const glm::vec3 t0 = (nd.lo - origin) * inv, t1 = (nd.hi - origin) * inv;
        const glm::vec3 tn = glm::min(t0, t1), tf = glm::max(t0, t1);
        const float enter = std::max(std::max(tn.x, tn.y), std::max(tn.z, 0.0f));
        const float leave = std::min(std::min(tf.x, tf.y), std::min(tf.z, tMax));
        return enter <= leave ? enter : std::numeric_limits<float>::max();
    };
    uint32_t stack[128];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node& nd = m_nodes[stack[--top]];
        if (boxHit(nd) == std::numeric_limits<float>::max()) continue;
        if (nd.count > 0) {
            for (uint32_t i = nd.first; i < nd.first + nd.count; ++i) {
                const uint32_t t = m_order[i];
                const glm::vec3 &a = m_corners[static_cast<size_t>(t) * 3], &b = m_corners[t * 3 + 1], &c = m_corners[t * 3 + 2];
                const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(dir, e2);
                const float det = glm::dot(e1, p);
                if (std::abs(det) < 1e-12f) continue;
                const float invDet = 1.0f / det;
                const glm::vec3 s = origin - a;
                const float u = glm::dot(s, p) * invDet;
                if (u < 0.0f || u > 1.0f) continue;
                const glm::vec3 q = glm::cross(s, e1);
                const float v = glm::dot(dir, q) * invDet;
                if (v < 0.0f || u + v > 1.0f) continue;
                const float dist = glm::dot(e2, q) * invDet;
                if (dist <= 1e-5f || dist >= tMax) continue;
                tMax = dist;
                best.hit = true;
                best.distance = dist;
                best.triangle = t;
                best.barycentric = { u, v };
                glm::vec3 nrm = glm::cross(e1, e2);
                const float len = glm::length(nrm);
                nrm = len > 0.0f ? nrm / len : glm::vec3(0, 1, 0);
                best.front = glm::dot(nrm, dir) < 0.0f;
                best.normal = best.front ? nrm : -nrm;
            }
            continue;
        }
        // Nearer child last, so it is tested first.
        const Node& l = m_nodes[nd.first];
        const Node& r = m_nodes[nd.first + 1];
        const float dl = boxHit(l), dr = boxHit(r);
        if (top + 2 > 128) continue; // can't happen with a binned build of sane input; never overflow
        if (dl < dr) {
            if (dr != std::numeric_limits<float>::max()) stack[top++] = nd.first + 1;
            if (dl != std::numeric_limits<float>::max()) stack[top++] = nd.first;
        } else {
            if (dl != std::numeric_limits<float>::max()) stack[top++] = nd.first;
            if (dr != std::numeric_limits<float>::max()) stack[top++] = nd.first + 1;
        }
    }
    return best;
}

void TriangleBvh::overlapping(const glm::vec3& lo, const glm::vec3& hi, std::vector<uint32_t>& out) const {
    out.clear();
    if (m_nodes.empty()) return;
    std::vector<uint32_t> stack{ 0 }; // grows as deep as the tree is
    while (!stack.empty()) {
        const Node& nd = m_nodes[stack.back()];
        stack.pop_back();
        if (glm::any(glm::lessThan(nd.hi, lo)) || glm::any(glm::greaterThan(nd.lo, hi))) continue;
        if (nd.count > 0) {
            for (uint32_t i = nd.first; i < nd.first + nd.count; ++i) {
                const uint32_t t = m_order[i];
                const glm::vec3 &a = m_corners[size_t(t) * 3], &b = m_corners[size_t(t) * 3 + 1], &c = m_corners[size_t(t) * 3 + 2];
                const glm::vec3 tlo = glm::min(a, glm::min(b, c)), thi = glm::max(a, glm::max(b, c));
                if (!glm::any(glm::lessThan(thi, lo)) && !glm::any(glm::greaterThan(tlo, hi))) out.push_back(t);
            }
            continue;
        }
        stack.push_back(nd.first);
        stack.push_back(nd.first + 1);
    }
    std::sort(out.begin(), out.end());
}

} // namespace khy
