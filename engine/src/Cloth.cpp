// Credit: see khy/Cloth.h.
#include "khy/Cloth.h"

#include "khy/Index.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cstring>
#include <map>
#include <unordered_map>
#include <tuple>
#include <cmath>

namespace khy {

namespace {

// Behaviour first (what it weighs, how it stretches, bends and meets the
// air), then the look. Stiffness values are dimensionless softness (see
// Fabric): 0 = as stiff as the solver can make it.
Fabric make(const char* name, float density, float stretch, float shear, float bend, float damping, float friction,
            float thickness, float maxStretch, glm::vec3 color, float roughness, float sheen, int weave, float weaveScale,
            float fuzz, float specular) {
    Fabric f;
    f.name = name;
    f.density = density;
    f.stretch = stretch;
    f.shear = shear;
    f.bend = bend;
    f.damping = damping;
    f.friction = friction;
    f.thickness = thickness;
    f.maxStretch = maxStretch;
    f.color = color;
    f.roughness = roughness;
    f.sheenColor = glm::mix(color, glm::vec3(1.0f), 0.6f);
    f.sheen = sheen;
    f.weave = weave;
    f.weaveScale = weaveScale;
    f.fuzz = fuzz;
    f.specular = specular;
    return f;
}

} // namespace

Fabric clothFabric(const std::string& name) {
    //            name       kg/m2  stretch shear  bend   damp  fric  thick   tether colour                       rough sheen weave scale fuzz spec
    if (name == "silk")    return make("silk",    0.06f, 0.0f,  0.5f,  400.0f, 0.03f, 0.25f, 0.004f, 1.03f, {0.72f, 0.08f, 0.14f}, 0.32f, 0.25f, 2, 140.0f, 0.0f, 0.9f);
    if (name == "satin")   return make("satin",   0.09f, 0.0f,  0.4f,  200.0f, 0.04f, 0.25f, 0.004f, 1.03f, {0.9f, 0.84f, 0.62f},  0.28f, 0.2f,  2, 120.0f, 0.0f, 1.0f);
    if (name == "linen")   return make("linen",   0.2f,  0.0f,  0.1f,  15.0f,  0.1f,  0.55f, 0.006f, 1.03f, {0.83f, 0.77f, 0.64f}, 0.9f,  0.25f, 0, 70.0f,  0.1f, 0.2f);
    if (name == "denim")   return make("denim",   0.45f, 0.0f,  0.05f, 2.0f,   0.15f, 0.65f, 0.008f, 1.02f, {0.16f, 0.25f, 0.45f}, 0.9f,  0.15f, 1, 90.0f,  0.1f, 0.15f);
    if (name == "wool")    return make("wool",    0.35f, 0.08f, 0.6f,  12.0f,  0.25f, 0.85f, 0.016f, 1.12f, {0.64f, 0.52f, 0.44f}, 0.95f, 0.8f,  3, 45.0f,  0.85f, 0.05f);
    if (name == "fleece")  return make("fleece",  0.25f, 0.05f, 0.5f,  20.0f,  0.25f, 0.8f,  0.013f, 1.08f, {0.3f, 0.52f, 0.36f},  0.95f, 0.9f,  0, 60.0f,  1.0f, 0.05f);
    if (name == "leather") return make("leather", 0.9f,  0.0f,  0.02f, 0.6f,   0.2f,  0.7f,  0.006f, 1.01f, {0.36f, 0.2f, 0.11f},  0.55f, 0.05f, 5, 30.0f,  0.0f, 0.4f);
    if (name == "canvas")  return make("canvas",  0.35f, 0.0f,  0.05f, 3.0f,   0.15f, 0.7f,  0.007f, 1.02f, {0.72f, 0.66f, 0.5f},  0.95f, 0.1f,  0, 40.0f,  0.05f, 0.1f);
    if (name == "net")     return make("net",     0.03f, 0.02f, 8.0f,  60.0f,  0.08f, 0.5f,  0.005f, 1.05f, {0.92f, 0.92f, 0.9f},  0.8f,  0.1f,  4, 1.0f,   0.0f, 0.2f);
    if (name == "rubber")  return make("rubber",  1.0f,  2.0f,  2.0f,  5.0f,   0.05f, 0.95f, 0.006f, 1.6f,  {0.12f, 0.12f, 0.13f}, 0.6f,  0.0f,  5, 30.0f,  0.0f, 0.5f);
    return make("cotton", 0.15f, 0.0f, 0.2f, 25.0f, 0.1f, 0.5f, 0.006f, 1.03f, {0.84f, 0.85f, 0.88f}, 0.85f, 0.3f, 0, 80.0f, 0.15f, 0.2f);
}

std::vector<std::string> clothFabricNames() {
    return { "silk", "satin", "cotton", "linen", "denim", "wool", "fleece", "leather", "canvas", "net", "rubber" };
}

ClothMesh clothGrid(const glm::vec3& center, float width, float height, int columns, int rows, const glm::vec3& right, const glm::vec3& down) {
    ClothMesh m;
    columns = std::max(columns, 2);
    rows = std::max(rows, 2);
    m.columns = columns;
    m.rows = rows;
    const glm::vec3 r = glm::normalize(right), d = glm::normalize(down);
    const glm::vec3 origin = center - r * (width * 0.5f) - d * (height * 0.5f);
    m.positions.reserve(toIndex(columns * rows));
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < columns; ++x) {
            const float u = width * float(x) / float(columns - 1), v = height * float(y) / float(rows - 1);
            m.positions.push_back(origin + r * u + d * v);
            m.uvs.emplace_back(u, v); // metres: the weave is threads per metre
        }
    for (int y = 0; y + 1 < rows; ++y)
        for (int x = 0; x + 1 < columns; ++x) {
            const uint32_t a = static_cast<uint32_t>(y * columns + x), b = a + 1, c = a + static_cast<uint32_t>(columns), e = c + 1;
            // Alternate the diagonal so the cloth has no preferred fold direction.
            if ((x + y) % 2 == 0) m.indices.insert(m.indices.end(), { a, c, b, b, c, e });
            else m.indices.insert(m.indices.end(), { a, c, e, a, e, b });
        }
    return m;
}

ClothMesh clothPillow(const glm::vec3& center, const glm::vec3& half, float spacing) {
    ClothMesh m;
    const glm::ivec3 n = glm::max(glm::ivec3(glm::round(2.0f * half / std::max(spacing, 1e-3f))), glm::ivec3(2));
    std::map<std::tuple<int, int, int>, uint32_t> index;
    auto vertex = [&](int i, int j, int k) {
        const auto key = std::make_tuple(i, j, k);
        if (const auto it = index.find(key); it != index.end()) return it->second;
        const glm::vec3 t = glm::vec3(i, j, k) / glm::vec3(n);
        const uint32_t v = uint32_t(m.positions.size());
        m.positions.push_back(center - half + 2.0f * half * t);
        index.emplace(key, v);
        return v;
    };
    // Each side: its axis, which end, and two in-plane axes whose cross is outwards.
    for (int axis = 0; axis < 3; ++axis)
        for (int end = 0; end < 2; ++end) {
            int ua = (axis + 1) % 3, va = (axis + 2) % 3;
            if (end == 0) std::swap(ua, va);
            for (int a = 0; a < n[ua]; ++a)
                for (int b = 0; b < n[va]; ++b) {
                    uint32_t q[4];
                    for (int c = 0; c < 4; ++c) {
                        glm::ivec3 g(0);
                        g[axis] = end ? n[axis] : 0;
                        g[ua] = a + (c == 1 || c == 2 ? 1 : 0);
                        g[va] = b + (c >= 2 ? 1 : 0);
                        q[c] = vertex(g.x, g.y, g.z);
                    }
                    if ((a + b) % 2 == 0) m.indices.insert(m.indices.end(), { q[0], q[1], q[2], q[0], q[2], q[3] });
                    else m.indices.insert(m.indices.end(), { q[0], q[1], q[3], q[1], q[2], q[3] });
                }
        }
    // The weave: each vertex's place on the box, unrolled roughly.
    m.uvs.resize(m.positions.size());
    for (size_t i = 0; i < m.positions.size(); ++i) {
        const glm::vec3 d = m.positions[i] - center;
        m.uvs[i] = glm::vec2(d.x + d.y, d.z + d.y);
    }
    return m;
}

ClothMesh clothNet(const glm::vec3& center, float width, float height, int columns, int rows, const glm::vec3& right, const glm::vec3& down) {
    ClothMesh m = clothGrid(center, width, height, columns, rows, right, down);
    // Threads along every row and column; the triangles stay (Jolt builds
    // the bend and shear constraints from them) but aren't drawn.
    for (int y = 0; y < m.rows; ++y)
        for (int x = 0; x < m.columns; ++x) {
            const uint32_t a = clothGridIndex(m, x, y);
            if (x + 1 < m.columns) m.lines.insert(m.lines.end(), { a, a + 1 });
            if (y + 1 < m.rows) m.lines.insert(m.lines.end(), { a, a + static_cast<uint32_t>(m.columns) });
        }
    return m;
}

void clothNormals(const std::vector<glm::vec3>& p, const std::vector<uint32_t>& idx, std::vector<glm::vec3>& n) {
    n.assign(p.size(), glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
        const glm::vec3 f = glm::cross(p[b] - p[a], p[c] - p[a]); // area weighted
        n[a] += f;
        n[b] += f;
        n[c] += f;
    }
    for (glm::vec3& v : n) {
        const float len = glm::length(v);
        v = len > 1e-12f ? v / len : glm::vec3(0.0f, 1.0f, 0.0f);
    }
}

void clothSmooth(const std::vector<glm::vec3>& p, const std::vector<glm::vec3>& nrm, const std::vector<glm::vec2>& uv, const std::vector<uint32_t>& idx, int level,
                 ClothDrawMesh& out) {
    const int L = std::clamp(level, 1, 8);
    const size_t tris = idx.size() / 3;
    const size_t per = size_t((L + 1) * (L + 2) / 2);
    out.positions.resize(tris * per);
    out.normals.resize(tris * per);
    out.uvs.resize(uv.size() == p.size() ? tris * per : 0);
    out.indices.resize(tris * size_t(L * L) * 3);
    for (size_t t = 0; t < tris; ++t) {
        const uint32_t i1 = idx[t * 3], i2 = idx[t * 3 + 1], i3 = idx[t * 3 + 2];
        const glm::vec3 &P1 = p[i1], &P2 = p[i2], &P3 = p[i3];
        const glm::vec3 &N1 = nrm[i1], &N2 = nrm[i2], &N3 = nrm[i3];
        // The cubic Bezier triangle's control points (an edge's two depend
        // only on that edge, so neighbours agree along it).
        auto edge = [](const glm::vec3& a, const glm::vec3& b, const glm::vec3& na) { return (2.0f * a + b - glm::dot(b - a, na) * na) / 3.0f; };
        const glm::vec3 b210 = edge(P1, P2, N1), b120 = edge(P2, P1, N2), b021 = edge(P2, P3, N2);
        const glm::vec3 b012 = edge(P3, P2, N3), b102 = edge(P3, P1, N3), b201 = edge(P1, P3, N1);
        const glm::vec3 e = (b210 + b120 + b021 + b012 + b102 + b201) / 6.0f;
        const glm::vec3 b111 = e + (e - (P1 + P2 + P3) / 3.0f) * 0.5f;
        // The normal, quadratic: it can turn back on itself along an edge (an S).
        auto mid = [](const glm::vec3& a, const glm::vec3& b, const glm::vec3& na, const glm::vec3& nb) {
            const glm::vec3 d = b - a;
            const float dd = glm::dot(d, d);
            const glm::vec3 m = na + nb - (dd > 1e-20f ? 2.0f * glm::dot(d, na + nb) / dd : 0.0f) * d;
            const float l = glm::length(m);
            return l > 1e-12f ? m / l : glm::normalize(na + nb + glm::vec3(0.0f, 1e-6f, 0.0f));
        };
        const glm::vec3 n110 = mid(P1, P2, N1, N2), n011 = mid(P2, P3, N2, N3), n101 = mid(P3, P1, N3, N1);
        const size_t base = t * per;
        size_t k = base;
        for (int r = 0; r <= L; ++r)
            for (int c = 0; c <= L - r; ++c, ++k) {
                const float u = float(c) / float(L), v = float(r) / float(L), w = 1.0f - u - v; // weights of P2, P3, P1
                out.positions[k] = P1 * (w * w * w) + P2 * (u * u * u) + P3 * (v * v * v) + b210 * (3.0f * w * w * u) + b120 * (3.0f * w * u * u) +
                                   b201 * (3.0f * w * w * v) + b021 * (3.0f * u * u * v) + b102 * (3.0f * w * v * v) + b012 * (3.0f * u * v * v) +
                                   b111 * (6.0f * w * u * v);
                const glm::vec3 n = N1 * (w * w) + N2 * (u * u) + N3 * (v * v) + n110 * (w * u) + n011 * (u * v) + n101 * (w * v);
                const float nl = glm::length(n);
                out.normals[k] = nl > 1e-12f ? n / nl : N1;
                if (!out.uvs.empty()) out.uvs[k] = uv[i1] * w + uv[i2] * u + uv[i3] * v;
            }
        // Rows of small triangles, wound as the big one.
        auto at = [&](int r, int c) { return uint32_t(base + size_t(r * (L + 1) - r * (r - 1) / 2 + c)); };
        size_t q = t * size_t(L * L) * 3;
        for (int r = 0; r < L; ++r)
            for (int c = 0; c < L - r; ++c) {
                out.indices[q++] = at(r, c);
                out.indices[q++] = at(r, c + 1);
                out.indices[q++] = at(r + 1, c);
                if (c + 1 < L - r) {
                    out.indices[q++] = at(r, c + 1);
                    out.indices[q++] = at(r + 1, c + 1);
                    out.indices[q++] = at(r + 1, c);
                }
            }
    }
}

void clothBorder(const std::vector<glm::vec3>& pos, const std::vector<uint32_t>& idx, std::vector<uint32_t>& border) {
    // Vertices at the same place (within a hundredth of a millimetre) are
    // one: clothSmooth gives each triangle its own, equal along shared
    // edges up to rounding. Then an edge used once is on the border.
    constexpr float kCell = 1e-5f;
    struct Key {
        int x, y, z;
        bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct Hash {
        size_t operator()(const Key& k) const { return size_t(uint32_t(k.x) * 73856093u ^ uint32_t(k.y) * 19349663u ^ uint32_t(k.z) * 83492791u); }
    };
    std::unordered_map<Key, uint32_t, Hash> at;
    at.reserve(pos.size());
    std::vector<uint32_t> one(pos.size());
    for (size_t i = 0; i < pos.size(); ++i) {
        const glm::vec3 q = pos[i] / kCell;
        const Key k{ int(std::lround(q.x)), int(std::lround(q.y)), int(std::lround(q.z)) };
        one[i] = uint32_t(i);
        bool found = false;
        for (int dx = -1; dx <= 1 && !found; ++dx)
            for (int dy = -1; dy <= 1 && !found; ++dy)
                for (int dz = -1; dz <= 1 && !found; ++dz) {
                    const auto it = at.find(Key{ k.x + dx, k.y + dy, k.z + dz });
                    if (it != at.end() && glm::all(glm::lessThanEqual(glm::abs(pos[it->second] - pos[i]), glm::vec3(kCell)))) {
                        one[i] = it->second;
                        found = true;
                    }
                }
        if (!found) at.emplace(k, uint32_t(i));
    }
    std::unordered_map<uint64_t, uint32_t> uses;
    uses.reserve(idx.size());
    auto key = [&](uint32_t a, uint32_t b) {
        a = one[a];
        b = one[b];
        return (uint64_t(std::min(a, b)) << 32) | std::max(a, b);
    };
    for (size_t t = 0; t + 2 < idx.size(); t += 3)
        for (size_t k = 0; k < 3; ++k) ++uses[key(idx[t + k], idx[t + (k + 1) % 3])];
    border.clear();
    for (size_t t = 0; t + 2 < idx.size(); t += 3)
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t a = idx[t + k], b = idx[t + (k + 1) % 3];
            if (uses[key(a, b)] == 1) {
                border.push_back(a);
                border.push_back(b);
            }
        }
}

void clothShell(ClothDrawMesh& m, float offset, const std::vector<uint32_t>& border) {
    const size_t n = m.positions.size();
    const uint32_t back = uint32_t(n);
    m.positions.resize(2 * n);
    m.normals.resize(2 * n);
    if (m.uvs.size() == n) m.uvs.resize(2 * n);
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3 p = m.positions[i], nrm = m.normals[i];
        m.positions[i] = p + nrm * offset;
        m.positions[n + i] = p - nrm * offset;
        m.normals[n + i] = -nrm;
        if (m.uvs.size() == 2 * n) m.uvs[n + i] = m.uvs[i];
    }
    const size_t tris = m.indices.size();
    m.indices.reserve(2 * tris + 3 * border.size());
    for (size_t t = 0; t + 2 < tris; t += 3) {
        m.indices.push_back(back + m.indices[t]);
        m.indices.push_back(back + m.indices[t + 2]);
        m.indices.push_back(back + m.indices[t + 1]);
    }
    // The border: a strip from the front's edge to the back's, facing out.
    for (size_t e = 0; e + 1 < border.size(); e += 2) {
        const uint32_t a = border[e], b = border[e + 1];
        for (const uint32_t v : { b, a, back + a, b, back + a, back + b }) m.indices.push_back(v);
    }
}

} // namespace khy
