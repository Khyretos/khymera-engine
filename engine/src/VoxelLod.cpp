#include "khy/VoxelLod.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace khy::voxel {

namespace {

#include "TransvoxelTables.inc"

// Lengyel's tables wind triangles one way and our renderer wants the other: the tests check both
// the regular and the transition cells against the field's outward slope (VoxelLod.FacesPointOut).
constexpr bool kFlipRegular = false;
constexpr bool kFlipTransition = false;

struct Builder {
    Builder(const LodInput& input, ChunkMesh& mesh) : in(input), block(input.block), out(mesh) {}
    const LodInput& in;
    const LodBlock& block;
    ChunkMesh& out;
    int stride = 1;
    glm::ivec3 points{ 0 };
    std::unordered_map<uint64_t, uint32_t> vertices;

    const Sample& at(const glm::ivec3& p) const {
        const glm::ivec3 l = p - in.first;
        return in.samples[khy::toIndex((l.z * in.side + l.y) * in.side + l.x)];
    }
    // The slope at a point from its neighbours `h` points away (h <= the block's step: in the margin).
    glm::vec3 slope(const glm::ivec3& p, int h) const {
        return { float(at(p + glm::ivec3(h, 0, 0)).d - at(p - glm::ivec3(h, 0, 0)).d),
                 float(at(p + glm::ivec3(0, h, 0)).d - at(p - glm::ivec3(0, h, 0)).d),
                 float(at(p + glm::ivec3(0, 0, h)).d - at(p - glm::ivec3(0, 0, h)).d) };
    }

    // One key per edge: its lower point, the axis, the length (a power of two) and whether it moved.
    static uint64_t key(const glm::ivec3& a, int axis, int length, bool moved) {
        int log2 = 0;
        while ((1 << log2) < length) ++log2;
        return (uint64_t(uint16_t(a.x)) << 48) | (uint64_t(uint16_t(a.y)) << 32) | (uint64_t(uint16_t(a.z)) << 16) |
               (uint64_t(axis) << 8) | (uint64_t(log2) << 1) | (moved ? 1u : 0u);
    }

    // The vertex where the surface crosses the edge p-q (two points on one axis). Made from the lower
    // point plus a fraction, as Isosurface does, so a finer block gets the same float on the same edge.
    uint32_t edgeVertex(glm::ivec3 p, glm::ivec3 q, bool moved) {
        int axis = 0;
        while (axis < 2 && p[axis] == q[axis]) ++axis;
        if (q[axis] < p[axis]) std::swap(p, q);
        const int length = q[axis] - p[axis];
        const uint64_t k = key(p, axis, length, moved);
        if (const auto it = vertices.find(k); it != vertices.end()) return it->second;
        const Sample sa = at(p), sb = at(q);
        const float a = float(sa.d), b = float(sb.d);
        const float t = a == b ? 0.5f : std::clamp(a / (a - b), 0.0f, 1.0f);
        glm::vec3 frac(0.0f);
        frac[axis] = t * float(length);
        glm::vec3 pos = in.origin + (glm::vec3(p) + frac) * in.cell;
        const glm::vec3 g = slope(p, length) * (1.0f - t) + slope(q, length) * t;
        const float gl = glm::length(g);
        const glm::vec3 n = gl > 1e-6f ? g / gl : glm::vec3(0.0f, 1.0f, 0.0f);
        if (moved && block.finerSides) {
            // Lengyel 4.4.3: in the outermost cell next to a finer side, pull the vertex in by up to
            // transitionWidth, along the surface (the part of the move across the surface is dropped).
            const glm::vec3 x = (glm::vec3(p - block.lo) + frac) / float(stride); // in cells of this block
            const float last = float(block.cells - 1), w = block.transitionWidth;
            glm::vec3 delta(0.0f);
            for (int ax = 0; ax < 3; ++ax) {
                if ((block.finerSides & lodSide(ax, 0)) && x[ax] < 1.0f) delta[ax] = (1.0f - x[ax]) * w;
                if ((block.finerSides & lodSide(ax, 1)) && x[ax] > last) delta[ax] = (last - x[ax]) * w;
            }
            delta = (delta - n * glm::dot(n, delta)) * (float(stride) * in.cell);
            pos += delta;
        }
        out.positions.push_back(pos);
        out.normals.push_back(n);
        out.materials.push_back(sa.d < 0 ? sa.m : sb.m);
        const uint32_t index = uint32_t(out.positions.size() - 1);
        vertices.emplace(k, index);
        return index;
    }

    bool inside(const glm::ivec3& p) const { return p.x <= points.x - 1 && p.y <= points.y - 1 && p.z <= points.z - 1; }

    void regularCells() {
        const int n = block.cells;
        glm::ivec3 corner[8];
        uint32_t index[12];
        for (int k = 0; k < n; ++k)
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    int code = 0;
                    for (int c = 0; c < 8; ++c) {
                        corner[c] = block.lo + stride * glm::ivec3(i + (c & 1), j + ((c >> 1) & 1), k + ((c >> 2) & 1));
                        if (at(corner[c]).d < 0) code |= 1 << c;
                    }
                    if (code == 0 || code == 255 || !inside(corner[7])) continue;
                    const RegularCellData& data = regularCellData[regularCellClass[code]];
                    const long count = data.GetVertexCount();
                    for (long v = 0; v < count; ++v) {
                        const unsigned short vd = regularVertexData[code][v];
                        index[v] = edgeVertex(corner[(vd >> 4) & 0x0F], corner[vd & 0x0F], true);
                    }
                    for (long t = 0; t < data.GetTriangleCount(); ++t) {
                        const uint32_t a = index[data.vertexIndex[t * 3]], b = index[data.vertexIndex[t * 3 + 1]], c = index[data.vertexIndex[t * 3 + 2]];
                        if (kFlipRegular) out.indices.insert(out.indices.end(), { a, c, b });
                        else out.indices.insert(out.indices.end(), { a, b, c });
                    }
                }
    }

    void transitionCells(int axis, int side) {
        const int n = block.cells, half = stride / 2;
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        glm::ivec3 eu(0), ev(0), ea(0);
        eu[u] = 1;
        ev[v] = 1;
        ea[axis] = 1;
        static constexpr int lowToHigh[4] = { 0, 2, 6, 8 }; // Lengyel's 9..C sit on high-res 0, 2, 6, 8
        glm::ivec3 sample[9];
        uint32_t index[12];
        for (int q = 0; q < n; ++q)
            for (int p = 0; p < n; ++p) {
                const glm::ivec3 base = block.lo + stride * (ea * (side ? n : 0) + eu * p + ev * q);
                bool solid[9];
                for (int y = 0; y < 3; ++y)
                    for (int x = 0; x < 3; ++x) {
                        sample[x + 3 * y] = base + half * (eu * x + ev * y);
                        solid[x + 3 * y] = at(sample[x + 3 * y]).d < 0;
                    }
                if (!inside(sample[8])) continue;
                const int code = int(solid[0]) | int(solid[1]) << 1 | int(solid[2]) << 2 | int(solid[5]) << 3 | int(solid[8]) << 4 |
                                 int(solid[7]) << 5 | int(solid[6]) << 6 | int(solid[3]) << 7 | int(solid[4]) << 8;
                if (code == 0 || code == 511) continue;
                const unsigned char cls = transitionCellClass[code];
                const TransitionCellData& data = transitionCellData[cls & 0x7F];
                const long count = data.GetVertexCount();
                for (long k = 0; k < count; ++k) {
                    const unsigned short vd = transitionVertexData[code][k];
                    const int e0 = (vd >> 4) & 0x0F, e1 = vd & 0x0F;
                    if (e0 >= 9) index[k] = edgeVertex(sample[lowToHigh[e0 - 9]], sample[lowToHigh[e1 - 9]], true); // the coarse side
                    else index[k] = edgeVertex(sample[e0], sample[e1], false);                                      // the finer side
                }
                // The face frame (u, v, inward) turns the other way on the + side; the class's high bit
                // marks cases stored inverted.
                const bool flip = (((cls & 0x80) != 0) != (side == 1)) != kFlipTransition;
                for (long t = 0; t < data.GetTriangleCount(); ++t) {
                    const uint32_t a = index[data.vertexIndex[t * 3]], b = index[data.vertexIndex[t * 3 + 1]], c = index[data.vertexIndex[t * 3 + 2]];
                    if (flip) out.indices.insert(out.indices.end(), { a, c, b });
                    else out.indices.insert(out.indices.end(), { a, b, c });
                }
            }
    }
};

} // namespace

void gatherLod(const Field& field, const LodBlock& block, LodInput& out) {
    const int stride = 1 << std::clamp(block.lod, 0, 8);
    out.block = block;
    out.first = block.lo - glm::ivec3(stride);
    out.side = block.cells * stride + 2 * stride + 1;
    out.points = field.points();
    out.origin = field.origin();
    out.cell = field.cell();
    field.gather(out.first, out.side, out.samples);
}

void meshLod(const LodInput& in, ChunkMesh& out) {
    out.clear();
    const LodBlock& block = in.block;
    Builder b(in, out);
    b.stride = 1 << std::clamp(block.lod, 0, 8);
    b.points = in.points;
    b.regularCells();
    if (block.lod >= 1)
        for (int f = 0; f < 6; ++f)
            if (block.finerSides & (1u << f)) b.transitionCells(f / 2, f % 2);
    out.lo = in.origin + glm::vec3(block.lo) * in.cell;
    out.hi = out.lo + glm::vec3(float(block.cells * b.stride) * in.cell);
}

void meshLodBlock(const Field& field, const LodBlock& block, ChunkMesh& out) {
    LodInput in;
    gatherLod(field, block, in);
    meshLod(in, out);
}

} // namespace khy::voxel
