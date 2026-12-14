#include "khy/SolidGrid.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

namespace khy {

SolidGrid SolidGrid::build(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float cell, int closeGaps, int maxCells,
                           bool closeBottom) {
    SolidGrid g;
    if (points.empty() || indices.size() < 3) return g;
    for (const uint32_t i : indices)
        if (i >= points.size()) return g;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const uint32_t i : indices) {
        lo = glm::min(lo, points[i]);
        hi = glm::max(hi, points[i]);
    }
    const float longest = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z});
    if (!(longest > 1e-6f)) return g;
    const int gaps = std::clamp(closeGaps, 0, 8);
    g.m_cell = std::max(cell, longest / float(std::max(8, maxCells)));
    const int pad = 1 + gaps; // free voxels all round, so the flood goes round the whole mesh
    g.m_lo = lo - glm::vec3(float(pad) * g.m_cell);
    g.m_n = glm::ivec3(glm::ceil((hi - lo) / g.m_cell)) + glm::ivec3(2 * pad + 1);
    g.m_s.assign(size_t(g.m_n.x) * size_t(g.m_n.y) * size_t(g.m_n.z), uint8_t(Outside));
    auto voxelOf = [&](const glm::vec3& p) {
        return glm::clamp(glm::ivec3(glm::floor((p - g.m_lo) / g.m_cell)), glm::ivec3(0), g.m_n - 1);
    };
    // The shell: each face sampled at under half a voxel, so the voxels it marks touch at least at an edge or corner, which
    // a flood that steps only along the axes cannot pass between.
    const float step = 0.45f * g.m_cell;
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const glm::vec3 a = points[indices[t]], b = points[indices[t + 1]], c = points[indices[t + 2]];
        const int nu = std::max(1, int(std::ceil(glm::length(b - a) / step))), nv = std::max(1, int(std::ceil(glm::length(c - a) / step)));
        const int nw = std::max(1, int(std::ceil(glm::length(c - b) / step)));
        const int n = std::max({nu, nv, nw});
        for (int i = 0; i <= n; ++i)
            for (int j = 0; i + j <= n; ++j) {
                const float u = float(i) / float(n), v = float(j) / float(n);
                const glm::ivec3 q = voxelOf(a + (b - a) * u + (c - a) * v);
                g.m_s[g.index(q.x, q.y, q.z)] = Shell;
            }
    }
    const std::vector<uint8_t> shell = g.m_s;
    // The floor: the lowest layer the faces reach is shut all over for the flood (given back after it, below).
    int floorY = -1;
    if (closeBottom) {
        for (int y = 0; y < g.m_n.y && floorY < 0; ++y)
            for (int z = 0; z < g.m_n.z && floorY < 0; ++z)
                for (int x = 0; x < g.m_n.x; ++x)
                    if (shell[g.index(x, y, z)] == Shell) {
                        floorY = y;
                        break;
                    }
        if (floorY >= 0)
            for (int z = 0; z < g.m_n.z; ++z)
                for (int x = 0; x < g.m_n.x; ++x) g.m_s[g.index(x, floorY, z)] = Shell;
    }
    // Grown by closeGaps voxels (holes that narrow shut), the flood, then the outside grown back over the growth.
    for (int k = 0; k < gaps; ++k) {
        const std::vector<uint8_t> was = g.m_s;
        for (int z = 0; z < g.m_n.z; ++z)
            for (int y = 0; y < g.m_n.y; ++y)
                for (int x = 0; x < g.m_n.x; ++x) {
                    if (was[g.index(x, y, z)] != Outside) continue;
                    const int nb[6][3] = {{x - 1, y, z}, {x + 1, y, z}, {x, y - 1, z}, {x, y + 1, z}, {x, y, z - 1}, {x, y, z + 1}};
                    for (const auto& q : nb)
                        if (q[0] >= 0 && q[1] >= 0 && q[2] >= 0 && q[0] < g.m_n.x && q[1] < g.m_n.y && q[2] < g.m_n.z &&
                            was[g.index(q[0], q[1], q[2])] == Shell) {
                            g.m_s[g.index(x, y, z)] = Shell;
                            break;
                        }
                }
    }
    // The flood: every free voxel reached from the border is outside (2 marks it reached; the rest of the free ones are shut in).
    std::vector<uint8_t> reached(g.m_s.size(), 0);
    std::vector<int> stack;
    auto push = [&](int x, int y, int z) {
        if (x < 0 || y < 0 || z < 0 || x >= g.m_n.x || y >= g.m_n.y || z >= g.m_n.z) return;
        const size_t i = g.index(x, y, z);
        if (reached[i] || g.m_s[i] != Outside) return;
        reached[i] = 1;
        stack.push_back(x);
        stack.push_back(y);
        stack.push_back(z);
    };
    for (int z = 0; z < g.m_n.z; ++z)
        for (int y = 0; y < g.m_n.y; ++y) {
            push(0, y, z);
            push(g.m_n.x - 1, y, z);
        }
    for (int z = 0; z < g.m_n.z; ++z)
        for (int x = 0; x < g.m_n.x; ++x) {
            push(x, 0, z);
            push(x, g.m_n.y - 1, z);
        }
    for (int y = 0; y < g.m_n.y; ++y)
        for (int x = 0; x < g.m_n.x; ++x) {
            push(x, y, 0);
            push(x, y, g.m_n.z - 1);
        }
    while (!stack.empty()) {
        const int z = stack.back();
        stack.pop_back();
        const int y = stack.back();
        stack.pop_back();
        const int x = stack.back();
        stack.pop_back();
        push(x - 1, y, z);
        push(x + 1, y, z);
        push(x, y - 1, z);
        push(x, y + 1, z);
        push(x, y, z - 1);
        push(x, y, z + 1);
    }
    for (size_t i = 0; i < g.m_s.size(); ++i)
        if (g.m_s[i] == Outside && !reached[i]) g.m_s[i] = Inside;
    // The floor given back: where the faces shut something in above it, it is that solid's base; elsewhere it is outside.
    if (floorY >= 0)
        for (int z = 0; z < g.m_n.z; ++z)
            for (int x = 0; x < g.m_n.x; ++x) {
                const size_t i = g.index(x, floorY, z);
                if (shell[i] == Shell) continue;
                // Over it: past the voxels closeGaps grew off the floor itself (still Shell here, given back below; gate 21:
                // looking only one voxel up, an open crate's whole floor read as outside under its grown layer).
                int y = floorY + 1;
                while (y < g.m_n.y && g.m_s[g.index(x, y, z)] == Shell && shell[g.index(x, y, z)] != Shell) ++y;
                const bool under = y < g.m_n.y && g.m_s[g.index(x, y, z)] == Inside;
                g.m_s[i] = under ? Inside : Outside;
            }
    // The growth given back: a grown voxel (not a face's own) with the outside beside it is outside again, closeGaps times.
    for (int k = 0; k < gaps; ++k) {
        const std::vector<uint8_t> was = g.m_s;
        for (int z = 0; z < g.m_n.z; ++z)
            for (int y = 0; y < g.m_n.y; ++y)
                for (int x = 0; x < g.m_n.x; ++x) {
                    const size_t i = g.index(x, y, z);
                    if (was[i] != Shell || shell[i] == Shell) continue;
                    const int nb[6][3] = {{x - 1, y, z}, {x + 1, y, z}, {x, y - 1, z}, {x, y + 1, z}, {x, y, z - 1}, {x, y, z + 1}};
                    for (const auto& q : nb)
                        if (q[0] >= 0 && q[1] >= 0 && q[2] >= 0 && q[0] < g.m_n.x && q[1] < g.m_n.y && q[2] < g.m_n.z &&
                            was[g.index(q[0], q[1], q[2])] == Outside) {
                            g.m_s[i] = Outside;
                            break;
                        }
                }
    }
    // What growth is left (it closed a hole, or lies between the faces) is solid.
    for (size_t i = 0; i < g.m_s.size(); ++i)
        if (g.m_s[i] == Shell && shell[i] != Shell) g.m_s[i] = Inside;
    return g;
}

SolidGrid::State SolidGrid::at(const glm::vec3& p) const {
    if (m_s.empty()) return Outside;
    const glm::ivec3 q = glm::ivec3(glm::floor((p - m_lo) / m_cell));
    if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= m_n.x || q.y >= m_n.y || q.z >= m_n.z) return Outside;
    return State(m_s[index(q.x, q.y, q.z)]);
}

size_t SolidGrid::count(State s) const {
    return size_t(std::count(m_s.begin(), m_s.end(), uint8_t(s)));
}

float SolidGrid::volume() const {
    return (float(count(Inside)) + 0.5f * float(count(Shell))) * m_cell * m_cell * m_cell;
}

bool SolidGrid::watertight(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    if (indices.size() < 12) return false;
    // Corners at the same place to 0.1 mm are one corner.
    std::map<std::tuple<long long, long long, long long>, uint32_t> id;
    std::vector<uint32_t> weld(points.size());
    for (size_t i = 0; i < points.size(); ++i) {
        const auto key = std::make_tuple(std::llround(double(points[i].x) * 1e4), std::llround(double(points[i].y) * 1e4),
                                         std::llround(double(points[i].z) * 1e4));
        weld[i] = id.emplace(key, uint32_t(id.size())).first->second;
    }
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t t = 0; t + 2 < indices.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            if (indices[t + size_t(e)] >= points.size() || indices[t + size_t((e + 1) % 3)] >= points.size()) return false;
            uint32_t a = weld[indices[t + size_t(e)]], b = weld[indices[t + size_t((e + 1) % 3)]];
            if (a == b) continue; // a face with two corners at one place: no edge
            if (a > b) std::swap(a, b);
            ++edges[{a, b}];
        }
    // Every edge between an even number of faces: two for each closed piece that has it (two closed boxes side by side share the
    // edges of their touching faces: four; gate 18, ShapeFit.TwoBoxesSideBySideAreMoreThanOnePart read them as open).
    for (const auto& e : edges)
        if (e.second % 2 != 0) return false;
    return !edges.empty();
}

size_t SolidGrid::pieces(const std::vector<uint32_t>& indices, size_t pointCount) {
    std::vector<uint32_t> up(pointCount);
    for (size_t i = 0; i < up.size(); ++i) up[i] = uint32_t(i);
    auto root = [&](uint32_t a) {
        while (up[a] != a) a = up[a] = up[up[a]];
        return a;
    };
    for (const uint32_t i : indices)
        if (i >= pointCount) return 0;
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const uint32_t a = root(indices[t]);
        up[root(indices[t + 1])] = a;
        up[root(indices[t + 2])] = root(indices[t]);
    }
    std::vector<uint8_t> used(pointCount, 0);
    for (const uint32_t i : indices) used[i] = 1;
    size_t n = 0;
    for (size_t i = 0; i < up.size(); ++i) n += used[i] && root(uint32_t(i)) == i ? 1 : 0;
    return n;
}

} // namespace khy
