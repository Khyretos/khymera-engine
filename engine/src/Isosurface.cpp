// Credit: see kke/Isosurface.h.
// Isosurface (kke/Isosurface.h, docs/VOXELS.md, task 164): marching cubes,
// dual contouring, surface nets and greedy blocks over one chunk's points.
//
// Sources (learned from, reimplemented; no code or tables copied):
//   Lorensen, W. E. and Cline, H. E. 1987. Marching Cubes. SIGGRAPH.
//   Bourke, P. 1994. Polygonising a scalar field (the corner/edge numbering idea).
//   Ju, T., Losasso, F., Schaefer, S. and Warren, J. 2002. Dual Contouring of Hermite Data. SIGGRAPH.
//   Schaefer, S. and Warren, J. Dual Contouring: "The Secret Sauce" (mass-point bias).
//   Gibson, S. 1998. Constrained Elastic Surface Nets.
//   Lysenko, M. 2012. Meshing in a Minecraft game (0fps.net): greedy meshing.
#include "kke/Isosurface.h"
#include "kke/Index.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kke::voxel {

namespace {

constexpr int kB = kBlock;
constexpr int kB2 = kBlock * kBlock;

int cornerOf(int x, int y, int z) { return x | (y << 1) | (z << 2); }
glm::vec3 cornerPos(int k) { return { float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1) }; }

int edgeBetween(int a, int b) {
    const int diff = a ^ b;
    const int axis = diff == 1 ? 0 : (diff == 2 ? 1 : 2);
    const int lo = std::min(a, b);
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    const int j = ((lo >> u) & 1) | (((lo >> v) & 1) << 1);
    return axis * 4 + j;
}

// The table, built once from marching squares on each face of the cube.
std::vector<std::vector<uint8_t>> buildTable() {
    std::vector<std::vector<uint8_t>> table(256);
    for (int c = 0; c < 256; ++c) {
        auto solid = [c](int k) { return ((c >> k) & 1) != 0; };
        std::array<std::array<int, 2>, 12> link{};
        std::array<int, 12> links{};
        auto connect = [&](int a, int b) {
            link[size_t(a)][size_t(links[size_t(a)]++)] = b;
            link[size_t(b)][size_t(links[size_t(b)]++)] = a;
        };
        for (int axis = 0; axis < 3; ++axis)
            for (int side = 0; side < 2; ++side) {
                const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                std::array<int, 4> k{};
                const int cyc[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
                for (int i = 0; i < 4; ++i) {
                    int xyz[3] = { 0, 0, 0 };
                    xyz[axis] = side;
                    xyz[u] = cyc[i][0];
                    xyz[v] = cyc[i][1];
                    k[size_t(i)] = cornerOf(xyz[0], xyz[1], xyz[2]);
                }
                std::array<int, 4> e{};
                int crossings = 0;
                for (int i = 0; i < 4; ++i) {
                    e[size_t(i)] = edgeBetween(k[size_t(i)], k[size_t((i + 1) % 4)]);
                    if (solid(k[size_t(i)]) != solid(k[size_t((i + 1) % 4)])) ++crossings;
                }
                if (crossings == 2) {
                    int first = -1;
                    for (int i = 0; i < 4; ++i)
                        if (solid(k[size_t(i)]) != solid(k[size_t((i + 1) % 4)])) {
                            if (first < 0) first = e[size_t(i)];
                            else connect(first, e[size_t(i)]);
                        }
                } else if (crossings == 4) {
                    // Two solid corners across the face: each is cut off on its own (the same rule for
                    // both cubes that share the face, so they always agree).
                    for (int i = 0; i < 4; ++i)
                        if (solid(k[size_t(i)])) connect(e[size_t((i + 3) % 4)], e[size_t(i)]);
                }
            }
        // Each crossed edge is on two faces, so it has two links: the links make closed loops.
        std::array<bool, 12> seen{};
        for (int start = 0; start < 12; ++start) {
            if (links[size_t(start)] != 2 || seen[size_t(start)]) continue;
            std::vector<int> loop;
            int prev = -1, cur = start;
            while (!seen[size_t(cur)]) {
                seen[size_t(cur)] = true;
                loop.push_back(cur);
                const int next = link[size_t(cur)][0] != prev ? link[size_t(cur)][0] : link[size_t(cur)][1];
                prev = cur;
                cur = next;
            }
            // Wind it so the triangles face the air (counter-clockwise seen from outside the solid).
            glm::vec3 n(0.0f), out(0.0f);
            std::vector<glm::vec3> mid;
            for (int ed : loop) {
                int a = 0, b = 0;
                edgeCorners(ed, a, b);
                mid.push_back((cornerPos(a) + cornerPos(b)) * 0.5f);
                out += solid(a) ? cornerPos(b) - cornerPos(a) : cornerPos(a) - cornerPos(b);
            }
            for (size_t i = 0; i < mid.size(); ++i) n += glm::cross(mid[i], mid[(i + 1) % mid.size()]);
            if (glm::dot(n, out) < 0.0f) std::reverse(loop.begin(), loop.end());
            for (size_t i = 1; i + 1 < loop.size(); ++i) {
                table[size_t(c)].push_back(uint8_t(loop[0]));
                table[size_t(c)].push_back(uint8_t(loop[i]));
                table[size_t(c)].push_back(uint8_t(loop[i + 1]));
            }
        }
    }
    return table;
}

struct Ctx {
    const ChunkInput& in;
    ChunkMesh& out;
    glm::ivec3 base; // global point of block (0, 0, 0)
    int idx(int x, int y, int z) const { return (z * kB + y) * kB + x; }
    const Sample& s(int i) const { return in.samples[size_t(i)]; }
    glm::ivec3 global(int x, int y, int z) const { return base + glm::ivec3(x, y, z); }
    // A point given as a global grid point plus a fraction of a cell.
    glm::vec3 world(const glm::ivec3& point, const glm::vec3& frac) const { return in.origin + (glm::vec3(point) + frac) * in.cell; }
    glm::vec3 grad(int i) const {
        return { float(s(i + 1).d - s(i - 1).d), float(s(i + kB).d - s(i - kB).d), float(s(i + kB2).d - s(i - kB2).d) };
    }
    bool sharp(uint8_t m) const { return m > 0 && m <= in.materials.size() && in.materials[m - 1].sharp; }
};

glm::vec3 safeNormal(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

uint32_t addVertex(ChunkMesh& m, const glm::vec3& p, const glm::vec3& n, uint8_t mat) {
    m.positions.push_back(p);
    m.normals.push_back(n);
    m.materials.push_back(mat);
    return uint32_t(m.positions.size() - 1);
}

// The crossing on the edge from block point i along `axis`: how far along (0..1), which way
// out, what material. Positions are made from the point's global coordinates plus this
// fraction, so two chunks that share an edge get the very same float.
float crossing(const Ctx& c, int i, int axis, glm::vec3& normal, uint8_t& mat) {
    const int step = axis == 0 ? 1 : (axis == 1 ? kB : kB2);
    const int j = i + step;
    const float a = float(c.s(i).d), b = float(c.s(j).d);
    const float t = std::clamp(a / (a - b), 0.0f, 1.0f);
    normal = safeNormal(c.grad(i) * (1.0f - t) + c.grad(j) * t, glm::vec3(0, 1, 0));
    mat = c.s(i).d < 0 ? c.s(i).m : c.s(j).m;
    return t;
}

glm::ivec3 blockCoord(int i) { return { i % kB, (i / kB) % kB, i / kB2 }; }

// Cells (and edge starts) the chunk owns: block 2..33 on each axis, inside the field.
bool ownedCell(const Ctx& c, int x, int y, int z) {
    const glm::ivec3 g = c.global(x, y, z);
    return g.x <= c.in.points.x - 2 && g.y <= c.in.points.y - 2 && g.z <= c.in.points.z - 2;
}

void marchingCubes(const Ctx& c) {
    thread_local std::vector<int32_t> cache[3];
    for (auto& v : cache) v.assign(size_t(kB) * kB2, -1);
    const auto& table = marchingCubesTable();
    int ea[12], eb[12];
    for (int e = 0; e < 12; ++e) edgeCorners(e, ea[e], eb[e]);
    const int cornerOffset[8] = { 0, 1, kB, kB + 1, kB2, kB2 + 1, kB2 + kB, kB2 + kB + 1 };
    for (int z = kPad; z < kPad + kChunk; ++z)
        for (int y = kPad; y < kPad + kChunk; ++y)
            for (int x = kPad; x < kPad + kChunk; ++x) {
                if (!ownedCell(c, x, y, z)) continue;
                const int i = c.idx(x, y, z);
                int cs = 0;
                for (int k = 0; k < 8; ++k)
                    if (c.s(i + cornerOffset[k]).d < 0) cs |= 1 << k;
                if (cs == 0 || cs == 255) continue;
                const std::vector<uint8_t>& tris = table[size_t(cs)];
                for (size_t t = 0; t < tris.size(); ++t) {
                    const int e = tris[t];
                    const int axis = e / 4;
                    const int from = i + cornerOffset[std::min(ea[e], eb[e])];
                    int32_t& slot = cache[axis][size_t(from)];
                    if (slot < 0) {
                        glm::vec3 n, frac(0.0f);
                        uint8_t mat = 0;
                        frac[axis] = crossing(c, from, axis, n, mat);
                        const glm::ivec3 b = blockCoord(from);
                        slot = int32_t(addVertex(c.out, c.world(c.global(b.x, b.y, b.z), frac), n, mat));
                    }
                    c.out.indices.push_back(uint32_t(slot));
                }
            }
}

// Solves (A + w I) y = r for a symmetric 3x3 A (Cramer's rule; w > 0 keeps it invertible).
glm::vec3 solve3(const float a[6], const glm::vec3& r) {
    // a: xx, xy, xz, yy, yz, zz
    const float m00 = a[0], m01 = a[1], m02 = a[2], m11 = a[3], m12 = a[4], m22 = a[5];
    const float c00 = m11 * m22 - m12 * m12, c01 = m02 * m12 - m01 * m22, c02 = m01 * m12 - m02 * m11;
    const float det = m00 * c00 + m01 * c01 + m02 * c02;
    if (std::abs(det) < 1e-12f) return glm::vec3(0.0f);
    const float c11 = m00 * m22 - m02 * m02, c12 = m01 * m02 - m00 * m12, c22 = m00 * m11 - m01 * m01;
    return glm::vec3(c00 * r.x + c01 * r.y + c02 * r.z, c01 * r.x + c11 * r.y + c12 * r.z, c02 * r.x + c12 * r.y + c22 * r.z) / det;
}

void dual(const Ctx& c, const MeshOptions& o) {
    const bool qef = o.mesher == Mesher::Sharp;
    thread_local std::vector<int32_t> cellVertex;
    cellVertex.assign(size_t(kB) * kB2, -1);
    int ea[12], eb[12];
    for (int e = 0; e < 12; ++e) edgeCorners(e, ea[e], eb[e]);
    const int cornerOffset[8] = { 0, 1, kB, kB + 1, kB2, kB2 + 1, kB2 + kB, kB2 + kB + 1 };
    // The vertex of cell i (block coords x, y, z), made on first use.
    auto vertex = [&](int x, int y, int z) -> int32_t {
        const int i = c.idx(x, y, z);
        if (cellVertex[size_t(i)] >= 0) return cellVertex[size_t(i)];
        glm::vec3 mass(0.0f), nsum(0.0f);
        glm::vec3 pts[12], nrm[12];
        int count = 0;
        uint8_t mat = 0;
        int mostSolid = 0;
        for (int k = 0; k < 8; ++k) {
            const Sample& s = c.s(i + cornerOffset[k]);
            if (s.d < mostSolid) {
                mostSolid = int{ s.d };
                mat = s.m;
            }
        }
        for (int e = 0; e < 12; ++e) {
            const int a = i + cornerOffset[ea[e]], b = i + cornerOffset[eb[e]];
            if ((c.s(a).d < 0) == (c.s(b).d < 0)) continue;
            uint8_t m = 0;
            pts[count] = cornerPos(ea[e]); // in the cell, 0..1
            pts[count][e / 4] = crossing(c, a, e / 4, nrm[count], m);
            mass += pts[count];
            nsum += nrm[count];
            ++count;
        }
        glm::vec3 p = count ? mass / float(count) : glm::vec3(0.5f);
        if (qef && count) {
            // Minimise sum (n . (x - p_i))^2 + w |x - mass|^2 around the mass point.
            const float w = std::max(1e-4f, o.bias) * float(count);
            float a[6] = { w, 0, 0, w, 0, w };
            glm::vec3 r(0.0f);
            for (int k = 0; k < count; ++k) {
                const glm::vec3& n = nrm[k];
                a[0] += n.x * n.x; a[1] += n.x * n.y; a[2] += n.x * n.z;
                a[3] += n.y * n.y; a[4] += n.y * n.z; a[5] += n.z * n.z;
                r += n * glm::dot(n, pts[k] - p);
            }
            p += solve3(a, r);
            p = glm::clamp(p, glm::vec3(0.0f), glm::vec3(1.0f));
        }
        const int32_t v = int32_t(addVertex(c.out, c.world(c.global(x, y, z), p), safeNormal(nsum, glm::vec3(0, 1, 0)), mat));
        cellVertex[size_t(i)] = v;
        return v;
    };
    for (int z = kPad; z < kPad + kChunk; ++z)
        for (int y = kPad; y < kPad + kChunk; ++y)
            for (int x = kPad; x < kPad + kChunk; ++x) {
                if (!ownedCell(c, x, y, z)) continue;
                const glm::ivec3 g = c.global(x, y, z);
                const int i = c.idx(x, y, z);
                for (int axis = 0; axis < 3; ++axis) {
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    if (g[u] < 1 || g[v] < 1) continue; // the cells round this edge would be outside
                    const int step = axis == 0 ? 1 : (axis == 1 ? kB : kB2);
                    const bool sa = c.s(i).d < 0, sb = c.s(i + step).d < 0;
                    if (sa == sb) continue;
                    glm::ivec3 eu(0), ev(0);
                    eu[u] = 1;
                    ev[v] = 1;
                    const glm::ivec3 b(x, y, z);
                    glm::ivec3 cells[4] = { b - eu - ev, b - ev, b, b - eu };
                    if (!sa) std::swap(cells[1], cells[3]);
                    int32_t q[4];
                    for (int k = 0; k < 4; ++k) q[k] = vertex(cells[k].x, cells[k].y, cells[k].z);
                    const uint8_t mat = sa ? c.s(i).m : c.s(i + step).m;
                    const glm::vec3 p0 = c.out.positions[size_t(q[0])], p1 = c.out.positions[size_t(q[1])];
                    const glm::vec3 p2 = c.out.positions[size_t(q[2])], p3 = c.out.positions[size_t(q[3])];
                    // Split along the shorter diagonal (fewer slivers, flatter folds).
                    const bool alt = glm::dot(p1 - p3, p1 - p3) < glm::dot(p0 - p2, p0 - p2);
                    if (qef && o.flatSharp && c.sharp(mat)) {
                        glm::vec3 n = glm::cross(p2 - p0, p3 - p1);
                        n = safeNormal(n, glm::vec3(0, 1, 0));
                        uint32_t f[4];
                        const glm::vec3 ps[4] = { p0, p1, p2, p3 };
                        for (int k = 0; k < 4; ++k) f[k] = addVertex(c.out, ps[k], n, mat);
                        if (alt) c.out.indices.insert(c.out.indices.end(), { f[0], f[1], f[3], f[1], f[2], f[3] });
                        else c.out.indices.insert(c.out.indices.end(), { f[0], f[1], f[2], f[0], f[2], f[3] });
                    } else {
                        const uint32_t a0 = uint32_t(q[0]), a1 = uint32_t(q[1]), a2 = uint32_t(q[2]), a3 = uint32_t(q[3]);
                        if (alt) c.out.indices.insert(c.out.indices.end(), { a0, a1, a3, a1, a2, a3 });
                        else c.out.indices.insert(c.out.indices.end(), { a0, a1, a2, a0, a2, a3 });
                    }
                }
            }
}

void greedyBlocks(const Ctx& c) {
    std::array<uint8_t, kChunk * kChunk> mask{};
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        const int step = axis == 0 ? 1 : (axis == 1 ? kB : kB2);
        for (int dir = -1; dir <= 1; dir += 2) {
            for (int k = kPad; k < kPad + kChunk; ++k) {
                for (int j = 0; j < kChunk; ++j)
                    for (int i = 0; i < kChunk; ++i) {
                        int b[3];
                        b[axis] = k;
                        b[u] = kPad + i;
                        b[v] = kPad + j;
                        const int at = c.idx(b[0], b[1], b[2]);
                        const Sample& s = c.s(at);
                        const Sample& n = c.s(at + dir * step);
                        mask[kke::toIndex(j * kChunk + i)] = (s.d < 0 && n.d >= 0) ? std::max<uint8_t>(s.m, 1) : 0;
                    }
                for (int j = 0; j < kChunk; ++j)
                    for (int i = 0; i < kChunk;) {
                        const uint8_t m = mask[kke::toIndex(j * kChunk + i)];
                        if (!m) {
                            ++i;
                            continue;
                        }
                        int w = 1;
                        while (i + w < kChunk && mask[kke::toIndex(j * kChunk + i + w)] == m) ++w;
                        int h = 1;
                        for (; j + h < kChunk; ++h) {
                            bool full = true;
                            for (int q = 0; q < w && full; ++q) full = mask[kke::toIndex((j + h) * kChunk + i + q)] == m;
                            if (!full) break;
                        }
                        for (int r = 0; r < h; ++r)
                            for (int q = 0; q < w; ++q) mask[kke::toIndex((j + r) * kChunk + i + q)] = 0;
                        // The quad, in block units: the face half a cell out from the points.
                        glm::vec3 corner[4];
                        const float plane = float(k) + 0.5f * float(dir);
                        const float u0 = float(kPad + i) - 0.5f, u1 = float(kPad + i + w) - 0.5f;
                        const float v0 = float(kPad + j) - 0.5f, v1 = float(kPad + j + h) - 0.5f;
                        const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
                        for (int q = 0; q < 4; ++q) {
                            corner[q][axis] = plane;
                            corner[q][u] = uv[q][0];
                            corner[q][v] = uv[q][1];
                        }
                        glm::vec3 n(0.0f);
                        n[axis] = float(dir);
                        uint32_t f[4];
                        for (int q = 0; q < 4; ++q) f[q] = addVertex(c.out, c.world(c.base, corner[q]), n, m);
                        if (dir > 0) c.out.indices.insert(c.out.indices.end(), { f[0], f[1], f[2], f[0], f[2], f[3] });
                        else c.out.indices.insert(c.out.indices.end(), { f[0], f[2], f[1], f[0], f[3], f[2] });
                        i += w;
                    }
            }
        }
    }
}

} // namespace

void edgeCorners(int edge, int& a, int& b) {
    const int axis = edge / 4, j = edge % 4;
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    int xyz[3] = { 0, 0, 0 };
    xyz[u] = j & 1;
    xyz[v] = (j >> 1) & 1;
    a = cornerOf(xyz[0], xyz[1], xyz[2]);
    xyz[axis] = 1;
    b = cornerOf(xyz[0], xyz[1], xyz[2]);
}

const std::vector<std::vector<uint8_t>>& marchingCubesTable() {
    static const std::vector<std::vector<uint8_t>> table = buildTable();
    return table;
}

const char* mesherName(Mesher m) {
    switch (m) {
    case Mesher::Smooth: return "smooth";
    case Mesher::Sharp: return "sharp";
    case Mesher::Nets: return "nets";
    case Mesher::Blocks: return "blocks";
    }
    return "smooth";
}

bool mesherFromName(const std::string& name, Mesher& out) {
    for (Mesher m : { Mesher::Smooth, Mesher::Sharp, Mesher::Nets, Mesher::Blocks })
        if (name == mesherName(m)) {
            out = m;
            return true;
        }
    return false;
}

void ChunkMesh::clear() {
    positions.clear();
    normals.clear();
    materials.clear();
    indices.clear();
    lo = hi = glm::vec3(0.0f);
}

void gatherChunk(const Field& field, int index, ChunkInput& out) {
    out.chunk = field.chunkCoord(index);
    out.points = field.points();
    out.origin = field.origin();
    out.cell = field.cell();
    out.materials = field.recipe().materials;
    field.gather(out.chunk * kChunk - kPad, kBlock, out.samples);
}

void meshChunk(const ChunkInput& in, const MeshOptions& options, ChunkMesh& out) {
    out.clear();
    if (in.samples.size() != size_t(kB) * kB2) return;
    Ctx c{ in, out, in.chunk * kChunk - kPad };
    switch (options.mesher) {
    case Mesher::Smooth: marchingCubes(c); break;
    case Mesher::Sharp:
    case Mesher::Nets: dual(c, options); break;
    case Mesher::Blocks: greedyBlocks(c); break;
    }
    if (!out.positions.empty()) {
        out.lo = out.hi = out.positions[0];
        for (const glm::vec3& p : out.positions) {
            out.lo = glm::min(out.lo, p);
            out.hi = glm::max(out.hi, p);
        }
    }
}

} // namespace kke::voxel
