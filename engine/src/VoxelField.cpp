// VoxelField (khy/VoxelField.h, docs/VOXELS.md, task 164): the samples, the
// recipe that fills them, and the edits that change them.
//
// The recipe follows Geiss, "Generating Complex Procedural Terrains Using the
// GPU" (GPU Gems 3, ch. 1, 2007): density = height above the ground plus
// noise octaves, so one 3D noise term turns slopes into ledges and
// overhangs. Tunnels are the places where two independent noise fields are
// both near zero (the zero sets of two smooth fields cross along curves).
// Learned from those ideas and reimplemented here; no code copied.
#include "khy/VoxelField.h"
#include "khy/Index.h"

#include "khy/TaskPool.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace khy::voxel {

namespace {

uint64_t mix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float lattice(int32_t x, int32_t y, int32_t z, uint64_t seed) {
    const uint64_t h = mix(seed ^ mix((uint64_t(uint32_t(x)) << 32 | uint32_t(y)) ^ mix(uint64_t(uint32_t(z)) * 0x632be59bd9b4e019ull)));
    return float(h >> 40) * (2.0f / 16777216.0f) - 1.0f; // 24 bits: -1..1
}

float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); } // C2 smoothstep

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

int8_t quantize(float metres, float cell) {
    const float q = std::round(metres / cell * kUnits);
    return int8_t(std::clamp(q, -127.0f, 127.0f));
}

float metres(int8_t d, float cell) { return float(d) * (cell / kUnits); }

// What every point of one column (x, z) shares: the ground height and how far
// in from the sides it is.
struct Column {
    float ground = 0.0f; // world y
    float inside = 1.0f; // 0 at the edge .. 1 `edge` metres in
};

Column columnAt(const Recipe& r, float x, float z) {
    Column c;
    const glm::vec2 lo(r.origin.x, r.origin.z), hi = lo + glm::vec2(r.size.x, r.size.z);
    float toEdge;
    float outside = 0.0f; // metres beyond the round zone
    if (r.round > 0.0f) {
        const float d = glm::length(glm::vec2(x, z) - (lo + hi) * 0.5f);
        toEdge = r.round - d;
        outside = std::max(0.0f, -toEdge);
    } else {
        toEdge = std::min(std::min(x - lo.x, hi.x - x), std::min(z - lo.y, hi.y - z));
    }
    c.inside = r.edge > 0.0f ? clamp01(toEdge / r.edge) : (toEdge >= 0.0f ? 1.0f : 0.0f);
    if (r.ground) {
        c.ground = r.ground(x, z);
    } else {
        const glm::vec2 p = glm::vec2(x, z) / std::max(0.5f, r.hillScale);
        const float n = noise2(p, r.seed) + 0.5f * noise2(p * 2.03f, r.seed + 11) + 0.25f * noise2(p * 4.01f, r.seed + 23);
        c.ground = r.origin.y + r.groundY + r.hills * n / 1.75f;
    }
    // Under the joint with a heightfield round it: down a little at the edge, then fast past it.
    c.ground -= r.sink * (1.0f - c.inside) + outside * 0.5f;
    return c;
}

float boxDistance(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) {
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    const glm::vec3 q = glm::abs(p - c) - h;
    return glm::length(glm::max(q, glm::vec3(0.0f))) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
}

// The recipe's distance at one point of a column. `far` = what counts as
// "clamped anyway" (8 cells): work past it is skipped.
float pointDistance(const Recipe& r, const Column& col, const glm::vec3& p, uint8_t& material) {
    const float far = 8.5f * r.cell;
    float d = far;
    material = 0;
    if (r.hasGround) {
        const float overhangAmp = r.overhang * r.overhangScale * 0.45f * col.inside;
        float s = p.y - col.ground;
        if (overhangAmp > 0.0f && std::abs(s) < overhangAmp + far) {
            const glm::vec3 q = p / std::max(0.5f, r.overhangScale);
            s += overhangAmp * (noise3(q, r.seed + 1) + 0.4f * noise3(q * 2.1f, r.seed + 5)) / 1.4f;
        }
        d = s;
        const float depth = -s; // metres under the (ledged) surface
        // The top layer is at least a cell deep, so the first solid point under the surface has it.
        if (depth > 0.0f) material = depth < r.topDepth + r.cell ? r.top : (depth < r.soilDepth + r.cell ? r.soil : r.stone);
        if (r.caves > 0.0f && col.inside > 0.0f && depth > -far) {
            // Penalty above the cave roof and at the sides; skip the noise when it can't open a tunnel.
            const float roof = std::max(0.0f, r.caveDepth - (col.ground - p.y)) * 1.5f + (1.0f - col.inside) * 6.0f;
            const float radius = r.caveRadius * (0.4f + 1.2f * std::min(1.0f, r.caves));
            if (roof - radius < far) {
                const glm::vec3 q = p / std::max(1.0f, r.caveScale);
                const float a = noise3(q, r.seed + 2), b = noise3(q + glm::vec3(31.7f, 17.3f, 7.1f), r.seed + 3);
                // |(a, b)| grows about 2.5 per caveScale metres away from the crossing.
                const float tube = std::sqrt(a * a + b * b) * r.caveScale * 0.4f - radius + roof;
                d = std::max(d, -tube);
            }
        }
    }
    for (const Block& b : r.blocks) {
        const float bd = boxDistance(p, b.min, b.max);
        if (b.carve) {
            d = std::max(d, -bd);
        } else if (bd < d) {
            d = bd;
            material = b.material;
        }
    }
    return d;
}

} // namespace

float noise3(const glm::vec3& p, uint64_t seed) {
    const glm::vec3 f = glm::floor(p);
    const glm::ivec3 i(f);
    const glm::vec3 t = p - f;
    const float u = fade(t.x), v = fade(t.y), w = fade(t.z);
    auto L = [&](int dx, int dy, int dz) { return lattice(i.x + dx, i.y + dy, i.z + dz, seed); };
    const float x00 = L(0, 0, 0) + (L(1, 0, 0) - L(0, 0, 0)) * u;
    const float x10 = L(0, 1, 0) + (L(1, 1, 0) - L(0, 1, 0)) * u;
    const float x01 = L(0, 0, 1) + (L(1, 0, 1) - L(0, 0, 1)) * u;
    const float x11 = L(0, 1, 1) + (L(1, 1, 1) - L(0, 1, 1)) * u;
    const float y0 = x00 + (x10 - x00) * v, y1 = x01 + (x11 - x01) * v;
    return y0 + (y1 - y0) * w;
}

float noise2(const glm::vec2& p, uint64_t seed) {
    const glm::vec2 f = glm::floor(p);
    const glm::ivec2 i(f);
    const glm::vec2 t = p - f;
    const float u = fade(t.x), v = fade(t.y);
    const float a = lattice(i.x, 0, i.y, seed), b = lattice(i.x + 1, 0, i.y, seed);
    const float c = lattice(i.x, 0, i.y + 1, seed), d = lattice(i.x + 1, 0, i.y + 1, seed);
    const float x0 = a + (b - a) * u, x1 = c + (d - c) * u;
    return x0 + (x1 - x0) * v;
}

Field::Field(Recipe recipe) : m_recipe(std::move(recipe)) {
    m_recipe.cell = std::clamp(m_recipe.cell, 0.05f, 8.0f);
    const glm::vec3 pts = glm::max(m_recipe.size, glm::vec3(m_recipe.cell)) / m_recipe.cell;
    m_dims = glm::max(glm::ivec3(glm::ceil((pts + 1.0f) / float(kChunk))), glm::ivec3(1));
    m_chunks.resize(size_t(m_dims.x) * size_t(m_dims.y) * size_t(m_dims.z));
}

Field::~Field() = default;

glm::ivec3 Field::chunkCoord(int index) const {
    return { index % m_dims.x, (index / m_dims.x) % m_dims.y, index / (m_dims.x * m_dims.y) };
}

const Material& Field::material(uint8_t id) const {
    if (id == 0 || id > m_recipe.materials.size()) return m_airMaterial;
    return m_recipe.materials[id - 1];
}

float Field::recipeDistance(const Recipe& r, const glm::vec3& world, uint8_t& material) {
    const Column c = columnAt(r, world.x, world.z);
    return pointDistance(r, c, world, material);
}

void Field::generateChunk(int index) {
    Chunk& ch = m_chunks[size_t(index)];
    ch.data = std::make_unique<Sample[]>(kChunkPoints);
    const glm::ivec3 base = chunkCoord(index) * kChunk;
    const float cell = m_recipe.cell;
    for (int z = 0; z < kChunk; ++z)
        for (int x = 0; x < kChunk; ++x) {
            const glm::vec3 p0 = pointPosition(base + glm::ivec3(x, 0, z));
            const Column col = columnAt(m_recipe, p0.x, p0.z);
            for (int y = 0; y < kChunk; ++y) {
                const glm::vec3 p(p0.x, p0.y + float(y) * cell, p0.z);
                uint8_t mat = 0;
                const float d = pointDistance(m_recipe, col, p, mat);
                Sample s;
                s.d = quantize(d, cell);
                s.m = s.d < 0 ? mat : 0;
                ch.data[khy::toIndex((z * kChunk + y) * kChunk + x)] = s;
            }
        }
    compact(ch);
}

double Field::generate(TaskPool* pool) {
    const auto t0 = std::chrono::steady_clock::now();
    m_edits.clear();
    if (pool) pool->run(m_chunks.size(), [this](size_t i) { generateChunk(int(i)); });
    else
        for (size_t i = 0; i < m_chunks.size(); ++i) generateChunk(int(i));
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Field::compact(Chunk& c) {
    if (!c.data) return;
    const Sample first = c.data[0];
    bool uniform = true, solid = false, air = false;
    for (int i = 0; i < kChunkPoints; ++i) {
        const Sample s = c.data[size_t(i)];
        (s.d < 0 ? solid : air) = true;
        if (!(s == first)) uniform = false;
    }
    c.surface = solid && air;
    if (uniform) {
        c.uniform = first;
        c.data.reset();
    }
}

Sample* Field::writable(Chunk& c) {
    if (!c.data) {
        c.data = std::make_unique<Sample[]>(kChunkPoints);
        std::fill(c.data.get(), c.data.get() + kChunkPoints, c.uniform);
    }
    return c.data.get();
}

Sample Field::at(const glm::ivec3& p) const {
    const glm::ivec3 q = glm::clamp(p, glm::ivec3(0), points() - 1);
    const glm::ivec3 c = q / kChunk, l = q - c * kChunk;
    const Chunk& ch = m_chunks[size_t(chunkIndex(c))];
    if (!ch.data) return ch.uniform;
    return ch.data[khy::toIndex((l.z * kChunk + l.y) * kChunk + l.x)];
}

void Field::set(const glm::ivec3& p, Sample s) {
    if (glm::any(glm::lessThan(p, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(p, points()))) return;
    const glm::ivec3 c = p / kChunk, l = p - c * kChunk;
    Chunk& ch = m_chunks[size_t(chunkIndex(c))];
    writable(ch)[size_t((l.z * kChunk + l.y) * kChunk + l.x)] = s;
}

void Field::gather(const glm::ivec3& lo, int n, std::vector<Sample>& out) const {
    out.resize(size_t(n) * size_t(n) * size_t(n));
    const glm::ivec3 maxP = points() - 1;
    size_t o = 0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y) {
            const int py = std::clamp(lo.y + y, 0, maxP.y), pz = std::clamp(lo.z + z, 0, maxP.z);
            const int cy = py / kChunk, cz = pz / kChunk, ly = py - cy * kChunk, lz = pz - cz * kChunk;
            int lastCx = -1;
            const Chunk* ch = nullptr;
            for (int x = 0; x < n; ++x) {
                const int px = std::clamp(lo.x + x, 0, maxP.x), cx = px / kChunk;
                if (cx != lastCx) {
                    ch = &m_chunks[size_t(chunkIndex({ cx, cy, cz }))];
                    lastCx = cx;
                }
                out[o++] = ch->data ? ch->data[khy::toIndex((lz * kChunk + ly) * kChunk + (px - cx * kChunk))] : ch->uniform;
            }
        }
}

float Field::distance(const glm::vec3& world) const {
    const glm::vec3 g = (world - m_recipe.origin) / m_recipe.cell;
    const glm::vec3 f = glm::floor(g);
    const glm::ivec3 i(f);
    const glm::vec3 t = g - f;
    float v[8];
    for (int k = 0; k < 8; ++k) v[k] = float(at(i + glm::ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1)).d);
    const float x00 = v[0] + (v[1] - v[0]) * t.x, x10 = v[2] + (v[3] - v[2]) * t.x;
    const float x01 = v[4] + (v[5] - v[4]) * t.x, x11 = v[6] + (v[7] - v[6]) * t.x;
    const float y0 = x00 + (x10 - x00) * t.y, y1 = x01 + (x11 - x01) * t.y;
    return (y0 + (y1 - y0) * t.z) * (m_recipe.cell / kUnits);
}

glm::vec3 Field::gradient(const glm::vec3& world) const {
    const float h = m_recipe.cell * 0.5f;
    return { distance(world + glm::vec3(h, 0, 0)) - distance(world - glm::vec3(h, 0, 0)),
             distance(world + glm::vec3(0, h, 0)) - distance(world - glm::vec3(0, h, 0)),
             distance(world + glm::vec3(0, 0, h)) - distance(world - glm::vec3(0, 0, h)) };
}

uint8_t Field::materialAt(const glm::vec3& world) const {
    const glm::ivec3 p(glm::round((world - m_recipe.origin) / m_recipe.cell));
    // The nearest solid point's material (a point just above the surface is air).
    uint8_t best = 0;
    int bestD = 128;
    for (int k = 0; k < 8; ++k) {
        const glm::ivec3 q = glm::ivec3(glm::floor((world - m_recipe.origin) / m_recipe.cell)) + glm::ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        const Sample s = at(q);
        if (s.m && s.d < bestD) {
            bestD = int{ s.d };
            best = s.m;
        }
    }
    return best ? best : at(p).m;
}

bool Field::raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, Hit& hit) const {
    const glm::vec3 lo = m_recipe.origin, hi = lo + glm::vec3(points() - 1) * m_recipe.cell;
    // Clip to the box first: outside it is air.
    float t0 = 0.0f, t1 = maxDistance;
    for (int a = 0; a < 3; ++a) {
        if (std::abs(dir[a]) < 1e-8f) {
            if (from[a] < lo[a] || from[a] > hi[a]) return false;
            continue;
        }
        float ta = (lo[a] - from[a]) / dir[a], tb = (hi[a] - from[a]) / dir[a];
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    const float minStep = m_recipe.cell * 0.3f;
    float t = t0, prevT = t0;
    float d = distance(from + dir * t);
    if (d < 0.0f) { // starts inside: that is the hit
        hit.position = from + dir * t;
    } else {
        bool found = false;
        while (t < t1) {
            prevT = t;
            t += std::max(d * 0.8f, minStep);
            d = distance(from + dir * std::min(t, t1));
            if (d < 0.0f) {
                found = true;
                break;
            }
        }
        if (!found) return false;
        float a = prevT, b = std::min(t, t1);
        for (int i = 0; i < 12; ++i) {
            const float m = (a + b) * 0.5f;
            (distance(from + dir * m) < 0.0f ? b : a) = m;
        }
        t = b;
        hit.position = from + dir * t;
    }
    hit.distance = t;
    const glm::vec3 g = gradient(hit.position);
    const float len = glm::length(g);
    hit.normal = len > 1e-6f ? g / len : -dir;
    hit.material = materialAt(hit.position);
    return true;
}

bool Field::allowed(const glm::vec3& w) const {
    if (m_recipe.deformAll) return true;
    for (const Recipe::Zone& z : m_recipe.deformable)
        if (glm::all(glm::greaterThanEqual(w, z.min)) && glm::all(glm::lessThanEqual(w, z.max))) return true;
    return false;
}

void Field::markDirty(const glm::ivec3& lo, const glm::ivec3& hi, std::vector<int>* dirty) const {
    if (!dirty) return;
    // A chunk's mesh reads its points from -2 to +34 (normals and the dual meshers' outer cells).
    glm::ivec3 a, b;
    for (int k = 0; k < 3; ++k) {
        a[k] = std::max(0, floorDiv(lo[k] - 34 + kChunk - 1, kChunk));
        b[k] = std::min(m_dims[k] - 1, floorDiv(hi[k] + 2, kChunk));
    }
    for (int z = a.z; z <= b.z; ++z)
        for (int y = a.y; y <= b.y; ++y)
            for (int x = a.x; x <= b.x; ++x) {
                const int i = chunkIndex({ x, y, z });
                if (std::find(dirty->begin(), dirty->end(), i) == dirty->end()) dirty->push_back(i);
            }
}

bool Field::edit(const Edit& e, std::vector<int>* dirty) {
    const float cell = m_recipe.cell;
    const float r = std::max(e.radius, cell * 0.25f);
    const float reach = r + 2.0f * cell;
    const glm::ivec3 lo = glm::max(glm::ivec3(glm::floor((e.center - reach - m_recipe.origin) / cell)), glm::ivec3(0));
    const glm::ivec3 hi = glm::min(glm::ivec3(glm::ceil((e.center + reach - m_recipe.origin) / cell)), points() - 1);
    if (glm::any(glm::greaterThan(lo, hi))) return false;
    auto shape = [&](const glm::vec3& p) {
        return e.shape == Edit::Cube ? boxDistance(p, e.center - r, e.center + r) : glm::length(p - e.center) - r;
    };
    // Smooth reads the old samples: a copy of the box first.
    std::vector<Sample> before;
    const glm::ivec3 n = hi - lo + 1;
    if (e.op == Edit::Smooth) gather(lo, std::max(n.x, std::max(n.y, n.z)), before);
    const int bn = std::max(n.x, std::max(n.y, n.z));
    auto old = [&](const glm::ivec3& q) {
        const glm::ivec3 l = glm::clamp(q - lo, glm::ivec3(0), n - 1);
        return before[khy::toIndex((l.z * bn + l.y) * bn + l.x)];
    };
    glm::ivec3 changedLo(INT32_MAX), changedHi(INT32_MIN);
    bool any = false;
    for (int z = lo.z; z <= hi.z; ++z)
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::ivec3 p(x, y, z);
                const glm::vec3 w = pointPosition(p);
                if (!allowed(w)) continue;
                const float sd = shape(w);
                if (sd > 2.0f * cell) continue;
                Sample s = at(p);
                const Sample was = s;
                const float d = metres(s.d, cell);
                switch (e.op) {
                case Edit::Dig:
                    s.d = quantize(std::max(d, -sd), cell);
                    if (s.d >= 0) s.m = 0;
                    break;
                case Edit::Build:
                    if (sd < d) {
                        s.d = quantize(sd, cell);
                        if (s.d < 0 || s.m == 0) s.m = s.d < 0 ? e.material : 0;
                    }
                    break;
                case Edit::Paint:
                    if (sd < 0.0f && s.d < 0 && d > -2.0f * cell) s.m = e.material;
                    break;
                case Edit::Smooth: {
                    if (sd >= 0.0f) break;
                    float sum = 0.0f;
                    for (int k = 0; k < 6; ++k) {
                        glm::ivec3 q = p;
                        q[k / 2] += (k & 1) ? 1 : -1;
                        sum += float(old(q).d);
                    }
                    const float w8 = std::clamp(e.strength, 0.0f, 1.0f) * clamp01(-sd / cell);
                    const float nd = float(old(p).d) * (1.0f - w8) + (sum / 6.0f) * w8;
                    s.d = int8_t(std::clamp(std::round(nd), -127.0f, 127.0f));
                    if (s.d < 0 && s.m == 0) {
                        // Grown solid: take a neighbour's material.
                        for (int k = 0; k < 6 && s.m == 0; ++k) {
                            glm::ivec3 q = p;
                            q[k / 2] += (k & 1) ? 1 : -1;
                            s.m = old(q).m;
                        }
                    }
                    if (s.d >= 0) s.m = 0;
                    break;
                }
                }
                if (!(s == was)) {
                    set(p, s);
                    any = true;
                    changedLo = glm::min(changedLo, p);
                    changedHi = glm::max(changedHi, p);
                }
            }
    if (!any) return false;
    // Chunks that became uniform give their samples back; surface flags follow.
    const glm::ivec3 ca = changedLo / kChunk, cb = changedHi / kChunk;
    for (int z = ca.z; z <= cb.z; ++z)
        for (int y = ca.y; y <= cb.y; ++y)
            for (int x = ca.x; x <= cb.x; ++x) compact(m_chunks[size_t(chunkIndex({ x, y, z }))]);
    markDirty(changedLo, changedHi, dirty);
    m_edits.push_back(e);
    return true;
}

size_t Field::memoryBytes() const {
    size_t b = 0;
    for (const Chunk& c : m_chunks)
        if (c.data) b += sizeof(Sample) * kChunkPoints;
    return b + m_chunks.size() * sizeof(Chunk);
}

size_t Field::mixedChunks() const {
    size_t n = 0;
    for (const Chunk& c : m_chunks) n += c.data ? 1 : 0;
    return n;
}

bool Field::chunkHasSurface(int index) const {
    const Chunk& me = m_chunks[size_t(index)];
    if (me.surface) return true;
    // A uniform (or one-sided) chunk still meshes the cells it shares with a neighbour of the other side.
    const glm::ivec3 c = chunkCoord(index);
    const bool solid = me.data ? me.data[0].d < 0 : me.uniform.d < 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const glm::ivec3 n = c + glm::ivec3(dx, dy, dz);
                if (glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, m_dims))) continue;
                const Chunk& o = m_chunks[size_t(chunkIndex(n))];
                if (o.surface) return true;
                const bool os = o.data ? o.data[0].d < 0 : o.uniform.d < 0;
                if (os != solid) return true;
            }
    return false;
}

uint64_t Field::hash() const {
    uint64_t h = 0xcbf29ce484222325ull;
    for (const Chunk& c : m_chunks) {
        if (c.data) {
            const auto* b = reinterpret_cast<const unsigned char*>(c.data.get());
            for (size_t i = 0; i < sizeof(Sample) * kChunkPoints; ++i) h = (h ^ b[i]) * 0x100000001b3ull;
        } else {
            h = (h ^ uint8_t(c.uniform.d)) * 0x100000001b3ull;
            h = (h ^ c.uniform.m) * 0x100000001b3ull;
        }
    }
    return h;
}

} // namespace khy::voxel
