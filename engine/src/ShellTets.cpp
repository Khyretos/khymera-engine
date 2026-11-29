// ShellTets (kke/ShellTets.h): a hollow thing's wall as prisms of tets, cut into flat Voronoi pieces on its surface.
#include "kke/ShellTets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <unordered_map>

namespace kke {

namespace {

// Points closer than this (a share of the size) are the same point.
struct Welder {
    float step = 1e-5f;
    std::unordered_map<uint64_t, uint32_t> at;
    std::vector<glm::vec3>* out = nullptr;
    uint32_t add(const glm::vec3& p) {
        const glm::ivec3 q(glm::round(p / step));
        const uint64_t key = (uint64_t(uint32_t(q.x) & 0x1fffffu) << 42) | (uint64_t(uint32_t(q.y) & 0x1fffffu) << 21) | uint64_t(uint32_t(q.z) & 0x1fffffu);
        const auto [it, fresh] = at.emplace(key, uint32_t(out->size()));
        if (fresh) out->push_back(p);
        return it->second;
    }
};

float signedVolume(const std::vector<glm::vec3>& v, const std::array<uint32_t, 4>& t) {
    return glm::dot(v[t[1]] - v[t[0]], glm::cross(v[t[2]] - v[t[0]], v[t[3]] - v[t[0]])) / 6.0f;
}

} // namespace

ShellCut shellTets(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float thickness, float pieceSize,
                   size_t maxPieces, uint32_t seed) {
    ShellCut cut;
    if (indices.size() < 3 || points.empty()) return cut;
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const float size = std::max(glm::length(hi - lo), 1e-3f);
    pieceSize = std::max(pieceSize, 0.01f);
    thickness = std::max(thickness, 1e-4f);
    // Fine triangles about a third of a piece wide, at most ~8000 of them.
    float longest = 0.0f;
    size_t tris = 0;
    for (size_t i = 0; i + 2 < indices.size(); i += 3, ++tris)
        for (int e = 0; e < 3; ++e) longest = std::max(longest, glm::length(points[indices[i + size_t(e)]] - points[indices[i + size_t((e + 1) % 3)]]));
    const int cap = std::max(1, int(std::sqrt(8000.0 / double(std::max<size_t>(tris, 1)))));
    const int n = std::clamp(int(std::ceil(longest / (pieceSize / 3.0f))), 1, cap);
    std::vector<glm::vec3> surface;
    Welder weld;
    weld.step = size * 1e-5f;
    weld.out = &surface;
    std::vector<std::array<uint32_t, 3>> fine;
    std::vector<uint32_t> row, next;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const glm::vec3 a = points[indices[i]], b = points[indices[i + 1]], c = points[indices[i + 2]];
        if (glm::length(glm::cross(b - a, c - a)) < 1e-10f) continue;
        // Rows of the barycentric grid: P(u, v) = a + (b - a) u/n + (c - a) v/n.
        auto at = [&](int u, int v) { return weld.add(a + (b - a) * (float(u) / float(n)) + (c - a) * (float(v) / float(n))); };
        row.clear();
        for (int u = 0; u <= n; ++u) row.push_back(at(u, 0));
        for (int v = 1; v <= n; ++v) {
            next.clear();
            for (int u = 0; u <= n - v; ++u) next.push_back(at(u, v));
            for (int u = 0; u < n - v + 1; ++u) {
                fine.push_back({ row[size_t(u)], row[size_t(u) + 1], next[size_t(u)] });
                if (u + 1 < n - v + 1) fine.push_back({ row[size_t(u) + 1], next[size_t(u) + 1], next[size_t(u)] });
            }
            row.swap(next);
        }
    }
    if (fine.empty()) return cut;
    // Normals per point (area-weighted), and each point's twin pushed in by the thickness.
    const size_t count = surface.size();
    std::vector<glm::vec3> normal(count, glm::vec3(0.0f));
    for (const auto& t : fine) {
        const glm::vec3 nrm = glm::cross(surface[t[1]] - surface[t[0]], surface[t[2]] - surface[t[0]]);
        for (uint32_t k : t) normal[k] += nrm;
    }
    cut.mesh.vertices = surface;
    cut.mesh.vertices.reserve(count * 2);
    for (size_t k = 0; k < count; ++k) {
        const float len = glm::length(normal[k]);
        const glm::vec3 nrm = len > 1e-12f ? normal[k] / len : glm::vec3(0.0f, 1.0f, 0.0f);
        cut.mesh.vertices.push_back(surface[k] - nrm * thickness);
    }
    // Seeds: farthest-point sampling over the fine triangles' middles.
    std::vector<glm::vec3> mid(fine.size());
    float area = 0.0f;
    for (size_t t = 0; t < fine.size(); ++t) {
        mid[t] = (surface[fine[t][0]] + surface[fine[t][1]] + surface[fine[t][2]]) / 3.0f;
        area += 0.5f * glm::length(glm::cross(surface[fine[t][1]] - surface[fine[t][0]], surface[fine[t][2]] - surface[fine[t][0]]));
    }
    const size_t want = std::clamp<size_t>(size_t(std::lround(area / (pieceSize * pieceSize))), 2, std::max<size_t>(maxPieces, 2));
    std::vector<glm::vec3> seeds;
    std::vector<float> far(fine.size(), std::numeric_limits<float>::max());
    size_t pick = size_t(seed * 2654435761u) % fine.size();
    while (seeds.size() < std::min(want, fine.size())) {
        seeds.push_back(mid[pick]);
        size_t best = 0;
        for (size_t t = 0; t < fine.size(); ++t) {
            far[t] = std::min(far[t], glm::dot(mid[t] - seeds.back(), mid[t] - seeds.back()));
            if (far[t] > far[best]) best = t;
        }
        if (far[best] <= 0.0f) break;
        pick = best;
    }
    std::vector<uint32_t> piece(fine.size(), 0);
    for (size_t t = 0; t < fine.size(); ++t) {
        float best = std::numeric_limits<float>::max();
        for (size_t s = 0; s < seeds.size(); ++s) {
            const float d = glm::dot(mid[t] - seeds[s], mid[t] - seeds[s]);
            if (d < best) {
                best = d;
                piece[t] = uint32_t(s);
            }
        }
    }
    // Smooth the borders: a triangle whose neighbours (by shared side) mostly belong to another piece joins it.
    std::map<std::pair<uint32_t, uint32_t>, std::vector<uint32_t>> sides;
    for (size_t t = 0; t < fine.size(); ++t)
        for (int e = 0; e < 3; ++e) {
            uint32_t a = fine[t][size_t(e)], b = fine[t][size_t((e + 1) % 3)];
            if (a > b) std::swap(a, b);
            sides[{ a, b }].push_back(uint32_t(t));
        }
    std::vector<std::array<uint32_t, 3>> near(fine.size(), { UINT32_MAX, UINT32_MAX, UINT32_MAX });
    std::vector<int> nearCount(fine.size(), 0);
    for (const auto& [side, ts] : sides)
        if (ts.size() == 2)
            for (int k = 0; k < 2; ++k) {
                const uint32_t t = ts[size_t(k)];
                if (nearCount[t] < 3) near[t][size_t(nearCount[t]++)] = ts[size_t(1 - k)];
            }
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<uint32_t> was = piece;
        for (size_t t = 0; t < fine.size(); ++t) {
            if (nearCount[t] < 2) continue;
            for (int k = 0; k < nearCount[t]; ++k) {
                const uint32_t other = was[near[t][size_t(k)]];
                if (other == was[t]) continue;
                int same = 0;
                for (int j = 0; j < nearCount[t]; ++j) same += was[near[t][size_t(j)]] == other;
                if (same >= 2) piece[t] = other;
            }
        }
    }
    // Each fine triangle a prism of three tets, split the same way on every shared face (Dompierre et al. 1999:
    // turn the prism so its lowest-numbered corner is first, then the quad facing it picks the split).
    static constexpr int kTurn[6][6] = { { 0, 1, 2, 3, 4, 5 }, { 1, 2, 0, 4, 5, 3 }, { 2, 0, 1, 5, 3, 4 },
                                         { 3, 5, 4, 0, 2, 1 }, { 4, 3, 5, 1, 0, 2 }, { 5, 4, 3, 2, 1, 0 } };
    const uint32_t inner = uint32_t(count);
    for (size_t t = 0; t < fine.size(); ++t) {
        const std::array<uint32_t, 6> p = { fine[t][0], fine[t][1], fine[t][2], fine[t][0] + inner, fine[t][1] + inner, fine[t][2] + inner };
        const int first = int(std::min_element(p.begin(), p.end()) - p.begin());
        std::array<uint32_t, 6> v{};
        for (int k = 0; k < 6; ++k) v[size_t(k)] = p[size_t(kTurn[first][k])];
        std::array<std::array<uint32_t, 4>, 3> three;
        if (std::min(v[1], v[5]) < std::min(v[2], v[4]))
            three = { { { v[0], v[1], v[2], v[5] }, { v[0], v[1], v[5], v[4] }, { v[0], v[4], v[5], v[3] } } };
        else
            three = { { { v[0], v[1], v[2], v[4] }, { v[0], v[4], v[2], v[5] }, { v[0], v[4], v[5], v[3] } } };
        for (std::array<uint32_t, 4> tet : three) {
            const float vol = signedVolume(cut.mesh.vertices, tet);
            if (std::abs(vol) < 1e-14f) continue;
            if (vol < 0.0f) std::swap(tet[2], tet[3]);
            cut.mesh.tets.push_back(tet);
            cut.chunkOfTet.push_back(piece[t]);
        }
    }
    // Pieces numbered 0..k-1 by first use (a seed whose triangles all joined others leaves none).
    std::vector<uint32_t> renumber(seeds.size(), UINT32_MAX);
    for (uint32_t& c : cut.chunkOfTet) {
        if (renumber[c] == UINT32_MAX) renumber[c] = uint32_t(cut.pieces++);
        c = renumber[c];
    }
    return cut;
}

} // namespace kke
