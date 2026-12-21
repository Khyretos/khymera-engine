#include "khy/DistanceMap.h"
#include "khy/SolidGrid.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

namespace khy {
namespace {

// Closest point on a triangle (Ericson, "Real-Time Collision Detection", 5.1.5).
glm::vec3 closestOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float den = 1.0f / (va + vb + vc);
    return a + ab * (vb * den) + ac * (vc * den);
}

// Ray against triangle (Moeller and Trumbore 1997): true and the distance when it hits farther than `after`.
bool rayTriangle(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float after, float& t) {
    const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
    const float det = glm::dot(e1, p);
    if (std::fabs(det) < 1e-12f) return false;
    const float inv = 1.0f / det;
    const glm::vec3 s = o - a;
    const float u = glm::dot(s, p) * inv;
    if (u < 0 || u > 1) return false;
    const glm::vec3 q = glm::cross(s, e1);
    const float v = glm::dot(d, q) * inv;
    if (v < 0 || u + v > 1) return false;
    t = glm::dot(e2, q) * inv;
    return t > after;
}

// The faces in a tree of boxes (split at the median of the longest side), for the two questions the bake asks of
// every cell: the nearest face, and how many faces a ray crosses.
struct FaceTree {
    struct Node {
        glm::vec3 lo{0.0f}, hi{0.0f};
        int left = -1, first = 0, count = 0; // leaf: count > 0; else its children are left and left + 1
    };
    const std::vector<glm::vec3>& pos;
    const std::vector<uint32_t>& tri;
    std::vector<Node> nodes;
    std::vector<int> order;

    FaceTree(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) : pos(points), tri(indices) {
        order.resize(indices.size() / 3);
        for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
        nodes.reserve(order.size() * 2 + 1);
        nodes.push_back({});
        nodes[0].count = int(order.size());
        split(0);
        for (int n = int(nodes.size()) - 1; n >= 0; --n) { // children come after their parent: one pass backwards fits every box
            Node& nd = nodes[size_t(n)];
            if (nd.count > 0) {
                nd.lo = glm::vec3(1e30f);
                nd.hi = glm::vec3(-1e30f);
                for (int i = nd.first; i < nd.first + nd.count; ++i)
                    for (size_t c = 0; c < 3; ++c) {
                        const glm::vec3& p = corner(order[size_t(i)], c);
                        nd.lo = glm::min(nd.lo, p);
                        nd.hi = glm::max(nd.hi, p);
                    }
            } else {
                nd.lo = glm::min(nodes[size_t(nd.left)].lo, nodes[size_t(nd.left) + 1].lo);
                nd.hi = glm::max(nodes[size_t(nd.left)].hi, nodes[size_t(nd.left) + 1].hi);
            }
        }
    }
    const glm::vec3& corner(int face, size_t c) const { return pos[tri[size_t(face) * 3 + c]]; }
    glm::vec3 centre(int face) const { return (corner(face, 0) + corner(face, 1) + corner(face, 2)) * (1.0f / 3.0f); }
    void split(int n) {
        const int first = nodes[size_t(n)].first, count = nodes[size_t(n)].count;
        if (count <= 4) return;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int i = first; i < first + count; ++i) {
            const glm::vec3 c = centre(order[size_t(i)]);
            lo = glm::min(lo, c);
            hi = glm::max(hi, c);
        }
        const glm::vec3 ext = hi - lo;
        const int axis = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
        const int mid = first + count / 2;
        std::nth_element(order.begin() + first, order.begin() + mid, order.begin() + first + count,
                         [&](int a, int b) { return centre(a)[axis] < centre(b)[axis]; });
        const int l = int(nodes.size());
        nodes.push_back({});
        nodes.push_back({});
        nodes[size_t(l)].first = first;
        nodes[size_t(l)].count = mid - first;
        nodes[size_t(l) + 1].first = mid;
        nodes[size_t(l) + 1].count = first + count - mid;
        nodes[size_t(n)].left = l;
        nodes[size_t(n)].count = 0;
        split(l);
        split(l + 1);
    }
    float nearest(const glm::vec3& p) const {
        int face = -1;
        return nearest(p, face);
    }
    // The nearest face too (G815: its winding says which side of it `p` is on).
    float nearest(const glm::vec3& p, int& face) const {
        float best = 1e30f;
        face = -1;
        int stack[64], sp = 0;
        stack[sp++] = 0;
        while (sp) {
            const Node& n = nodes[size_t(stack[--sp])];
            const glm::vec3 dq = glm::clamp(p, n.lo, n.hi) - p;
            if (glm::dot(dq, dq) > best) continue;
            if (n.count > 0) {
                for (int i = n.first; i < n.first + n.count; ++i) {
                    const int f = order[size_t(i)];
                    const glm::vec3 d = closestOnTriangle(p, corner(f, 0), corner(f, 1), corner(f, 2)) - p;
                    if (glm::dot(d, d) < best) {
                        best = glm::dot(d, d);
                        face = f;
                    }
                }
            } else if (sp + 2 <= 64) {
                stack[sp++] = n.left;
                stack[sp++] = n.left + 1;
            }
        }
        return std::sqrt(best);
    }
    // How many faces the ray from `o` along `d` crosses: odd means `o` is inside a closed mesh.
    int crossings(const glm::vec3& o, const glm::vec3& d) const {
        const glm::vec3 inv(1.0f / d.x, 1.0f / d.y, 1.0f / d.z);
        int found = 0, stack[64], sp = 0;
        stack[sp++] = 0;
        while (sp) {
            const Node& n = nodes[size_t(stack[--sp])];
            float t0 = 0.0f, t1 = 1e30f;
            for (int a = 0; a < 3; ++a) {
                float x0 = (n.lo[a] - o[a]) * inv[a], x1 = (n.hi[a] - o[a]) * inv[a];
                if (x0 > x1) std::swap(x0, x1);
                t0 = std::max(t0, x0);
                t1 = std::min(t1, x1);
            }
            if (t0 > t1) continue;
            if (n.count > 0) {
                for (int i = n.first; i < n.first + n.count; ++i) {
                    const int f = order[size_t(i)];
                    float t = 0.0f;
                    found += rayTriangle(o, d, corner(f, 0), corner(f, 1), corner(f, 2), 0.0f, t) ? 1 : 0;
                }
            } else if (sp + 2 <= 64) {
                stack[sp++] = n.left;
                stack[sp++] = n.left + 1;
            }
        }
        return found;
    }
};

} // namespace

DistanceMap DistanceMap::bake(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, int cells, float padding) {
    DistanceMap map;
    if (points.empty() || indices.size() < 3) return map;
    for (uint32_t i : indices)
        if (i >= points.size()) return map;
    const int n = std::clamp(cells, 8, 128);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const float size = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}) + 2.0f * std::max(padding, 0.0f);
    map.m_n = n;
    map.m_cell = size / float(n - 1);
    map.m_inv = 1.0f / map.m_cell;
    map.m_lo = (lo + hi) * 0.5f - glm::vec3(size * 0.5f);
    map.m_d.resize(size_t(n) * size_t(n) * size_t(n));
    const FaceTree tree(points, indices);
    // G815 (SHAPE-1): a mesh that is not closed (an open Synty piece, parts pushed through each other) has no inside the rays can
    // count: it is filled from the outside on a fine grid (khy::SolidGrid) instead. Near the faces, in the grid's shell, the nearest
    // face's winding says the side (Synty faces are wound outward).
    if (!SolidGrid::watertight(points, indices)) {
        const SolidGrid solid = SolidGrid::build(points, indices, size / 128.0f, /*closeGaps=*/1, /*maxCells=*/128, /*closeBottom=*/true);
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const glm::vec3 p = map.m_lo + glm::vec3(float(x), float(y), float(z)) * map.m_cell;
                    int f = -1;
                    const float d = tree.nearest(p, f);
                    bool inside = false;
                    switch (solid.at(p)) {
                    case SolidGrid::Inside: inside = true; break;
                    case SolidGrid::Outside: inside = false; break;
                    case SolidGrid::Shell:
                        if (f >= 0) {
                            const glm::vec3 a = tree.corner(f, 0), nrm = glm::cross(tree.corner(f, 1) - a, tree.corner(f, 2) - a);
                            inside = glm::dot(p - closestOnTriangle(p, a, tree.corner(f, 1), tree.corner(f, 2)), nrm) < 0.0f;
                        }
                        break;
                    }
                    map.m_d[khy::toIndex((z * n + y) * n + x)] = inside ? -d : d;
                }
        return map;
    }
    // Closed, but made of more than one piece: pieces pushed through each other cross twice where they overlap, so the rays call
    // the overlap outside. What the fill shuts in counts as inside too (G815).
    SolidGrid overlap;
    if (SolidGrid::pieces(indices, points.size()) > 1) overlap = SolidGrid::build(points, indices, size / 128.0f, 0, 128);
    // Inside or outside by counting crossings along three rays that line up with nothing, majority wins: one ray
    // alone can graze an edge and count it twice.
    const glm::vec3 rays[3] = {glm::normalize(glm::vec3(0.577f, 0.61f, 0.543f)), glm::normalize(glm::vec3(-0.71f, 0.33f, 0.62f)),
                               glm::normalize(glm::vec3(0.29f, -0.81f, -0.51f))};
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 p = map.m_lo + glm::vec3(float(x), float(y), float(z)) * map.m_cell;
                const float d = tree.nearest(p);
                int inside = 0;
                for (const glm::vec3& r : rays) inside += tree.crossings(p, r) & 1;
                if (inside < 2 && !overlap.empty() && overlap.at(p) == SolidGrid::Inside) inside = 2;
                map.m_d[khy::toIndex((z * n + y) * n + x)] = inside >= 2 ? -d : d;
            }
    return map;
}

bool DistanceMap::sample(const glm::vec3& p, float& distance) const {
    if (m_d.empty()) return false;
    const float fx = (p.x - m_lo.x) * m_inv, fy = (p.y - m_lo.y) * m_inv, fz = (p.z - m_lo.z) * m_inv;
    const float top = float(m_n - 1);
    if (!(fx >= 0 && fy >= 0 && fz >= 0 && fx < top && fy < top && fz < top)) return false;
    const int x = int(fx), y = int(fy), z = int(fz);
    const float tx = fx - float(x), ty = fy - float(y), tz = fz - float(z);
    const float* b = &m_d[khy::toIndex((z * m_n + y) * m_n + x)];
    const float* c = b + size_t(m_n) * size_t(m_n);
    const float x00 = b[0] + (b[1] - b[0]) * tx, x10 = b[m_n] + (b[m_n + 1] - b[m_n]) * tx;
    const float x01 = c[0] + (c[1] - c[0]) * tx, x11 = c[m_n] + (c[m_n + 1] - c[m_n]) * tx;
    const float y0 = x00 + (x10 - x00) * ty, y1 = x01 + (x11 - x01) * ty;
    distance = y0 + (y1 - y0) * tz;
    return true;
}

bool DistanceMap::sample(const glm::vec3& p, float& distance, glm::vec3& out) const {
    if (m_d.empty()) return false;
    const float fx = (p.x - m_lo.x) * m_inv, fy = (p.y - m_lo.y) * m_inv, fz = (p.z - m_lo.z) * m_inv;
    const float top = float(m_n - 1);
    if (!(fx >= 0 && fy >= 0 && fz >= 0 && fx < top && fy < top && fz < top)) return false;
    const int x = int(fx), y = int(fy), z = int(fz);
    const float tx = fx - float(x), ty = fy - float(y), tz = fz - float(z);
    const float* b = &m_d[khy::toIndex((z * m_n + y) * m_n + x)];
    const float* c = b + size_t(m_n) * size_t(m_n);
    const float c000 = b[0], c100 = b[1], c010 = b[m_n], c110 = b[m_n + 1];
    const float c001 = c[0], c101 = c[1], c011 = c[m_n], c111 = c[m_n + 1];
    const float x00 = c000 + (c100 - c000) * tx, x10 = c010 + (c110 - c010) * tx;
    const float x01 = c001 + (c101 - c001) * tx, x11 = c011 + (c111 - c011) * tx;
    const float y0 = x00 + (x10 - x00) * ty, y1 = x01 + (x11 - x01) * ty;
    distance = y0 + (y1 - y0) * tz;
    // The blend's slope along each axis (per cell; the length is normalised away).
    const float dx0 = (c100 - c000) + ((c110 - c010) - (c100 - c000)) * ty;
    const float dx1 = (c101 - c001) + ((c111 - c011) - (c101 - c001)) * ty;
    const glm::vec3 g(dx0 + (dx1 - dx0) * tz, (x10 - x00) + ((x11 - x01) - (x10 - x00)) * tz, y1 - y0);
    const float l = glm::length(g);
    out = l > 0.0f ? g / l : glm::vec3(0.0f, 1.0f, 0.0f);
    return true;
}

int DistanceMap::dent(const glm::vec3& centre, float radius) {
    if (m_d.empty() || radius <= 0.0f) return 0;
    // A cell changes where radius - |p - centre| is more than its distance: within the ball, and deeper inside the
    // model as far beyond the ball as the cell is deep.
    const float reach = radius + deepest();
    const glm::ivec3 lo = glm::clamp(glm::ivec3(glm::floor((centre - glm::vec3(reach) - m_lo) * m_inv)), glm::ivec3(0), glm::ivec3(m_n - 1));
    const glm::ivec3 hi = glm::clamp(glm::ivec3(glm::ceil((centre + glm::vec3(reach) - m_lo) * m_inv)), glm::ivec3(0), glm::ivec3(m_n - 1));
    int changed = 0;
    for (int z = lo.z; z <= hi.z; ++z)
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::vec3 p = m_lo + glm::vec3(float(x), float(y), float(z)) * m_cell;
                const float cut = radius - glm::length(p - centre);
                float& d = m_d[(size_t(z) * size_t(m_n) + size_t(y)) * size_t(m_n) + size_t(x)];
                if (cut > d) {
                    if (d <= -m_deepest + 1e-6f) m_deepest = -1.0f; // the deepest spot itself is cut: looked for again when asked
                    d = cut;
                    ++changed;
                }
            }
    return changed;
}

float DistanceMap::deepest() const {
    if (m_deepest >= 0.0f) return m_deepest; // kept: a dent only ever makes cells shallower
    float least = 0.0f;
    for (float d : m_d) least = std::min(least, d);
    m_deepest = -least;
    return m_deepest;
}

glm::vec3 DistanceMap::wayOut(const glm::vec3& p) const {
    glm::vec3 g(0.0f);
    for (int k = 0; k < 3; ++k) {
        glm::vec3 h(0.0f);
        h[k] = m_cell * 0.5f;
        float a = 0.0f, b = 0.0f;
        if (sample(p + h, a) && sample(p - h, b)) g[k] = a - b;
    }
    const float l = glm::length(g);
    return l > 0.0f ? g / l : glm::vec3(0.0f, 1.0f, 0.0f);
}

bool DistanceMap::closed(const std::vector<uint32_t>& indices) {
    if (indices.size() < 12 || indices.size() % 3 != 0) return false;
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t i = 0; i + 2 < indices.size(); i += 3)
        for (size_t j = 0; j < 3; ++j) ++edges[std::minmax(indices[i + j], indices[i + (j + 1) % 3])];
    for (const auto& [edge, uses] : edges)
        if (uses != 2) return false;
    return true;
}

float DistanceMap::volume(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    double sum = 0.0;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        if (indices[i] >= points.size() || indices[i + 1] >= points.size() || indices[i + 2] >= points.size()) return 0.0f;
        const glm::dvec3 a(points[indices[i]]), b(points[indices[i + 1]]), c(points[indices[i + 2]]);
        sum += glm::dot(a, glm::cross(b, c));
    }
    return float(sum / 6.0);
}

std::vector<glm::vec3> DistanceMap::shellPoints(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float spacing) {
    std::vector<glm::vec3> out = points;
    if (spacing <= 0.0f) return out;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        if (indices[i] >= points.size() || indices[i + 1] >= points.size() || indices[i + 2] >= points.size()) continue;
        const glm::vec3 a = points[indices[i]], b = points[indices[i + 1]], c = points[indices[i + 2]];
        const int n = std::min(64, int(std::ceil(std::max({glm::length(b - a), glm::length(c - b), glm::length(a - c)}) / spacing)));
        for (int u = 0; u <= n; ++u)
            for (int v = 0; u + v <= n; ++v) {
                if ((u == 0 && v == 0) || (u == n && v == 0) || (u == 0 && v == n)) continue; // the corners are points already
                // An edge belongs to two faces: each takes about half of its points.
                if ((u == 0 || v == 0 || u + v == n) && ((u + v + int(i / 3)) % 2) != 0) continue;
                out.push_back(a + (b - a) * (float(u) / float(n)) + (c - a) * (float(v) / float(n)));
            }
    }
    return out;
}

float DistanceMap::deepestInside(const std::vector<glm::vec3>& pointsA, const glm::mat4& placeA, const DistanceMap& mapB, const glm::mat4& placeB) {
    if (mapB.empty()) return 0.0f;
    const glm::mat4 aInB = glm::inverse(placeB) * placeA;
    float deepest = 0.0f;
    for (const glm::vec3& p : pointsA) {
        float d = 0.0f;
        if (mapB.sample(glm::vec3(aInB * glm::vec4(p, 1.0f)), d)) deepest = std::max(deepest, -d);
    }
    return deepest;
}

bool clothWayOutFromOneRead(const char* setting) {
    return !(setting && std::strcmp(setting, "old") == 0);
}

} // namespace khy
