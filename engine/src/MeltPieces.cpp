#include "khy/MeltPieces.h"
#include "khy/ParticleFluid.h"
#include "khy/Profiler.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace khy {

MeltPieces::MeltPieces(RigidWorld& world, MeltVolume& block) : m_world(world), m_block(block) { m_block.detachLoose = true; }

MeltPieces::~MeltPieces() { clear(); }

void MeltPieces::clear() {
    for (Piece& p : m_pieces)
        if (p.body != RigidWorld::kNoBody) m_world.remove(p.body);
    m_pieces.clear();
    if (m_blockBody != RigidWorld::kNoBody) m_world.remove(m_blockBody);
    m_blockBody = RigidWorld::kNoBody;
    m_blockVersion = 0;
    m_blockClock = 0.0f;
    m_stats = Stats{};
}

float MeltPieces::boxes(const MeltVolume& v, std::vector<std::vector<glm::vec3>>& parts) {
    constexpr float kSolid = 0.5f;
    const glm::ivec3 dims = v.dims();
    auto build = [&](int B) {
        parts.clear();
        const glm::ivec3 nb = (dims + B - 1) / B;
        std::vector<uint8_t> full(size_t(nb.x) * size_t(nb.y) * size_t(nb.z), 0);
        auto bid = [&](int x, int y, int z) { return (size_t(z) * size_t(nb.y) + size_t(y)) * size_t(nb.x) + size_t(x); };
        for (int bz = 0; bz < nb.z; ++bz)
            for (int by = 0; by < nb.y; ++by)
                for (int bx = 0; bx < nb.x; ++bx) {
                    int solid = 0, cells = 0;
                    for (int z = bz * B; z < std::min(dims.z, (bz + 1) * B); ++z)
                        for (int y = by * B; y < std::min(dims.y, (by + 1) * B); ++y)
                            for (int x = bx * B; x < std::min(dims.x, (bx + 1) * B); ++x) {
                                ++cells;
                                solid += v.densityAt(x, y, z) > kSolid;
                            }
                    full[bid(bx, by, bz)] = uint8_t(cells > 0 && solid * 2 >= cells);
                }
        // Greedy: grow each box along x, then y, then z while every brick is full.
        for (int bz = 0; bz < nb.z; ++bz)
            for (int by = 0; by < nb.y; ++by)
                for (int bx = 0; bx < nb.x; ++bx) {
                    if (!full[bid(bx, by, bz)]) continue;
                    int ex = bx + 1;
                    while (ex < nb.x && full[bid(ex, by, bz)]) ++ex;
                    auto rowFull = [&](int y, int z) {
                        for (int x = bx; x < ex; ++x)
                            if (!full[bid(x, y, z)]) return false;
                        return true;
                    };
                    int ey = by + 1;
                    while (ey < nb.y && rowFull(ey, bz)) ++ey;
                    int ez = bz + 1;
                    for (; ez < nb.z; ++ez) {
                        bool ok = true;
                        for (int y = by; y < ey && ok; ++y) ok = rowFull(y, ez);
                        if (!ok) break;
                    }
                    for (int z = bz; z < ez; ++z)
                        for (int y = by; y < ey; ++y)
                            for (int x = bx; x < ex; ++x) full[bid(x, y, z)] = 0;
                    const glm::vec3 lo = v.origin() + glm::vec3(bx * B, by * B, bz * B) * v.cellSize();
                    const glm::vec3 hi = v.origin() + glm::vec3(glm::min(glm::ivec3(ex, ey, ez) * B, dims)) * v.cellSize();
                    parts.push_back({ { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z },
                                      { lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { lo.x, hi.y, hi.z }, { hi.x, hi.y, hi.z } });
                }
    };
    build(std::max(1, v.material().brick));
    if (parts.empty()) build(1); // a small piece: voxel by voxel
    const float c = v.cellSize();
    return v.solidAmount() * c * c * c * v.material().massDensity;
}

bool MeltPieces::makeBody(Piece& p, const glm::vec3& velocity, const glm::vec3& spin) {
    const MeltVolume& v = *p.volume;
    RigidWorld::BodyDesc d;
    const float mass = boxes(v, d.parts);
    if (d.parts.empty()) return false;
    d.shape = RigidWorld::Shape::Compound;
    d.motion = RigidWorld::Motion::Dynamic;
    const glm::mat4& pose = v.pose();
    d.position = glm::vec3(pose[3]);
    d.rotation = glm::normalize(glm::quat_cast(glm::mat3(pose)));
    d.velocity = velocity;
    d.angularVelocity = spin;
    d.mass = std::max(mass, 1e-3f);
    d.friction = options.friction;
    d.restitution = options.restitution;
    d.hullRadius = std::min(0.004f, v.cellSize() * 0.2f);
    p.body = m_world.add(d);
    if (p.body == RigidWorld::kNoBody) return false;
    // Bounds of its solid (the fluid collider skips pieces far from a particle).
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const auto& part : d.parts)
        for (const glm::vec3& q : part) {
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
    p.centre = (lo + hi) * 0.5f;
    p.radius = glm::length(hi - lo) * 0.5f + v.cellSize() * 2.0f;
    p.shapeVersion = v.version();
    p.reshapeClock = 0.0f;
    return true;
}

void MeltPieces::add(MeltVolume&& volume, const glm::vec3& velocity, const glm::vec3& spin) {
    if (volume.solidAmount() < 0.5f) return;
    Piece p;
    p.volume = std::make_unique<MeltVolume>(std::move(volume));
    p.volume->standsOnGrid = false;
    p.volume->detachLoose = false;
    if (!makeBody(p, velocity, spin)) return;
    m_pieces.push_back(std::move(p));
}

void MeltPieces::rebuildBlock() {
    if (m_blockBody != RigidWorld::kNoBody) m_world.remove(m_blockBody);
    m_blockBody = RigidWorld::kNoBody;
    RigidWorld::BodyDesc d;
    boxes(m_block, d.parts);
    m_stats.blockBoxes = d.parts.size();
    m_blockVersion = m_block.version();
    m_blockClock = 0.0f;
    if (d.parts.empty()) return;
    d.shape = RigidWorld::Shape::Compound;
    d.motion = RigidWorld::Motion::Static;
    const glm::mat4& pose = m_block.pose();
    d.position = glm::vec3(pose[3]);
    d.rotation = glm::normalize(glm::quat_cast(glm::mat3(pose)));
    d.friction = options.friction;
    d.restitution = options.restitution;
    d.hullRadius = std::min(0.004f, m_block.cellSize() * 0.2f);
    m_blockBody = m_world.add(d);
}

glm::mat4 MeltPieces::transform(size_t i) const { return m_world.transform(m_pieces[i].body); }

float MeltPieces::solidAmount() const {
    float s = 0.0f;
    for (const Piece& p : m_pieces) s += p.volume->solidAmount();
    return s;
}

float MeltPieces::signedDistance(const glm::vec3& p, glm::vec3& normal) const {
    float best = m_block.signedDistance(p, normal);
    for (const Piece& q : m_pieces) {
        const glm::vec3 c = q.volume->toWorld(q.centre);
        if (glm::dot(p - c, p - c) > q.radius * q.radius) continue;
        glm::vec3 n;
        const float d = q.volume->signedDistance(p, n);
        if (d < best) {
            best = d;
            normal = n;
        }
    }
    return best;
}

void MeltPieces::step(float dt, ParticleFluid* fluid) {
    Stopwatch sw;
    m_blockClock += dt;
    // What the block let go of: its collider first (so a new piece doesn't
    // start inside the old one), then a body for each.
    std::vector<std::vector<MeltVolume::Voxel>> loose = m_block.takeDetached();
    if (!loose.empty() || m_blockVersion == 0 || (m_block.version() != m_blockVersion && m_blockClock >= options.blockInterval)) rebuildBlock();
    for (const auto& voxels : loose) {
        const size_t before = m_pieces.size();
        add(MeltVolume::fromVoxels(m_block, voxels), glm::vec3(0.0f), glm::vec3(0.0f));
        m_stats.detached += m_pieces.size() - before;
    }
    // Pieces melt where they are; one melted in two tears; one that
    // changed gets a new body.
    for (size_t i = m_pieces.size(); i-- > 0;) {
        Piece& p = m_pieces[i];
        MeltVolume& v = *p.volume;
        v.setPose(m_world.transform(p.body), m_world.velocity(p.body));
        if (fluid) v.step(dt, *fluid);
        p.age += dt;
        p.reshapeClock += dt;
        if (v.version() == p.shapeVersion || p.reshapeClock < options.reshapeInterval) continue;
        const std::vector<std::vector<MeltVolume::Voxel>> parts = v.islands();
        const glm::vec3 vel = m_world.velocity(p.body), spin = m_world.angularVelocity(p.body);
        const glm::vec3 centreOfMass = m_world.centerOfMass(p.body);
        const RigidWorld::BodyId old = p.body;
        std::unique_ptr<MeltVolume> volume = std::move(p.volume);
        m_world.remove(old);
        m_pieces.erase(m_pieces.begin() + std::ptrdiff_t(i));
        if (parts.size() > 1) ++m_stats.torn;
        for (const auto& island : parts) {
            glm::vec3 c(0.0f);
            for (const MeltVolume::Voxel& x : island) c += glm::vec3(x.cell);
            c = volume->toWorld(volume->origin() + (c / float(island.size()) + 0.5f) * volume->cellSize());
            const glm::vec3 pv = vel + glm::cross(spin, c - centreOfMass);
            add(parts.size() > 1 ? MeltVolume::fromVoxels(*volume, island) : std::move(*volume), parts.size() > 1 ? pv : vel, spin);
        }
    }
    m_stats.pieces = m_pieces.size();
    m_stats.ms = sw.ms();
}

void MeltPieces::contacts(const std::vector<RigidWorld::Contact>& contacts) {
    if (options.crumble <= 0.0f || contacts.empty()) return;
    Stopwatch sw;
    // The hardest hit on each piece this step.
    struct Hit {
        size_t index;
        glm::vec3 point;
        float speed;
    };
    std::vector<Hit> hits;
    for (const RigidWorld::Contact& c : contacts) {
        if (c.speed < options.minImpactSpeed) continue;
        for (size_t i = 0; i < m_pieces.size(); ++i) {
            if (m_pieces[i].body != c.a && m_pieces[i].body != c.b) continue;
            if (m_pieces[i].age < 0.2f) continue; // just made (by a break): its halves touch
            auto it = std::find_if(hits.begin(), hits.end(), [&](const Hit& h) { return h.index == i; });
            if (it == hits.end()) hits.push_back({ i, c.point, c.speed });
            else if (c.speed > it->speed) *it = { i, c.point, c.speed };
        }
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.index > b.index; });
    for (const Hit& h : hits) {
        if (m_pieces.size() >= options.maxPieces) break;
        const MeltVolume& v = *m_pieces[h.index].volume;
        // How strong it is now: its solid's mean temperature.
        float t = 0.0f, w = 0.0f;
        const glm::ivec3 dims = v.dims();
        for (int z = 0; z < dims.z; ++z)
            for (int y = 0; y < dims.y; ++y)
                for (int x = 0; x < dims.x; ++x) {
                    const float d = v.densityAt(x, y, z);
                    t += d * v.temperatureAt(x, y, z);
                    w += d;
                }
        if (w <= 0.0f) continue;
        const MeltMaterial& mat = v.material();
        const float strength = std::max(1.0f, v.strengthAt(t / w) * mat.strength.tension);
        // The energy of the landing per unit volume against what holds it together.
        const float energy = 0.5f * mat.massDensity * h.speed * h.speed * options.crumble;
        const int parts = std::min({ 1 + int(energy / strength), options.maxSplit, int(w / 8.0f) });
        if (parts >= 2) breakUp(h.index, parts, h.point, h.speed);
    }
    m_stats.pieces = m_pieces.size();
    m_stats.ms += sw.ms();
}

void MeltPieces::breakUp(size_t index, int parts, const glm::vec3& worldPoint, float speed) {
    Piece& p = m_pieces[index];
    std::unique_ptr<MeltVolume> volume = std::move(p.volume);
    MeltVolume& v = *volume;
    const RigidWorld::BodyId old = p.body;
    const glm::vec3 vel = m_world.velocity(old), spin = m_world.angularVelocity(old), com = m_world.centerOfMass(old);
    // Every voxel with something in it, and the solid ones (seeds).
    std::vector<MeltVolume::Voxel> all;
    std::vector<size_t> solid;
    const glm::ivec3 dims = v.dims();
    for (int z = 0; z < dims.z; ++z)
        for (int y = 0; y < dims.y; ++y)
            for (int x = 0; x < dims.x; ++x) {
                const float d = v.densityAt(x, y, z);
                if (d <= 0.0f) continue;
                if (d > 0.5f) solid.push_back(all.size());
                all.push_back({ glm::ivec3(x, y, z), d, v.temperatureAt(x, y, z), 0.0f });
            }
    if (solid.size() < size_t(parts)) {
        p.volume = std::move(volume);
        return;
    }
    // Seeds: the voxel nearest the hit, then each the farthest from those so far.
    const glm::vec3 hitCell = (v.toLocal(worldPoint) - v.origin()) / v.cellSize() - 0.5f;
    std::vector<glm::vec3> seeds;
    size_t first = solid.front();
    float bestD = 1e30f;
    for (size_t s : solid) {
        const float d = glm::length(glm::vec3(all[s].cell) - hitCell);
        if (d < bestD) {
            bestD = d;
            first = s;
        }
    }
    seeds.push_back(glm::vec3(all[first].cell));
    std::vector<float> nearest(solid.size(), 1e30f);
    while (int(seeds.size()) < parts) {
        size_t far = 0;
        float farD = -1.0f;
        for (size_t k = 0; k < solid.size(); ++k) {
            nearest[k] = std::min(nearest[k], glm::length(glm::vec3(all[solid[k]].cell) - seeds.back()));
            if (nearest[k] > farD) {
                farD = nearest[k];
                far = k;
            }
        }
        seeds.push_back(glm::vec3(all[solid[far]].cell));
    }
    // Each voxel to its nearest seed, the borders roughened (a hash of the cell) so the cracks aren't flat.
    std::vector<std::vector<MeltVolume::Voxel>> groups(seeds.size());
    for (const MeltVolume::Voxel& x : all) {
        const uint32_t h = uint32_t(x.cell.x) * 73856093u ^ uint32_t(x.cell.y) * 19349663u ^ uint32_t(x.cell.z) * 83492791u;
        size_t best = 0;
        float bd = 1e30f;
        for (size_t s = 0; s < seeds.size(); ++s) {
            const float jitter = float((h >> (s * 4)) & 15u) / 15.0f * 1.5f;
            const float d = glm::length(glm::vec3(x.cell) - seeds[s]) + jitter;
            if (d < bd) {
                bd = d;
                best = s;
            }
        }
        groups[best].push_back(x);
    }
    m_world.remove(old);
    m_pieces.erase(m_pieces.begin() + std::ptrdiff_t(index));
    // The whole piece's centre in the grid, to push the parts a little apart.
    glm::vec3 mid(0.0f);
    for (const MeltVolume::Voxel& x : all) mid += glm::vec3(x.cell);
    mid /= float(all.size());
    for (const auto& g : groups) {
        if (g.empty()) continue;
        glm::vec3 c(0.0f);
        for (const MeltVolume::Voxel& x : g) c += glm::vec3(x.cell);
        c /= float(g.size());
        // Cells of v's grid -> cells relative to its origin, as fromVoxels expects.
        const glm::vec3 world = v.toWorld(v.origin() + (c + 0.5f) * v.cellSize());
        glm::vec3 apart = glm::vec3(v.pose() * glm::vec4(c - mid, 0.0f));
        const float len = glm::length(apart);
        apart = len > 1e-4f ? apart / len : glm::vec3(0.0f);
        const glm::vec3 pv = vel + glm::cross(spin, world - com) + apart * (0.12f * speed);
        add(MeltVolume::fromVoxels(v, g), pv, spin);
    }
    ++m_stats.crumbled;
}

} // namespace khy
