#include "khy/MeltVolume.h"
#include "khy/ParticleFluid.h"
#include "khy/Profiler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace khy {

MeltVolume::MeltVolume(const glm::ivec3& dims, const glm::vec3& origin, float cellSize)
    : m_dims(glm::max(dims, glm::ivec3(1))), m_origin(origin), m_cell(cellSize) {
    const size_t n = static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y) * static_cast<size_t>(m_dims.z);
    m_density.assign(n, 0.0f);
    m_temp.assign(n, 20.0f);
    m_meltAccum.assign(n, 0.0f);
    m_fallSpeed.assign(n, 0.0f);
    m_fallDistance.assign(n, 0.0f);
    m_sag.assign(n, 0.0f);
    m_loose.assign(n, 0);
}

void MeltVolume::clear() {
    std::fill(m_density.begin(), m_density.end(), 0.0f);
    m_distanceDirty = true;
    std::fill(m_meltAccum.begin(), m_meltAccum.end(), 0.0f);
    std::fill(m_fallSpeed.begin(), m_fallSpeed.end(), 0.0f);
    std::fill(m_fallDistance.begin(), m_fallDistance.end(), 0.0f);
    std::fill(m_sag.begin(), m_sag.end(), 0.0f);
    std::fill(m_loose.begin(), m_loose.end(), uint8_t(0));
    m_cracked.clear();
    m_weightDirty = true;
    m_weightPending = false;
    m_weight = WeightStats{};
    m_initialSolid = 0.0f;
    m_dirty = true;
    ++m_version;
    m_settled = false;
}

void MeltVolume::carveBox(const glm::vec3& mn, const glm::vec3& mx) {
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const glm::vec3 c = center(x, y, z);
                if (glm::all(glm::greaterThanEqual(c, mn)) && glm::all(glm::lessThanEqual(c, mx))) {
                    const size_t v = idx(x, y, z);
                    m_density[v] = 0.0f;
                    m_meltAccum[v] = 0.0f;
                    m_loose[v] = 0;
                }
            }
    m_initialSolid = 0.0f;
    for (float d : m_density) m_initialSolid += d;
    m_dirty = true;
    ++m_version;
    m_settled = false;
    m_weightDirty = true;
    rebuildDistance();
}

void MeltVolume::fillBox(const glm::vec3& mn, const glm::vec3& mx, float temperature) {
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                glm::vec3 c = center(x, y, z);
                if (glm::all(glm::greaterThanEqual(c, mn)) && glm::all(glm::lessThanEqual(c, mx))) {
                    m_density[idx(x, y, z)] = 1.0f;
                    m_temp[idx(x, y, z)] = temperature;
                }
            }
    m_initialSolid = 0.0f;
    for (float d : m_density) m_initialSolid += d;
    m_startTemperature = temperature;
    m_dirty = true;
    ++m_version;
    m_settled = false;
    m_weightDirty = true;
    m_weightPending = false;
    m_cracked.clear();
    rebuildDistance();
}

float MeltVolume::at(const std::vector<float>& f, int x, int y, int z) const {
    if (x < 0 || y < 0 || z < 0 || x >= m_dims.x || y >= m_dims.y || z >= m_dims.z) {
        if (&f == &m_density) return 0.0f;
        if (&f == &m_distance) {
            // Outside the grid: extend the field (nearest edge voxel's
            // distance plus how far out we are). This used to return one
            // cell (2.5 cm), less than a droplet's radius, so the grid's
            // own boundary acted as an invisible box around the block: melt
            // pooled inside it and only flowed once it spilled over the top.
            glm::ivec3 c = glm::clamp(glm::ivec3(x, y, z), glm::ivec3(0), m_dims - 1);
            return f[idx(c.x, c.y, c.z)] + glm::length(glm::vec3(glm::ivec3(x, y, z) - c)) * m_cell;
        }
        return m_startTemperature;
    }
    return f[idx(x, y, z)];
}

float MeltVolume::trilinear(const std::vector<float>& f, const glm::vec3& p) const {
    glm::vec3 g = (p - m_origin) / m_cell - 0.5f; // voxel-centre lattice coordinates
    glm::ivec3 i = glm::ivec3(glm::floor(g));
    glm::vec3 t = g - glm::vec3(i);
    float c000, c100, c010, c110, c001, c101, c011, c111;
    if (i.x >= 0 && i.y >= 0 && i.z >= 0 && i.x + 1 < m_dims.x && i.y + 1 < m_dims.y && i.z + 1 < m_dims.z) {
        // All eight samples inside the grid (nearly every call): read them
        // straight from two rows of two layers, no bounds test each (PF4).
        const size_t sy = static_cast<size_t>(m_dims.x), sz = sy * static_cast<size_t>(m_dims.y);
        const float* c = f.data() + idx(i.x, i.y, i.z);
        c000 = c[0];
        c100 = c[1];
        c010 = c[sy];
        c110 = c[sy + 1];
        c001 = c[sz];
        c101 = c[sz + 1];
        c011 = c[sz + sy];
        c111 = c[sz + sy + 1];
    } else {
        c000 = at(f, i.x, i.y, i.z);
        c100 = at(f, i.x + 1, i.y, i.z);
        c010 = at(f, i.x, i.y + 1, i.z);
        c110 = at(f, i.x + 1, i.y + 1, i.z);
        c001 = at(f, i.x, i.y, i.z + 1);
        c101 = at(f, i.x + 1, i.y, i.z + 1);
        c011 = at(f, i.x, i.y + 1, i.z + 1);
        c111 = at(f, i.x + 1, i.y + 1, i.z + 1);
    }
    float x00 = c000 + (c100 - c000) * t.x, x10 = c010 + (c110 - c010) * t.x;
    float x01 = c001 + (c101 - c001) * t.x, x11 = c011 + (c111 - c011) * t.x;
    float y0 = x00 + (x10 - x00) * t.y, y1 = x01 + (x11 - x01) * t.y;
    return y0 + (y1 - y0) * t.z;
}

float MeltVolume::density(const glm::vec3& p) const { return trilinear(m_density, toLocal(p)); }
float MeltVolume::temperature(const glm::vec3& p) const { return trilinear(m_temp, toLocal(p)); }

void MeltVolume::setPose(const glm::mat4& toWorld, const glm::vec3& velocity) {
    m_toWorld = toWorld;
    m_toLocal = glm::inverse(toWorld);
    m_velocity = velocity;
    m_posed = toWorld != glm::mat4(1.0f);
}

float MeltVolume::solidAmount() const {
    float s = 0.0f;
    for (float d : m_density) s += d;
    return s;
}

std::vector<std::vector<MeltVolume::Voxel>> MeltVolume::takeDetached() {
    std::vector<std::vector<Voxel>> out;
    out.swap(m_detached);
    return out;
}

std::vector<std::vector<MeltVolume::Voxel>> MeltVolume::islands() const {
    constexpr float kSolid = 0.5f;
    const size_t n = m_density.size();
    std::vector<int> label(n, -1);
    std::vector<std::vector<Voxel>> out;
    std::vector<uint32_t> stack;
    auto cellOf = [&](size_t v) {
        return glm::ivec3(int(v % size_t(m_dims.x)), int((v / size_t(m_dims.x)) % size_t(m_dims.y)), int(v / (size_t(m_dims.x) * size_t(m_dims.y))));
    };
    auto voxel = [&](size_t v) { return Voxel{ cellOf(v), m_density[v], m_temp[v], m_meltAccum[v] }; };
    const glm::ivec3 nb[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (size_t seed = 0; seed < n; ++seed) {
        if (m_density[seed] <= kSolid || label[seed] >= 0) continue;
        const int self = int(out.size());
        out.emplace_back();
        label[seed] = self;
        stack.assign(1, uint32_t(seed));
        while (!stack.empty()) {
            const uint32_t v = stack.back();
            stack.pop_back();
            out[size_t(self)].push_back(voxel(v));
            const glm::ivec3 c = cellOf(v);
            for (const glm::ivec3& o : nb) {
                const glm::ivec3 u = c + o;
                if (glm::any(glm::lessThan(u, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(u, m_dims))) continue;
                const size_t w = idx(u.x, u.y, u.z);
                if (m_density[w] <= 0.0f || label[w] >= 0) continue;
                label[w] = self;
                // The soft fringe comes along but doesn't join islands together.
                if (m_density[w] > kSolid) stack.push_back(uint32_t(w));
                else out[size_t(self)].push_back(voxel(w));
            }
        }
    }
    return out;
}

MeltVolume MeltVolume::fromVoxels(const MeltVolume& from, const std::vector<Voxel>& voxels) {
    glm::ivec3 lo(1 << 30), hi(-(1 << 30));
    for (const Voxel& v : voxels) {
        lo = glm::min(lo, v.cell);
        hi = glm::max(hi, v.cell);
    }
    if (voxels.empty()) lo = hi = glm::ivec3(0);
    // One empty cell all round, so the surface closes and the distance field has an outside.
    lo -= 1;
    hi += 1;
    MeltVolume m(hi - lo + 1, from.m_origin + glm::vec3(lo) * from.m_cell, from.m_cell);
    m.m_material = from.m_material;
    m.m_startTemperature = from.m_startTemperature;
    m.standsOnGrid = false;
    m.setPose(from.m_toWorld, from.m_velocity);
    std::fill(m.m_temp.begin(), m.m_temp.end(), from.m_startTemperature);
    for (const Voxel& v : voxels) {
        const glm::ivec3 c = v.cell - lo;
        const size_t i = m.idx(c.x, c.y, c.z);
        m.m_density[i] = v.density;
        m.m_temp[i] = v.temperature;
        m.m_meltAccum[i] = v.meltAccum;
    }
    m.m_initialSolid = m.solidAmount();
    m.m_dirty = true;
    m.m_settled = false;
    m.rebuildDistance();
    return m;
}

void MeltVolume::rebuildDistance() {
    // Chamfer distance transform (Borgefors), in voxel units: distance of
    // each voxel centre to the nearest voxel of the other kind, two sweeps
    // with 3x3x3 neighbourhood weights (1, sqrt2, sqrt3). Solid voxels get
    // negative values. Runs on a copy padded by one voxel each side (the
    // outside is empty), so the sweeps need no bounds checks, with the 13
    // neighbour offsets and weights worked out once: ~0.3 ms for 24^3.
    const glm::ivec3 P = m_dims + 2;
    const size_t n = static_cast<size_t>(P.x) * static_cast<size_t>(P.y) * static_cast<size_t>(P.z);
    const float big = 1e6f;
    m_distIn.assign(n, 0.0f);  // distance to nearest empty (for solids); outside is empty
    m_distOut.assign(n, big);  // distance to nearest solid (for empties)
    auto pid = [&](int x, int y, int z) { return (static_cast<size_t>(z + 1) * static_cast<size_t>(P.y) + (static_cast<size_t>(y + 1))) * static_cast<size_t>(P.x) + (static_cast<size_t>(x + 1)); };
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const bool solid = m_density[idx(x, y, z)] > 0.5f;
                m_distIn[pid(x, y, z)] = solid ? big : 0.0f;
                m_distOut[pid(x, y, z)] = solid ? 0.0f : big;
            }
    // The already-visited half of the 3x3x3 neighbourhood (forward order).
    std::ptrdiff_t offset[13];
    float weight[13];
    int k = 0;
    for (int dz = -1; dz <= 0; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (dz == 0 && (dy > 0 || (dy == 0 && dx >= 0))) continue;
                offset[k] = (static_cast<std::ptrdiff_t>(dz) * P.y + dy) * P.x + dx;
                weight[k] = std::sqrt(static_cast<float>(dx * dx + dy * dy + dz * dz));
                ++k;
            }
    auto sweep = [&](std::vector<float>& d, bool forward) {
        float* data = d.data();
        const std::ptrdiff_t s = forward ? 1 : -1;
        for (int zi = 0; zi < m_dims.z; ++zi)
            for (int yi = 0; yi < m_dims.y; ++yi) {
                const int z = forward ? zi : m_dims.z - 1 - zi, y = forward ? yi : m_dims.y - 1 - yi;
                size_t v = pid(forward ? 0 : m_dims.x - 1, y, z);
                for (int xi = 0; xi < m_dims.x; ++xi, v += static_cast<size_t>(s)) {
                    float cur = data[v];
                    if (cur == 0.0f) continue;
                    for (int j = 0; j < 13; ++j) cur = std::min(cur, data[v + static_cast<size_t>(s * offset[j])] + weight[j]);
                    data[v] = cur;
                }
            }
    };
    sweep(m_distIn, true);
    sweep(m_distIn, false);
    sweep(m_distOut, true);
    sweep(m_distOut, false);
    m_distance.resize(m_density.size());
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const size_t v = idx(x, y, z), p = pid(x, y, z);
                // Surface sits half a voxel from the boundary voxel centre.
                m_distance[v] = m_density[v] > 0.5f ? -(m_distIn[p] - 0.5f) * m_cell : (m_distOut[p] - 0.5f) * m_cell;
            }
    m_distanceDirty = false;
}

bool MeltVolume::distanceNormal(const glm::vec3& p, glm::vec3& normal) const {
    // Cheap reject outside the grid (plus a cell of margin).
    glm::vec3 lo = m_origin - m_cell, hi = m_origin + glm::vec3(m_dims) * m_cell + m_cell;
    if (glm::any(glm::lessThan(p, lo)) || glm::any(glm::greaterThan(p, hi)) || m_distance.empty()) {
        normal = glm::vec3(0, 1, 0);
        return false;
    }
    const float e = m_cell * 0.5f;
    glm::vec3 grad(trilinear(m_distance, p + glm::vec3(e, 0, 0)) - trilinear(m_distance, p - glm::vec3(e, 0, 0)),
                   trilinear(m_distance, p + glm::vec3(0, e, 0)) - trilinear(m_distance, p - glm::vec3(0, e, 0)),
                   trilinear(m_distance, p + glm::vec3(0, 0, e)) - trilinear(m_distance, p - glm::vec3(0, 0, e)));
    float len = glm::length(grad);
    normal = len > 1e-6f ? grad / len : glm::vec3(0, 1, 0);
    if (m_posed) normal = glm::normalize(glm::mat3(m_toWorld) * normal);
    return true;
}

float MeltVolume::signedDistance(const glm::vec3& world, glm::vec3& normal) const {
    const glm::vec3 p = toLocal(world);
    return distanceNormal(p, normal) ? trilinear(m_distance, p) : 1e9f;
}

size_t MeltVolume::step(float dt, ParticleFluid& fluid) {
    if (m_initialSolid <= 0.0f || dt <= 0.0f) return 0;
    const MeltMaterial& mat = m_material;
    // 1. Heat exchange with nearby liquid (both ways: lava cools as it
    // melts the block, which is what makes it crust on top of it).
    auto& temps = fluid.temperatures();
    const auto& pos = fluid.positions();
    // Reach: a particle resting on the surface is its radius plus half a
    // voxel from the nearest voxel centre (plus the particle's own wobble).
    const float reach = fluid.params().radius + m_cell * 1.5f;
    const int span = static_cast<int>(std::ceil(reach / m_cell));
    const float k = std::min(0.5f, 15.0f * dt);
    const float reach2 = reach * reach;
    // A moved piece: particles in its own space, after a cheap test against its bounds.
    const glm::vec3 mid = toWorld(m_origin + glm::vec3(m_dims) * (m_cell * 0.5f));
    const float bound = glm::length(glm::vec3(m_dims)) * m_cell * 0.5f + reach;
    for (size_t i = 0; i < pos.size(); ++i) {
        if (m_posed && glm::dot(pos[i] - mid, pos[i] - mid) > bound * bound) continue;
        const glm::vec3 pl = toLocal(pos[i]);
        glm::ivec3 c = glm::ivec3(glm::floor((pl - m_origin) / m_cell));
        // Search every voxel within `reach` (was +-1 cell, shorter than the
        // reach itself: particles resting on the top face never touched the
        // top layer and heat only got in where they dug in), clipped to
        // the grid: most of a pool is nowhere near the block.
        const glm::ivec3 lo = glm::max(c - span, glm::ivec3(0)), hi = glm::min(c + span, m_dims - 1);
        for (int z = lo.z; z <= hi.z; ++z)
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x) {
                    size_t v = idx(x, y, z);
                    if (m_density[v] < 0.05f) continue;
                    const glm::vec3 d = center(x, y, z) - pl;
                    if (glm::dot(d, d) > reach2) continue;
                    float q = k * (temps[i] - m_temp[v]) * 0.25f;
                    m_temp[v] += q / mat.heatCapacity;
                    temps[i] -= q / mat.liquidHeatCapacity;
                }
    }
    // 2. Conduction inside the solid.
    m_scratch = m_temp;
    const float cond = std::min(0.25f, mat.conduction * dt);
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                size_t v = idx(x, y, z);
                if (m_density[v] <= 0.0f) continue;
                float sum = 0.0f;
                int n = 0;
                const int nb[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                for (const auto& o : nb) {
                    int xx = x + o[0], yy = y + o[1], zz = z + o[2];
                    if (xx < 0 || yy < 0 || zz < 0 || xx >= m_dims.x || yy >= m_dims.y || zz >= m_dims.z) continue;
                    size_t w = idx(xx, yy, zz);
                    if (m_density[w] <= 0.0f) continue;
                    sum += m_temp[w];
                    ++n;
                }
                if (n) m_scratch[v] = m_temp[v] + cond * (sum / static_cast<float>(n) - m_temp[v]);
            }
    m_temp.swap(m_scratch);
    // 3. Melting with latent heat, and emission of the melt.
    const float r = fluid.params().radius;
    const float particleShare = (2.0f * r) * (2.0f * r) * (2.0f * r) / (m_cell * m_cell * m_cell);
    size_t emitted = 0;
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                size_t v = idx(x, y, z);
                if (m_density[v] <= 0.0f || m_temp[v] <= mat.meltingPoint) continue;
                float excess = m_temp[v] - mat.meltingPoint;
                float lost = std::min(m_density[v], excess * mat.meltRate);
                const bool wasSolid = m_density[v] > 0.5f;
                m_density[v] -= lost;
                m_temp[v] = mat.meltingPoint; // the heat went into melting
                if (m_density[v] < 0.02f) m_density[v] = 0.0f;
                m_meltAccum[v] += lost;
                m_dirty = true;
                ++m_version;
                m_settled = false;
                m_weightDirty = true;
                // The distance field only sees solid (> 0.5) or not: most
                // steps melt a little without flipping a voxel, and skip
                // the rebuild (2-3 ms of a 3 ms step before).
                if (wasSolid != (m_density[v] > 0.5f)) m_distanceDirty = true;
                while (m_meltAccum[v] >= particleShare) {
                    m_meltAccum[v] -= particleShare;
                    glm::vec3 jitter(std::fmod(static_cast<float>(v) * 0.618f, 1.0f) - 0.5f, 0.0f, std::fmod(static_cast<float>(v) * 0.382f, 1.0f) - 0.5f);
                    if (!fluid.add(toWorld(center(x, y, z) + jitter * m_cell * 0.5f), m_velocity, mat.liquidTemperature, mat.liquidMaterial)) break;
                    ++emitted;
                }
            }
    // 4. What can't carry its weight gives; what lost its support falls;
    // soft material sags.
    if (standsOnGrid) {
        carryWeight(dt, &fluid);
        collapse(dt);
    }
    if (m_distanceDirty) rebuildDistance();
    return emitted;
}

void MeltVolume::collapse(float dt) {
    // Settled stays settled until something melts, except soft material,
    // which can start to sag just by warming up.
    if ((m_settled && m_material.softening <= 0.0f) || dt <= 0.0f) return;
    constexpr float kSolid = 0.5f;   // what the surface shows
    constexpr float kGravity = 9.81f;
    constexpr float kMaxSpeed = 8.0f;
    const size_t n = m_density.size();
    const int sx = 1, sy = m_dims.x, sz = m_dims.x * m_dims.y;
    m_label.assign(n, -1);
    m_fallingVoxels = 0;
    auto rowOf = [&](uint32_t v) { return static_cast<int>((v / static_cast<uint32_t>(sy)) % static_cast<uint32_t>(m_dims.y)); };
    bool moved = false;
    // Moves voxel v one cell down, into whatever is there (merging: the
    // densities add up to at most 1, temperatures mix by mass).
    auto moveDown = [&](uint32_t v, float speed, float distance) {
        const uint32_t t = v - static_cast<uint32_t>(sy);
        const float d = m_density[v], dt0 = m_density[t];
        const float total = d + dt0;
        if (total > 0.0f) m_temp[t] = (m_temp[t] * dt0 + m_temp[v] * d) / total;
        m_density[t] = std::min(1.0f, total);
        m_meltAccum[t] += m_meltAccum[v];
        m_fallSpeed[t] = speed;
        m_fallDistance[t] = distance;
        m_loose[t] = m_loose[v];
        m_loose[v] = 0;
        m_density[v] = 0.0f;
        m_meltAccum[v] = 0.0f;
        m_fallSpeed[v] = 0.0f;
        m_fallDistance[v] = 0.0f;
    };
    int label = 0;
    for (size_t seed = 0; seed < n; ++seed) {
        if (m_density[seed] <= kSolid || m_label[seed] >= 0) continue;
        // One piece: flood fill over solid voxels.
        m_stack.clear();
        m_moving.clear();
        m_stack.push_back(static_cast<uint32_t>(seed));
        m_label[seed] = label;
        bool grounded = false;
        float speed = 0.0f, distance = 0.0f;
        while (!m_stack.empty()) {
            const uint32_t v = m_stack.back();
            m_stack.pop_back();
            m_moving.push_back(v);
            const int x = static_cast<int>(v % static_cast<uint32_t>(m_dims.x));
            const int y = rowOf(v);
            const int z = static_cast<int>(v / static_cast<uint32_t>(sz));
            if (y == 0) grounded = true;
            speed = std::max(speed, m_fallSpeed[v]);
            distance = std::max(distance, m_fallDistance[v]);
            const int nb[6][4] = { { 1, 0, 0, sx }, { -1, 0, 0, -sx }, { 0, 1, 0, sy }, { 0, -1, 0, -sy }, { 0, 0, 1, sz }, { 0, 0, -1, -sz } };
            for (const auto& o : nb) {
                const int xx = x + o[0], yy = y + o[1], zz = z + o[2];
                if (xx < 0 || yy < 0 || zz < 0 || xx >= m_dims.x || yy >= m_dims.y || zz >= m_dims.z) continue;
                const uint32_t u = static_cast<uint32_t>(static_cast<int>(v) + o[3]);
                // A piece cut loose (carryWeight) isn't joined to what it broke from.
                if (m_density[u] <= kSolid || m_label[u] >= 0 || m_loose[u] != m_loose[v]) continue;
                m_label[u] = label;
                m_stack.push_back(u);
            }
        }
        const int self = label++;
        if (grounded) {
            for (uint32_t v : m_moving) {
                m_fallSpeed[v] = m_fallDistance[v] = 0.0f;
                if (m_loose[v]) {
                    m_loose[v] = 0; // on the ground: part of what stands again,
                    m_weightDirty = true; // and carrying weight again
                }
            }
            continue;
        }
        // Loose: it falls as one, a cell at a time. Its soft fringe (the
        // half-melted voxels around it) comes along.
        speed = std::min(kMaxSpeed, speed + kGravity * dt);
        distance += speed * dt;
        const size_t solidCount = m_moving.size();
        for (size_t i = 0; i < solidCount; ++i) {
            const uint32_t v = m_moving[i];
            const int y = rowOf(v);
            for (int o : { sx, -sx, sz, -sz, sy }) {
                const int64_t u = static_cast<int64_t>(v) + o;
                if (u < 0 || u >= static_cast<int64_t>(n)) continue;
                const uint32_t uu = static_cast<uint32_t>(u);
                // Same row for the sideways neighbours (no wrapping round the grid).
                if (o != sy && rowOf(uu) != y) continue;
                if (o == sy && y + 1 >= m_dims.y) continue;
                if (m_density[uu] > 0.0f && m_density[uu] <= kSolid && m_label[uu] != self) {
                    m_label[uu] = self;
                    m_moving.push_back(uu);
                }
            }
        }
        if (detachLoose) {
            // Handed over whole (khy::MeltPieces makes it a body that falls, turns and lands).
            std::vector<Voxel> piece;
            piece.reserve(m_moving.size());
            for (uint32_t v : m_moving) {
                const int vx = static_cast<int>(v % static_cast<uint32_t>(m_dims.x));
                const int vz = static_cast<int>(v / static_cast<uint32_t>(sz));
                piece.push_back(Voxel{ glm::ivec3(vx, rowOf(v), vz), m_density[v], m_temp[v], m_meltAccum[v] });
                m_density[v] = 0.0f;
                m_meltAccum[v] = 0.0f;
                m_fallSpeed[v] = m_fallDistance[v] = m_sag[v] = 0.0f;
                m_loose[v] = 0;
            }
            m_detached.push_back(std::move(piece));
            moved = true;
            continue;
        }
        m_fallingVoxels += solidCount;
        bool landed = false;
        while (distance >= m_cell && !landed) {
            // Free below every solid voxel of it (its own voxels move too)?
            for (uint32_t v : m_moving) {
                if (m_density[v] <= kSolid) continue; // the fringe gives way
                if (rowOf(v) == 0) { landed = true; break; } // on the ground
                const uint32_t t = v - static_cast<uint32_t>(sy);
                if (m_label[t] != self && m_density[t] > kSolid) {
                    landed = true;
                    break;
                }
            }
            if (landed) break;
            // Bottom rows first, so each voxel moves into a cell already emptied.
            // (A fringe voxel on the bottom row has nowhere to go: it stays.)
            std::sort(m_moving.begin(), m_moving.end());
            for (uint32_t v : m_moving)
                if (rowOf(v) > 0) {
                    m_label[v - static_cast<uint32_t>(sy)] = self;
                    moveDown(v, speed, 0.0f);
                }
            for (uint32_t& v : m_moving)
                if (rowOf(v) > 0) v -= static_cast<uint32_t>(sy);
            // Labels of the cells it left behind (the top row) are stale: clear them.
            for (size_t v = 0; v < n; ++v)
                if (m_label[v] == self && m_density[v] <= 0.0f) m_label[v] = -1;
            distance -= m_cell;
            moved = true;
        }
        // Remember the fall where it is now (landed: at rest, and joined
        // to whatever it landed on).
        for (size_t i = 0; i < m_moving.size(); ++i) {
            const uint32_t v = m_moving[i];
            m_fallSpeed[v] = landed ? 0.0f : speed;
            m_fallDistance[v] = landed ? 0.0f : distance;
            if (landed && m_loose[v]) {
                m_loose[v] = 0;
                m_weightDirty = true;
            }
        }
    }
    // Soft material sags into a hole straight below it.
    const MeltMaterial& mat = m_material;
    if (mat.softening > 0.0f) {
        const float soft = mat.meltingPoint - mat.softening;
        for (size_t v = 0; v < n; ++v) {
            if (m_density[v] <= kSolid || m_temp[v] < soft || rowOf(static_cast<uint32_t>(v)) == 0) continue;
            const size_t t = v - static_cast<size_t>(sy);
            if (m_density[t] > kSolid) {
                m_sag[v] = 0.0f;
                continue;
            }
            const float k = std::clamp((m_temp[v] - soft) / mat.softening, 0.0f, 1.0f);
            m_sag[v] += mat.sagSpeed * k * dt;
            ++m_fallingVoxels;
            if (m_sag[v] >= m_cell) {
                moveDown(static_cast<uint32_t>(v), 0.0f, 0.0f);
                m_sag[v] = 0.0f;
                moved = true;
            }
        }
    }
    if (moved) {
        m_dirty = true;
        ++m_version;
        m_distanceDirty = true;
        m_weightDirty = true;
        std::fill(m_cracked.begin(), m_cracked.end(), uint8_t(0)); // where things are now is looked at afresh
    }
    // Nothing moving and nothing will until something melts again.
    m_settled = m_fallingVoxels == 0;
    // A piece handed over leaves at once: the liquid must see it gone now.
    if (!m_detached.empty() && m_distanceDirty) rebuildDistance();
}

float MeltVolume::strengthAt(float temperature) const {
    const MeltMaterial& mat = m_material;
    const float weak = std::max(mat.weakening, 0.0f);
    const float from = mat.meltingPoint - weak;
    if (temperature <= from) return 1.0f;
    if (weak <= 0.0f) return mat.meltStrength;
    const float t = std::clamp((temperature - from) / weak, 0.0f, 1.0f);
    return 1.0f + (mat.meltStrength - 1.0f) * t;
}

float MeltVolume::emitFrom(size_t v, ParticleFluid* fluid) {
    const float d = m_density[v];
    m_density[v] = 0.0f;
    m_loose[v] = 0;
    if (!fluid || d <= 0.0f) return d;
    const float r = fluid->params().radius;
    const float particleShare = (2.0f * r) * (2.0f * r) * (2.0f * r) / (m_cell * m_cell * m_cell);
    m_meltAccum[v] += d;
    const int x = static_cast<int>(v % static_cast<size_t>(m_dims.x));
    const int y = static_cast<int>((v / static_cast<size_t>(m_dims.x)) % static_cast<size_t>(m_dims.y));
    const int z = static_cast<int>(v / (static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y)));
    while (m_meltAccum[v] >= particleShare) {
        m_meltAccum[v] -= particleShare;
        const glm::vec3 jitter(std::fmod(static_cast<float>(v) * 0.618f, 1.0f) - 0.5f, 0.0f, std::fmod(static_cast<float>(v) * 0.382f, 1.0f) - 0.5f);
        if (!fluid->add(toWorld(center(x, y, z) + jitter * m_cell * 0.5f), m_velocity, m_material.liquidTemperature, m_material.liquidMaterial)) break;
    }
    return d;
}

void MeltVolume::buildWeightGraph() {
    constexpr float kSolid = 0.5f;
    const MeltMaterial& mat = m_material;
    const int B = std::max(1, mat.brick);
    const glm::ivec3 nb = (m_dims + B - 1) / B;
    const size_t bricks = static_cast<size_t>(nb.x) * static_cast<size_t>(nb.y) * static_cast<size_t>(nb.z);
    auto brickOf = [&](int x, int y, int z) { return (static_cast<size_t>(z / B) * static_cast<size_t>(nb.y) + static_cast<size_t>(y / B)) * static_cast<size_t>(nb.x) + static_cast<size_t>(x / B); };
    if (m_cracked.size() != bricks * 4) m_cracked.assign(bricks * 4, 0);
    // Nodes: the ground, then every brick with solid in it that isn't falling.
    StressSolver& s = m_solver;
    s.nodes.clear();
    s.bonds.clear();
    m_bondKey.clear();
    s.nodes.push_back({ m_origin + glm::vec3(static_cast<float>(m_dims.x) * 0.5f, -0.5f, static_cast<float>(m_dims.z) * 0.5f) * m_cell, 0.0f, m_cell * static_cast<float>(B), true });
    std::vector<float> mass(bricks, 0.0f);
    std::vector<glm::vec3> moment(bricks, glm::vec3(0.0f));
    const float voxelMass = m_cell * m_cell * m_cell * mat.massDensity;
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const size_t v = idx(x, y, z);
                if (m_density[v] <= 0.0f || m_loose[v]) continue;
                const size_t b = brickOf(x, y, z);
                const float m = m_density[v] * voxelMass;
                mass[b] += m;
                moment[b] += m * center(x, y, z);
            }
    m_nodeOfBrick.assign(bricks, -1);
    for (size_t b = 0; b < bricks; ++b)
        if (mass[b] > 0.0f) {
            m_nodeOfBrick[b] = static_cast<int>(s.nodes.size());
            s.nodes.push_back({ moment[b] / mass[b], mass[b], m_cell * static_cast<float>(B), false });
        }
    // Bonds: across each brick face (solid on both sides), and from the bottom row to the ground.
    struct Acc {
        float area = 0.0f, strength = 0.0f;
        glm::vec3 centre{0.0f};
    };
    std::vector<Acc> acc(bricks * 4);
    const float face = m_cell * m_cell;
    auto solid = [&](size_t v) { return m_density[v] > kSolid && !m_loose[v]; };
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const size_t v = idx(x, y, z);
                if (!solid(v)) continue;
                const size_t b = brickOf(x, y, z);
                if (y == 0) {
                    Acc& a = acc[b * 4 + 3];
                    a.area += face;
                    a.centre += face * (center(x, y, z) - glm::vec3(0.0f, 0.5f * m_cell, 0.0f));
                    a.strength += face * strengthAt(m_temp[v]);
                }
                const int step[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
                for (int d = 0; d < 3; ++d) {
                    const int xx = x + step[d][0], yy = y + step[d][1], zz = z + step[d][2];
                    if (xx >= m_dims.x || yy >= m_dims.y || zz >= m_dims.z) continue;
                    // Only where the next voxel is in the next brick.
                    const int c = d == 0 ? x : d == 1 ? y : z;
                    if ((c + 1) % B != 0) continue;
                    const size_t w = idx(xx, yy, zz);
                    if (!solid(w)) continue;
                    Acc& a = acc[b * 4 + static_cast<size_t>(d)];
                    a.area += face;
                    a.centre += face * (center(x, y, z) + center(xx, yy, zz)) * 0.5f;
                    a.strength += face * strengthAt(std::max(m_temp[v], m_temp[w]));
                }
            }
    for (int bz = 0; bz < nb.z; ++bz)
        for (int by = 0; by < nb.y; ++by)
            for (int bx = 0; bx < nb.x; ++bx) {
                const size_t b = (static_cast<size_t>(bz) * static_cast<size_t>(nb.y) + static_cast<size_t>(by)) * static_cast<size_t>(nb.x) + static_cast<size_t>(bx);
                const int me = m_nodeOfBrick[b];
                if (me < 0) continue;
                for (int d = 0; d < 4; ++d) {
                    const Acc& a = acc[b * 4 + static_cast<size_t>(d)];
                    if (a.area <= 0.0f) continue;
                    int other = 0; // the ground
                    glm::vec3 normal(0.0f, 1.0f, 0.0f);
                    if (d < 3) {
                        const glm::ivec3 n(bx + (d == 0), by + (d == 1), bz + (d == 2));
                        other = m_nodeOfBrick[(static_cast<size_t>(n.z) * static_cast<size_t>(nb.y) + static_cast<size_t>(n.y)) * static_cast<size_t>(nb.x) + static_cast<size_t>(n.x)];
                        if (other < 0) continue;
                        normal = glm::vec3(d == 0, d == 1, d == 2);
                    }
                    StressSolver::Bond bond;
                    // Ground or this brick first (a), the next brick second (b): the normal points from a to b.
                    bond.a = d < 3 ? static_cast<uint32_t>(me) : 0u;
                    bond.b = d < 3 ? static_cast<uint32_t>(other) : static_cast<uint32_t>(me);
                    bond.centre = a.centre / a.area;
                    bond.normal = normal;
                    bond.area = a.area;
                    const float k = a.strength / a.area;
                    bond.limits = { mat.strength.compression * k, mat.strength.tension * k, mat.strength.shear * k };
                    bond.broken = m_cracked[b * 4 + static_cast<size_t>(d)] != 0;
                    s.bonds.push_back(bond);
                    m_bondKey.push_back(static_cast<uint32_t>(b * 4 + static_cast<size_t>(d)));
                }
            }
    s.prepare();
    m_weight.nodes = s.nodes.size() - 1;
    m_weight.bonds = s.bonds.size();
}

void MeltVolume::weightChanged() {
    m_weightDirty = true;
    m_weightPending = false;
    m_weightClock = std::max(m_weightClock, m_material.weightInterval);
    std::fill(m_cracked.begin(), m_cracked.end(), uint8_t(0));
    if (!m_material.carriesWeight) std::fill(m_loose.begin(), m_loose.end(), uint8_t(0));
    m_settled = false;
}

size_t MeltVolume::carryWeight(float dt, ParticleFluid* fluid) {
    const MeltMaterial& mat = m_material;
    m_weight.iterations = 0;
    m_weight.ms = 0.0;
    if (!mat.carriesWeight || m_initialSolid <= 0.0f) return 0;
    m_weightClock += dt;
    // Rebuild from what is there now: when something melted or moved (at
    // most every weightInterval), or when a solve under way has been
    // overtaken by a lot of melting.
    const bool due = m_weightClock >= std::max(mat.weightInterval, 0.0f);
    if (m_weightDirty && due && (!m_weightPending || m_weightClock >= 5.0f * std::max(mat.weightInterval, 0.02f))) {
        Stopwatch sw;
        buildWeightGraph();
        m_weight.ms += sw.ms();
        m_weightDirty = false;
        m_weightPending = true;
        m_weightClock = 0.0f;
    }
    if (!m_weightPending) return 0;
    Stopwatch sw;
    StressSolver& s = m_solver;
    const StressSolver::Result r = s.solve(std::max(1, mat.weightIterations));
    m_weight.iterations = r.iterations;
    m_weight.solving = !r.converged;
    if (!r.converged) {
        m_weight.ms += sw.ms();
        return 0;
    }
    m_weightPending = false;
    m_weight.worst = 0.0f;
    for (uint32_t k = 0; k < s.bonds.size(); ++k) m_weight.worst = std::max(m_weight.worst, s.load(k).ratio);
    // Every joint at least half as overloaded as the worst gives at once:
    // a neck crushes a layer at a time, not a joint at a time.
    const std::vector<uint32_t> over = s.overloaded(mat.maxWeightBreaks, 0.5f);
    if (over.empty()) {
        m_weight.ms += sw.ms();
        return 0;
    }
    // Each joint that gave: crushed (pressed past its limit) squashes out
    // the hotter layer of voxels at it; pulled, bent or slid apart, it
    // just breaks.
    const int B = std::max(1, mat.brick);
    const glm::ivec3 nb = (m_dims + B - 1) / B;
    bool crushedAny = false;
    for (uint32_t k : over) {
        StressSolver::Bond& bond = s.bonds[k];
        // A joint carrying weight (upright, pressed) that gives is crushed,
        // even when it is bending that tips it over: its pressed side
        // squashes and what stands on it comes down. One at the side, or
        // one being pulled, just breaks.
        const bool upright = std::fabs(bond.normal.y) > 0.7f;
        const bool pressed = glm::dot(bond.force, bond.normal) > 0.0f;
        const bool crushed = upright && pressed;
        bond.broken = true;
        if (!crushed) {
            ++m_weight.broken;
            m_cracked[m_bondKey[k]] = 1;
            continue;
        }
        ++m_weight.crushed;
        crushedAny = true;
        // The layer of voxels each side of the joint; squash the hotter side's.
        const uint32_t key = m_bondKey[k];
        const size_t brick = key / 4;
        const int side = static_cast<int>(key % 4);
        const glm::ivec3 b0(static_cast<int>(brick % static_cast<size_t>(nb.x)), static_cast<int>((brick / static_cast<size_t>(nb.x)) % static_cast<size_t>(nb.y)),
                            static_cast<int>(brick / (static_cast<size_t>(nb.x) * static_cast<size_t>(nb.y))));
        const glm::ivec3 lo = b0 * B, hi = glm::min(lo + B, m_dims) - 1;
        std::vector<size_t> mine, theirs;
        for (int z = lo.z; z <= hi.z; ++z)
            for (int y = lo.y; y <= hi.y; ++y)
                for (int x = lo.x; x <= hi.x; ++x) {
                    if (side == 3) {
                        if (y == 0) mine.push_back(idx(x, y, z));
                        continue;
                    }
                    const int c = side == 0 ? x : side == 1 ? y : z;
                    if (c != (side == 0 ? hi.x : side == 1 ? hi.y : hi.z)) continue;
                    const glm::ivec3 n = glm::ivec3(x, y, z) + glm::ivec3(side == 0, side == 1, side == 2);
                    if (n.x >= m_dims.x || n.y >= m_dims.y || n.z >= m_dims.z) continue;
                    mine.push_back(idx(x, y, z));
                    theirs.push_back(idx(n.x, n.y, n.z));
                }
        float tMine = -1e30f, tTheirs = -1e30f;
        for (size_t v : mine) tMine = std::max(tMine, m_density[v] > 0.5f ? m_temp[v] : -1e30f);
        for (size_t v : theirs) tTheirs = std::max(tTheirs, m_density[v] > 0.5f ? m_temp[v] : -1e30f);
        for (size_t v : (theirs.empty() || tMine >= tTheirs) ? mine : theirs)
            if (m_density[v] > 0.5f) emitFrom(v, fluid);
    }
    // Whatever lost its last path to the ground is cut loose and falls.
    const std::vector<uint8_t> held = s.supported();
    size_t loose = 0;
    std::vector<uint8_t> brickLoose(m_nodeOfBrick.size(), 0);
    for (size_t b = 0; b < m_nodeOfBrick.size(); ++b)
        if (m_nodeOfBrick[b] > 0 && !held[static_cast<size_t>(m_nodeOfBrick[b])]) brickLoose[b] = 1;
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y)
            for (int x = 0; x < m_dims.x; ++x) {
                const size_t v = idx(x, y, z);
                const size_t b = (static_cast<size_t>(z / B) * static_cast<size_t>(nb.y) + static_cast<size_t>(y / B)) * static_cast<size_t>(nb.x) + static_cast<size_t>(x / B);
                if (brickLoose[b] && m_density[v] > 0.5f && !m_loose[v]) {
                    m_loose[v] = 1;
                    ++loose;
                }
            }
    m_weight.loose = loose;
    if (crushedAny || loose) {
        m_settled = false;
        m_dirty = true;
        ++m_version;
        m_distanceDirty = true;
        m_weightDirty = true; // look again once it has moved or melted on
    } else {
        // Cracked but still in one piece: who carries that load now?
        s.prepare();
        m_weightPending = true;
    }
    m_weight.ms += sw.ms();
    return over.size();
}

float MeltVolume::solidFraction() const {
    if (m_initialSolid <= 0.0f) return 0.0f;
    float s = 0.0f;
    for (float d : m_density) s += d;
    return s / m_initialSolid;
}

bool MeltVolume::rebuildMesh() {
    if (!m_dirty) return false;
    m_dirty = false;
    m_meshPos.clear();
    m_meshNrm.clear();
    m_meshGlow.clear();
    m_meshIdx.clear();
    m_meshEdgeOf.clear();
    const float iso = 0.5f;
    // Sample lattice = voxel centres, padded by one empty sample each side
    // so the surface closes. Lattice point (i,j,k) in [-1, dims].
    //
    // PF4 (same mesh, vertex for vertex, as before; 2.3x faster, see
    // docs/OPTIMIZATION.md entry 65):
    //  - The density is copied once into a padded grid (m_meshField), so
    //    a cell's eight corners are eight plain reads, and a cell with no
    //    surface (most of them) is left after those.
    //  - The vertex on an edge is found in a flat table, not a hash map:
    //    one slot per lattice point and edge direction. The split of a
    //    cube into six tetrahedra below only has edges along +x, +y, +z,
    //    the three face diagonals and the body diagonal, all from the
    //    lower point: 7 directions, numbered dx + 2 dy + 4 dz - 1. A slot
    //    is valid when the vertex it names says it sits on that edge
    //    (m_meshEdgeOf), so the table is never cleared (the "sparse set"
    //    of Briggs and Torczon, "An efficient representation for sparse
    //    sets", 1993).
    //  - The normal reads the distance field directly (distanceNormal),
    //    without the distance itself, which nothing here used.
    const glm::ivec3 L = m_dims + 2;
    const size_t lx = static_cast<size_t>(L.x), lxy = lx * static_cast<size_t>(L.y);
    const size_t points = lxy * static_cast<size_t>(L.z);
    auto lid = [&](int x, int y, int z) { return static_cast<uint32_t>(static_cast<size_t>(z + 1) * lxy + static_cast<size_t>(y + 1) * lx + static_cast<size_t>(x + 1)); };
    m_meshField.assign(points, 0.0f);
    for (int z = 0; z < m_dims.z; ++z)
        for (int y = 0; y < m_dims.y; ++y) std::copy_n(m_density.data() + idx(0, y, z), m_dims.x, m_meshField.data() + lid(0, y, z));
    constexpr size_t kEdgeDirections = 7;
    if (m_meshEdge.size() != points * kEdgeDirections) m_meshEdge.assign(points * kEdgeDirections, 0);
    const float* field = m_meshField.data();
    const float meltSpan = std::max(1.0f, m_material.meltingPoint - m_startTemperature);
    // a, b: lattice points (as cells, -1 .. dims); ka, kb: the same as lid().
    auto vertexOnEdge = [&](const glm::ivec3& a, uint32_t ka, const glm::ivec3& b, uint32_t kb) -> uint32_t {
        const glm::ivec3 d = ka < kb ? b - a : a - b; // from the lower point: 0 or 1 each
        const size_t slot = static_cast<size_t>(std::min(ka, kb)) * kEdgeDirections + static_cast<size_t>(d.x + 2 * d.y + 4 * d.z - 1);
        const uint32_t seen = m_meshEdge[slot];
        if (seen < m_meshEdgeOf.size() && m_meshEdgeOf[seen] == slot) return seen;
        float fa = field[ka], fb = field[kb];
        float t = std::fabs(fb - fa) > 1e-6f ? (iso - fa) / (fb - fa) : 0.5f;
        glm::vec3 pa = center(a.x, a.y, a.z), pb = center(b.x, b.y, b.z);
        glm::vec3 p = pa + (pb - pa) * std::clamp(t, 0.0f, 1.0f);
        glm::vec3 n;
        distanceNormal(toLocal(p), n);
        uint32_t id = static_cast<uint32_t>(m_meshPos.size());
        m_meshPos.push_back(p);
        m_meshNrm.push_back(n);
        float temp = std::max(at(m_temp, a.x, a.y, a.z), at(m_temp, b.x, b.y, b.z));
        m_meshGlow.push_back(std::clamp((temp - m_startTemperature) / meltSpan, 0.0f, 1.0f));
        m_meshEdge[slot] = id;
        m_meshEdgeOf.push_back(static_cast<uint32_t>(slot));
        return id;
    };
    auto emitTri = [&](uint32_t a, uint32_t b, uint32_t c, const glm::vec3& outward) {
        glm::vec3 n = glm::cross(m_meshPos[b] - m_meshPos[a], m_meshPos[c] - m_meshPos[a]);
        if (glm::dot(n, outward) < 0.0f) std::swap(b, c);
        m_meshIdx.insert(m_meshIdx.end(), { a, b, c });
    };
    static const int kCorner[8][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    static const int kTets[6][4] = { { 0, 1, 2, 6 }, { 0, 2, 3, 6 }, { 0, 3, 7, 6 }, { 0, 7, 4, 6 }, { 0, 4, 5, 6 }, { 0, 5, 1, 6 } };
    uint32_t cornerStep[8]; // from a cell's first corner to each of its eight, in the padded grid
    for (int k = 0; k < 8; ++k) cornerStep[k] = static_cast<uint32_t>(static_cast<size_t>(kCorner[k][2]) * lxy + static_cast<size_t>(kCorner[k][1]) * lx + static_cast<size_t>(kCorner[k][0]));
    for (int z = -1; z < m_dims.z; ++z)
        for (int y = -1; y < m_dims.y; ++y) {
            uint32_t base = lid(-1, y, z);
            for (int x = -1; x < m_dims.x; ++x, ++base) {
                float f[8];
                int inside = 0;
                for (int k = 0; k < 8; ++k) {
                    f[k] = field[base + cornerStep[k]];
                    inside += f[k] > iso;
                }
                if (inside == 0 || inside == 8) continue;
                glm::ivec3 c[8];
                uint32_t id[8];
                for (int k = 0; k < 8; ++k) {
                    c[k] = glm::ivec3(x + kCorner[k][0], y + kCorner[k][1], z + kCorner[k][2]);
                    id[k] = base + cornerStep[k];
                }
                auto edge = [&](int a, int b) { return vertexOnEdge(c[a], id[a], c[b], id[b]); };
                for (const auto& tet : kTets) {
                    int in[4], out[4], ni = 0, no = 0;
                    for (int k = 0; k < 4; ++k) (f[tet[k]] > iso ? in[ni++] : out[no++]) = tet[k];
                    if (ni == 0 || ni == 4) continue;
                    glm::vec3 inC(0.0f), outC(0.0f);
                    for (int k = 0; k < ni; ++k) inC += glm::vec3(c[in[k]]);
                    for (int k = 0; k < no; ++k) outC += glm::vec3(c[out[k]]);
                    glm::vec3 outward = outC / float(no) - inC / float(ni);
                    if (ni == 1 || ni == 3) {
                        int apex = ni == 1 ? in[0] : out[0];
                        const int* others = ni == 1 ? out : in;
                        // One at a time, last first: a new vertex's number is its
                        // place in the list, and this is the order GCC made them in
                        // when all three were arguments of one call (any order was
                        // allowed there; now every compiler numbers them alike).
                        const uint32_t vc = edge(apex, others[2]);
                        const uint32_t vb = edge(apex, others[1]);
                        const uint32_t va = edge(apex, others[0]);
                        emitTri(va, vb, vc, outward);
                    } else {
                        uint32_t a = edge(in[0], out[0]), b = edge(in[0], out[1]);
                        uint32_t d = edge(in[1], out[1]), e = edge(in[1], out[0]);
                        emitTri(a, b, d, outward);
                        emitTri(a, d, e, outward);
                    }
                }
            }
        }
    return true;
}

} // namespace khy
