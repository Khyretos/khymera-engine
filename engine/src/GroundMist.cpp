#include "kke/GroundMist.h"

#include <algorithm>
#include <cmath>

namespace kke {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kMaxStepsPerUpdate = 4;
constexpr float kStill = 0.01f;      // m/s: slower air counts as still (off the active rectangle)
constexpr float kSettled = 0.004f;   // a change this small is dropped: that cell is back at rest
constexpr float kRollCell = 7.0f;    // metres across one wobble of the rolling

// A repeatable number 0..1 for a lattice point (the same on every machine:
// integer maths only). shaders/lighting_ubo.glsl mistLattice is the same.
float lattice(int x, int z) {
    auto h = static_cast<uint32_t>(x) * 0x8da6b343u ^ static_cast<uint32_t>(z) * 0xd8163841u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffffffu) / static_cast<float>(0xffffffu);
}

// Smooth value noise 0..1.
float valueNoise(float x, float z) {
    const float fx = std::floor(x), fz = std::floor(z);
    const int ix = static_cast<int>(fx), iz = static_cast<int>(fz);
    float tx = x - fx, tz = z - fz;
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);
    const float a = lattice(ix, iz), b = lattice(ix + 1, iz), c = lattice(ix, iz + 1), d = lattice(ix + 1, iz + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

// How heavy the mist moves (GroundMistSettings::heaviness, task 96d). Every number below is 1 (or
// round 2's own) at heaviness 0, so 0 is exactly the 96b mist.
//  - burst: a gust's air reaches the mist over this many seconds instead of in one step: the mist
//    is pushed by moving air and takes a moment to get going (inertia), it is not kicked.
//  - mass: pushes and gusts give it this much less speed for the same shove.
//  - the bank's pressure (slump) drives a wave in a liquid: it overshoots and sloshes back. Mist is
//    too light and too draggy for that wave: the force is weaker, and a bank creeps out into the
//    gap instead (a little more spreading between neighbours), so it settles without a swing.
//  - softer: the air blurs more between neighbours (a gust's edge is soft, not a sharp jet), curls
//    are lazier, and the eddies behind a runner beat slower.
// Why: smoke and fog are carried by the air (a passive density in a damped flow: Bridson, "Fluid
// Simulation for Computer Graphics", 2nd ed. 2015, the smoke chapter; Stam, "Stable Fluids",
// SIGGRAPH 1999), while water has a free surface whose own weight makes waves. Round 2 leant on the
// wave (shallow water) for the roll-back, and that wave is what read as "liquid". This code is our own.
struct Heavy {
    float burst, mass, slumpForce, creep, airBlur, swirl, beat, drag;
};
Heavy heavyOf(const GroundMistSettings& s) {
    const float h = std::clamp(s.heaviness, 0.0f, 3.0f);
    return { kStep + 0.3f * h,          // 0.3 s at 1
             1.0f + 0.1f * h,           // a tenth less speed at 1
             1.0f / (1.0f + 3.0f * h),  // a quarter of the wave force at 1
             0.03f + 0.01f * h,         // per step, between neighbours (round 2: 0.03)
             std::min(0.2f + 0.12f * h, 0.5f),
             1.0f / (1.0f + 0.7f * h),
             1.0f / (1.0f + 0.8f * h),
             1.0f + 0.1f * h };
}

} // namespace

namespace {
void sanitize(GroundMistSettings& s) {
    s.size = std::clamp<uint32_t>(s.size, 16, 512);
    s.extent = std::max(s.extent, 1.0f);
    s.drawDetail = std::clamp<uint32_t>(s.drawDetail, 1, 4);
    s.drawSteps = std::clamp(s.drawSteps, 1, 16);
    s.heaviness = std::clamp(s.heaviness, 0.0f, 3.0f);
}
} // namespace

GroundMist::GroundMist(const GroundMistSettings& settings) : m_settings(settings) {
    sanitize(m_settings);
    reset();
}

void GroundMist::configure(const GroundMistSettings& settings) {
    const uint32_t before = m_settings.size;
    const float extentBefore = m_settings.extent;
    m_settings = settings;
    sanitize(m_settings);
    m_drawnStale = true;
    if (m_settings.size != before || m_settings.extent != extentBefore) {
        m_placed = false; // cells are a different size: place the map again
        reset();
    }
}

void GroundMist::setGround(std::function<float(float x, float z)> ground) {
    m_ground = std::move(ground);
    m_drawnStale = true;
    const int n = static_cast<int>(m_settings.size);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) m_cells[at(x, z)].ground = groundAt(m_originCell.x + x, m_originCell.y + z);
}

float GroundMist::groundAt(int cx, int cz) const {
    if (!m_ground) return m_settings.baseHeight;
    const float c = cellSize();
    return m_ground((static_cast<float>(cx) + 0.5f) * c, (static_cast<float>(cz) + 0.5f) * c);
}

glm::vec2 GroundMist::driftVelocity() const { return glm::vec2(m_settings.drift, 0.0f) + m_windFelt * std::max(m_settings.windResponse, 0.0f); }

float GroundMist::rollReach() const {
    return std::clamp(std::max(m_settings.turbulence, 0.0f) * (0.6f + 0.25f * glm::length(driftVelocity())), 0.0f, 3.0f);
}

float GroundMist::restAt(float x, float z) const {
    // Drifted with the wind, then rolled: a slow warp of where the pattern is read, so banks bulge,
    // curl and stretch as they go instead of sliding by like a picture.
    float px = x - m_shift.x, pz = z - m_shift.y;
    if (const float reach = rollReach(); reach > 0.0f) {
        const float rx = px / kRollCell, rz = pz / kRollCell;
        const float wx = valueNoise(rx + m_roll, rz) - 0.5f, wz = valueNoise(rx + 19.3f, rz - m_roll * 0.8f) - 0.5f;
        px += wx * 2.0f * reach;
        pz += wz * 2.0f * reach;
    }
    const float patch = std::max(m_settings.patchSize, 0.25f);
    const float u = px / patch, v = pz / patch;
    // Two sizes of patch: big banks with smaller wisps on them.
    const float n = valueNoise(u, v) * 0.65f + valueNoise(u * 2.7f + 31.0f, v * 2.7f - 17.0f) * 0.35f;
    // coverage 0: only the densest tenth shows; coverage 1: everything is at least half full.
    const float cover = std::clamp(m_settings.coverage, 0.0f, 1.0f);
    const float low = 0.9f - cover * 1.3f; // noise value where mist starts
    return std::clamp((n - low) / 0.5f, 0.0f, 1.0f);
}

float GroundMist::restAtCell(int x, int z) const {
    const float c = cellSize();
    return restAt((static_cast<float>(m_originCell.x + x) + 0.5f + m_driftCells.x) * c, (static_cast<float>(m_originCell.y + z) + 0.5f + m_driftCells.y) * c);
}

void GroundMist::reset() {
    const size_t count = static_cast<size_t>(m_settings.size) * m_settings.size;
    m_cells.assign(count, Cell{});
    m_velocity.assign(count, glm::vec2(0.0f));
    m_scratchMist.assign(count, 0.0f);
    m_scratchVelocity.assign(count, glm::vec2(0.0f));
    m_curl.assign(count, 0.0f);
    m_rest.assign(count, 0.0f);
    m_drawnStale = true;
    const int n = static_cast<int>(m_settings.size);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) m_cells[at(x, z)].ground = groundAt(m_originCell.x + x, m_originCell.y + z);
}

void GroundMist::follow(const glm::vec3& focus) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const glm::ivec2 want(static_cast<int>(std::floor(focus.x / c)) - n / 2, static_cast<int>(std::floor(focus.z / c)) - n / 2);
    if (!m_placed) {
        m_placed = true;
        m_originCell = want;
        reset();
        return;
    }
    const glm::ivec2 shift = want - m_originCell;
    if (shift == glm::ivec2(0)) return;
    m_drawnStale = true;
    if (std::abs(shift.x) >= n || std::abs(shift.y) >= n) { // a teleport: nothing of the old map is left
        m_originCell = want;
        reset();
        return;
    }
    // Move what stays; what comes in is at rest.
    std::vector<Cell> cells(m_cells.size());
    std::vector<glm::vec2> velocity(m_velocity.size(), glm::vec2(0.0f));
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int ox = x + shift.x, oz = z + shift.y; // where this cell was in the old map
            if (ox >= 0 && ox < n && oz >= 0 && oz < n) {
                cells[at(x, z)] = m_cells[at(ox, oz)];
                velocity[at(x, z)] = m_velocity[at(ox, oz)];
            } else {
                cells[at(x, z)] = { 0.0f, groundAt(want.x + x, want.y + z) };
            }
        }
    m_cells.swap(cells);
    m_velocity.swap(velocity);
    m_originCell = want;
}

void GroundMist::push(const glm::vec3& position, float radius, const glm::vec3& velocity) {
    if (radius <= 0.0f || m_settings.pushStrength <= 0.0f) return;
    if (m_pushes.size() < 256) m_pushes.push_back({ position, radius, velocity });
}

void GroundMist::gust(const glm::vec3& origin, const glm::vec3& direction, float strength, float radius, float spread) {
    if (radius <= 0.0f || strength <= 0.0f || m_settings.gustStrength <= 0.0f || m_gusts.size() >= 64) return;
    glm::vec2 d(direction.x, direction.z);
    const float len = glm::length(d);
    d = len > 1e-4f ? d / len : glm::vec2(0.0f);
    const float burst = heavyOf(m_settings).burst;
    m_gusts.push_back({ origin, d, strength, radius, std::clamp(spread, 0.0f, 1.0f), burst, burst });
}

void GroundMist::update(float dt) {
    m_carry += std::max(dt, 0.0f);
    int steps = 0;
    while (m_carry >= kStep && steps < kMaxStepsPerUpdate) {
        step(kStep);
        m_carry -= kStep;
        ++steps;
    }
    if (steps > 0) m_drawnStale = true;
    if (m_carry > kStep) m_carry = 0.0f; // a hitch: drop the rest
    m_pushes.clear();
}

void GroundMist::applyPushes(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const float wake = std::max(m_settings.wake, 0.0f);
    const Heavy heavy = heavyOf(m_settings);
    m_pushesLanded = 0;
    for (const Push& p : m_pushes) {
        bool landed = false;
        // A push reaches a little past the thing itself: the air it shoves. A fast thing shoves further.
        const glm::vec2 along(p.velocity.x, p.velocity.z);
        const float speed = glm::length(along);
        const float reach = p.radius * (2.5f + std::min(speed, 8.0f) * 0.15f * wake) + c;
        const float gx = p.position.x / c - static_cast<float>(m_originCell.x) - m_driftCells.x, gz = p.position.z / c - static_cast<float>(m_originCell.y) - m_driftCells.y;
        const int x0 = std::max(static_cast<int>(std::floor(gx - reach / c)), 0), x1 = std::min(static_cast<int>(std::ceil(gx + reach / c)), n - 1);
        const int z0 = std::max(static_cast<int>(std::floor(gz - reach / c)), 0), z1 = std::min(static_cast<int>(std::ceil(gz + reach / c)), n - 1);
        // Outwards: the body's own room (a still thing still makes a dent) plus a bow wave that grows
        // with speed; along: the air dragged with it, which is what leaves the wake behind a runner.
        const float outwards = 0.9f + 0.75f * speed * wake;
        const float drag = 0.85f * wake;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                Cell& cell = m_cells[at(x, z)];
                // Above the mist's top here, or under the ground: no push.
                const float top = cell.ground + m_settings.thickness + p.radius;
                if (p.position.y > top || p.position.y < cell.ground - p.radius) continue;
                const glm::vec2 d((static_cast<float>(x) + 0.5f - gx) * c, (static_cast<float>(z) + 0.5f - gz) * c);
                const float dist = glm::length(d);
                if (dist >= reach) continue;
                landed = true;
                float w = 1.0f - dist / reach;
                w *= w * m_settings.pushStrength;
                const glm::vec2 out = dist > 1e-4f ? d / dist : glm::vec2(0.0f);
                glm::vec2& v = m_velocity[at(x, z)];
                v += (out * outwards + along * drag) * (w * dt * 14.0f / heavy.mass);
                // Behind a mover the air rolls in from both sides in two eddies that turn opposite
                // ways and take turns being the stronger (a vortex street), so the wake swirls.
                if (speed > 0.5f && wake > 0.0f) {
                    const glm::vec2 dir = along / speed;
                    const float behind = -glm::dot(out, dir);
                    if (behind > 0.0f) {
                        const float side = dir.x * out.y - dir.y * out.x > 0.0f ? 1.0f : -1.0f;
                        const float beat = 1.0f + 0.8f * side * std::sin(m_time * speed * 2.6f * heavy.beat);
                        v += glm::vec2(-out.y, out.x) * (side * speed * wake * 0.5f * behind * beat * w * dt * 14.0f / heavy.mass);
                    }
                }
                // Where the body itself is there is no room for mist.
                if (dist < p.radius) {
                    const float rest = restAtCell(x, z);
                    const float here = rest + cell.change;
                    cell.change = here * std::max(0.0f, 1.0f - w * dt * 10.0f) - rest;
                }
            }
        if (landed) ++m_pushesLanded;
    }
}

// Gusts: one shove of air each, spread over its burst (one step at heaviness 0: the moment it is
// fired). Done gusts are dropped.
void GroundMist::applyGusts(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const float mass = heavyOf(m_settings).mass;
    for (Gust& g : m_gusts) {
        const float share = std::min(dt, g.left) / g.length; // this step's part of the burst
        g.left -= dt;
        const float gx = g.origin.x / c - static_cast<float>(m_originCell.x) - m_driftCells.x, gz = g.origin.z / c - static_cast<float>(m_originCell.y) - m_driftCells.y;
        const float r = g.radius;
        const int x0 = std::max(static_cast<int>(std::floor(gx - r / c)), 0), x1 = std::min(static_cast<int>(std::ceil(gx + r / c)), n - 1);
        const int z0 = std::max(static_cast<int>(std::floor(gz - r / c)), 0), z1 = std::min(static_cast<int>(std::ceil(gz + r / c)), n - 1);
        const bool blast = g.direction == glm::vec2(0.0f);
        // How wide it fans: the cosine of its half angle (spread 1: 90 degrees each side).
        const float edge = std::cos(g.spread * 1.5707964f);
        const float strength = g.strength * m_settings.gustStrength * share / mass;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                const Cell& cell = m_cells[at(x, z)];
                // Air from above the mist's top (by more than the gust's own reach down) misses it.
                if (g.origin.y > cell.ground + m_settings.thickness + r * 0.5f || g.origin.y < cell.ground - 1.0f) continue;
                const glm::vec2 d((static_cast<float>(x) + 0.5f - gx) * c, (static_cast<float>(z) + 0.5f - gz) * c);
                const float dist = glm::length(d);
                if (dist >= r) continue;
                const glm::vec2 out = dist > 1e-4f ? d / dist : (blast ? glm::vec2(0.0f) : g.direction);
                float w = 1.0f - dist / r;
                w = w * std::sqrt(w); // strong near, soft at the end of its reach
                glm::vec2 push = out;
                if (!blast) {
                    // Only ahead of the swing, softly at the fan's sides; near the origin all of it moves.
                    const float ahead = glm::dot(out, g.direction);
                    const float t = std::clamp((ahead - (edge - 0.25f)) / 0.3f, 0.0f, 1.0f);
                    const float near = std::clamp(1.0f - dist / (c * 2.0f), 0.0f, 1.0f);
                    w *= std::max(t * t * (3.0f - 2.0f * t), near);
                    push = g.direction * 0.7f + out * 0.3f; // mostly along the swing, fanning out a little
                    const float len = glm::length(push);
                    push = len > 1e-4f ? push / len : g.direction;
                }
                m_velocity[at(x, z)] += push * (strength * w);
            }
    }
    m_gusts.erase(std::remove_if(m_gusts.begin(), m_gusts.end(), [](const Gust& g) { return g.left <= 1e-6f; }), m_gusts.end());
}

// Stirred air keeps turning (vorticity confinement: Fedkiw, Stam and Jensen, "Visual Simulation of
// Smoke", SIGGRAPH 2001: a force that feeds the curl back where the grid's blur would smooth it
// away), and a bank of shoved mist pushes air away from itself (shallow water: the layer's extra
// height is its pressure), so it slumps back into the gap.
void GroundMist::swirlAndSlump(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const int ax0 = m_active[0], az0 = m_active[1], ax1 = m_active[2], az1 = m_active[3];
    auto vel = [&](int x, int z) { return m_velocity[at(std::clamp(x, 0, n - 1), std::clamp(z, 0, n - 1))]; };
    auto change = [&](int x, int z) { return m_cells[at(std::clamp(x, ax0, ax1), std::clamp(z, az0, az1))].change; };
    const Heavy heavy = heavyOf(m_settings);
    const float swirl = std::max(m_settings.swirl, 0.0f) * 0.6f * heavy.swirl;
    if (swirl > 0.0f) {
        for (int z = az0; z <= az1; ++z)
            for (int x = ax0; x <= ax1; ++x)
                m_curl[at(x, z)] = ((vel(x + 1, z).y - vel(x - 1, z).y) - (vel(x, z + 1).x - vel(x, z - 1).x)) * (0.5f / c);
        auto curl = [&](int x, int z) { return std::abs(m_curl[at(std::clamp(x, ax0, ax1), std::clamp(z, az0, az1))]); };
        for (int z = az0; z <= az1; ++z)
            for (int x = ax0; x <= ax1; ++x) {
                const float w = m_curl[at(x, z)];
                if (w == 0.0f) continue;
                glm::vec2 g(curl(x + 1, z) - curl(x - 1, z), curl(x, z + 1) - curl(x, z - 1));
                const float len = glm::length(g);
                if (len < 1e-6f) continue;
                g /= len;
                m_velocity[at(x, z)] += glm::vec2(g.y, -g.x) * (w * swirl * c * 12.0f * dt);
            }
    }
    // A little blur of the air and the mist between neighbours (viscosity): it keeps the grid's
    // neighbours talking, so no checkerboard grows out of the centred differences above and below.
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            const glm::vec2 avg = (vel(x + 1, z) + vel(x - 1, z) + vel(x, z + 1) + vel(x, z - 1)) * 0.25f;
            m_scratchVelocity[at(x, z)] = m_velocity[at(x, z)] + (avg - m_velocity[at(x, z)]) * heavy.airBlur;
            const float mavg = (change(x + 1, z) + change(x - 1, z) + change(x, z + 1) + change(x, z - 1)) * 0.25f;
            m_scratchMist[at(x, z)] = m_cells[at(x, z)].change + (mavg - m_cells[at(x, z)].change) * heavy.creep;
        }
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            m_velocity[at(x, z)] = m_scratchVelocity[at(x, z)];
            m_cells[at(x, z)].change = m_scratchMist[at(x, z)];
        }
    const float slump = std::max(m_settings.slump, 0.0f) * 2.0f * heavy.slumpForce; // m/s^2 per unit of extra mist across a metre
    if (slump > 0.0f)
        for (int z = az0; z <= az1; ++z)
            for (int x = ax0; x <= ax1; ++x)
                m_velocity[at(x, z)] -= glm::vec2(change(x + 1, z) - change(x - 1, z), change(x, z + 1) - change(x, z - 1)) * (0.5f / c * slump * dt);
}

// The air carries the mist and itself along: each cell takes what was upstream of it one step ago
// (semi-Lagrangian, stable at any speed). The whole layer also drifts with the wind. Then the layer
// thins where the air spreads out and piles up where it meets (the mist is kept, not lost).
void GroundMist::advect(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const float perCell = dt / c;
    const float last = static_cast<float>(n - 1);
    const int ax0 = m_active[0], az0 = m_active[1], ax1 = m_active[2], az1 = m_active[3];
    // The drift moves the change grid itself (step(), in whole cells, so it blurs nothing), and the
    // resting pattern is a formula of the drifted place: here only the stirred air carries things. It
    // brings the resting mist and the change from upstream, so a swirl turns the mist's own banks and
    // wisps, not only the hole.
    auto rest = [&](float sx, float sz) {
        const float cx = std::clamp(sx, static_cast<float>(ax0), static_cast<float>(ax1)), cz = std::clamp(sz, static_cast<float>(az0), static_cast<float>(az1));
        const int x0 = static_cast<int>(cx), z0 = static_cast<int>(cz);
        const int x1 = std::min(x0 + 1, ax1), z1 = std::min(z0 + 1, az1);
        const float tx = cx - static_cast<float>(x0), tz = cz - static_cast<float>(z0);
        const float top = m_rest[at(x0, z0)] + (m_rest[at(x1, z0)] - m_rest[at(x0, z0)]) * tx;
        const float bottom = m_rest[at(x0, z1)] + (m_rest[at(x1, z1)] - m_rest[at(x0, z1)]) * tx;
        return top + (bottom - top) * tz;
    };
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            const size_t i = at(x, z);
            const glm::vec2 v = m_velocity[i];
            if (v == glm::vec2(0.0f)) { // still air: nothing arrives but what is here
                m_scratchMist[i] = m_rest[i] + m_cells[i].change;
                m_scratchVelocity[i] = v;
                continue;
            }
            const float sx = static_cast<float>(x) - v.x * perCell, sz = static_cast<float>(z) - v.y * perCell;
            const float restUp = rest(sx, sz);
            if (sx < 0.0f || sz < 0.0f || sx > last || sz > last) { // from off the map: mist at rest, still air
                m_scratchMist[i] = restUp;
                m_scratchVelocity[i] = glm::vec2(0.0f);
                continue;
            }
            const int x0 = static_cast<int>(sx), z0 = static_cast<int>(sz);
            const int x1 = std::min(x0 + 1, n - 1), z1 = std::min(z0 + 1, n - 1);
            const float tx = sx - static_cast<float>(x0), tz = sz - static_cast<float>(z0);
            const size_t a = at(x0, z0), b = at(x1, z0), cc = at(x0, z1), d = at(x1, z1);
            const float w00 = (1.0f - tx) * (1.0f - tz), w10 = tx * (1.0f - tz), w01 = (1.0f - tx) * tz, w11 = tx * tz;
            m_scratchMist[i] = restUp + m_cells[a].change * w00 + m_cells[b].change * w10 + m_cells[cc].change * w01 + m_cells[d].change * w11;
            m_scratchVelocity[i] = m_velocity[a] * w00 + m_velocity[b] * w10 + m_velocity[cc] * w01 + m_velocity[d] * w11;
        }
    // Spreading air thins the layer, meeting air piles it up: d(mist)/dt = -mist * div(v).
    auto vel = [&](int x, int z) { return m_scratchVelocity[at(std::clamp(x, ax0, ax1), std::clamp(z, az0, az1))]; };
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            const size_t i = at(x, z);
            const float div = (vel(x + 1, z).x - vel(x - 1, z).x + vel(x, z + 1).y - vel(x, z - 1).y) * (0.5f / c);
            float here = m_scratchMist[i]; // all the mist that arrived here
            if (div != 0.0f) here *= std::exp(-std::clamp(div * dt, -0.5f, 0.5f));
            m_cells[i].change = std::clamp(here, 0.0f, GroundMist::kMostMist) - m_rest[i];
            m_velocity[i] = m_scratchVelocity[i];
        }
}

// The rectangle of cells where air moves, mist is off its rest, or something pushes this step,
// grown by a margin the air can cross in one step. False when everything is at rest.
// The change and the air move `by` whole cells downwind (the ground stays where it is); what comes in
// at the upwind edge is at rest.
void GroundMist::shiftChange(const glm::ivec2& by) {
    const int n = static_cast<int>(m_settings.size);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int ox = x - by.x, oz = z - by.y;
            const bool inside = ox >= 0 && ox < n && oz >= 0 && oz < n;
            m_scratchMist[at(x, z)] = inside ? m_cells[at(ox, oz)].change : 0.0f;
            m_scratchVelocity[at(x, z)] = inside ? m_velocity[at(ox, oz)] : glm::vec2(0.0f);
        }
    for (size_t i = 0; i < m_cells.size(); ++i) {
        m_cells[i].change = m_scratchMist[i];
        m_velocity[i] = m_scratchVelocity[i];
    }
}

bool GroundMist::findActive() {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    int x0 = n, z0 = n, x1 = -1, z1 = -1;
    for (int z = 0; z < n; ++z) {
        const glm::vec2* row = &m_velocity[at(0, z)];
        const Cell* cells = &m_cells[at(0, z)];
        int first = -1, lastX = -1;
        for (int x = 0; x < n; ++x)
            if (row[x].x != 0.0f || row[x].y != 0.0f || cells[x].change != 0.0f) {
                if (first < 0) first = x;
                lastX = x;
            }
        if (first >= 0) {
            x0 = std::min(x0, first);
            x1 = std::max(x1, lastX);
            z0 = std::min(z0, z);
            z1 = std::max(z1, z);
        }
    }
    auto include = [&](const glm::vec3& p, float reach) {
        const float gx = p.x / c - static_cast<float>(m_originCell.x) - m_driftCells.x, gz = p.z / c - static_cast<float>(m_originCell.y) - m_driftCells.y;
        x0 = std::min(x0, static_cast<int>(std::floor(gx - reach / c)));
        x1 = std::max(x1, static_cast<int>(std::ceil(gx + reach / c)));
        z0 = std::min(z0, static_cast<int>(std::floor(gz - reach / c)));
        z1 = std::max(z1, static_cast<int>(std::ceil(gz + reach / c)));
    };
    for (const Push& p : m_pushes) include(p.position, p.radius * 4.0f + c);
    for (const Gust& g : m_gusts) include(g.origin, g.radius + c);
    if (x1 < x0 || z1 < z0) return false;
    constexpr int kMargin = 3;
    m_active = { std::clamp(x0 - kMargin, 0, n - 1), std::clamp(z0 - kMargin, 0, n - 1), std::clamp(x1 + kMargin, 0, n - 1), std::clamp(z1 + kMargin, 0, n - 1) };
    return m_active[2] >= m_active[0] && m_active[3] >= m_active[1];
}

void GroundMist::step(float dt) {
    m_time += dt;
    ++m_steps;
    // A heavier mist takes a moment to feel a change of wind (heaviness 0: at once, round 2).
    if (const float lag = 0.6f * m_settings.heaviness; lag > 0.0f) m_windFelt += (m_wind - m_windFelt) * (1.0f - std::exp(-dt / lag));
    else m_windFelt = m_wind;
    // The whole layer drifts with the wind and rolls; that is a formula, nothing to step per cell.
    m_shift += driftVelocity() * dt;
    // The change grid drifts too: a fraction of a cell is an offset (where it is drawn and read), whole
    // cells move its contents. Exact, so a drifting hole keeps its shape.
    m_driftCells += driftVelocity() * (dt / cellSize());
    const glm::ivec2 whole(static_cast<int>(std::floor(m_driftCells.x)), static_cast<int>(std::floor(m_driftCells.y)));
    if (whole != glm::ivec2(0)) {
        m_driftCells -= glm::vec2(whole);
        shiftChange(whole);
    }
    m_roll += dt * (0.04f + 0.03f * glm::length(driftVelocity())) * std::max(m_settings.turbulence, 0.0f);
    if (m_pushes.empty()) m_pushesLanded = 0;
    if (!findActive()) {
        m_gusts.clear();
        return;
    }
    // The resting pattern under the active cells, once a step.
    for (int z = m_active[1]; z <= m_active[3]; ++z)
        for (int x = m_active[0]; x <= m_active[2]; ++x) m_rest[at(x, z)] = restAtCell(x, z);
    applyPushes(dt);
    applyGusts(dt);
    swirlAndSlump(dt);
    advect(dt);
    const float keep = std::exp(-m_settings.drag * heavyOf(m_settings).drag * dt);
    // Grows back towards the resting pattern.
    const float settle = std::exp(-std::max(m_settings.refill, 0.0f) * dt);
    for (int z = m_active[1]; z <= m_active[3]; ++z)
        for (int x = m_active[0]; x <= m_active[2]; ++x) {
            const size_t i = at(x, z);
            glm::vec2& v = m_velocity[i];
            v *= keep;
            if (std::abs(v.x) < kStill && std::abs(v.y) < kStill) v = glm::vec2(0.0f); // at rest: off the active rectangle
            float& change = m_cells[i].change;
            change *= settle;
            if (std::abs(change) < kSettled && v == glm::vec2(0.0f)) change = 0.0f;
        }
}

float GroundMist::groundUnder(float x, float z) const {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const int cx = static_cast<int>(std::floor(x / c)) - m_originCell.x, cz = static_cast<int>(std::floor(z / c)) - m_originCell.y;
    if (cx < 0 || cz < 0 || cx >= n || cz >= n) return m_settings.baseHeight;
    return m_cells[at(cx, cz)].ground;
}

float GroundMist::mistAt(float x, float z) const {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const float gx = x / c - static_cast<float>(m_originCell.x) - 0.5f - m_driftCells.x, gz = z / c - static_cast<float>(m_originCell.y) - 0.5f - m_driftCells.y;
    if (gx < -0.5f || gz < -0.5f || gx > static_cast<float>(n) - 0.5f || gz > static_cast<float>(n) - 0.5f) return 0.0f;
    const float sx = std::clamp(gx, 0.0f, static_cast<float>(n - 1)), sz = std::clamp(gz, 0.0f, static_cast<float>(n - 1));
    const int x0 = static_cast<int>(sx), z0 = static_cast<int>(sz);
    const int x1 = std::min(x0 + 1, n - 1), z1 = std::min(z0 + 1, n - 1);
    const float tx = sx - static_cast<float>(x0), tz = sz - static_cast<float>(z0);
    const float top = m_cells[at(x0, z0)].change + (m_cells[at(x1, z0)].change - m_cells[at(x0, z0)].change) * tx;
    const float bottom = m_cells[at(x0, z1)].change + (m_cells[at(x1, z1)].change - m_cells[at(x0, z1)].change) * tx;
    return std::clamp(restAt(x, z) + top + (bottom - top) * tz, 0.0f, GroundMist::kMostMist);
}

glm::vec2 GroundMist::stirAt(float x, float z) const {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const int cx = static_cast<int>(std::floor(x / c - m_driftCells.x)) - m_originCell.x, cz = static_cast<int>(std::floor(z / c - m_driftCells.y)) - m_originCell.y;
    if (cx < 0 || cz < 0 || cx >= n || cz >= n) return glm::vec2(0.0f);
    return m_velocity[at(cx, cz)];
}

glm::vec2 GroundMist::drawnCell(uint32_t x, uint32_t z) const {
    // ground_mist_bake.comp does the same for each drawn cell. The ground from the map's cells, the
    // change from the drifted change grid; both blended between their four nearest cells (clamped at
    // the map's edge), the mist faded out over the map's last four cells.
    const float n = static_cast<float>(m_settings.size);
    const int last = static_cast<int>(m_settings.size) - 1;
    auto blend = [&](float gx, float gz, auto get) {
        gx = std::clamp(gx, 0.0f, n - 1.0f);
        gz = std::clamp(gz, 0.0f, n - 1.0f);
        const int x0 = static_cast<int>(gx), z0 = static_cast<int>(gz);
        const int x1 = std::min(x0 + 1, last), z1 = std::min(z0 + 1, last);
        const float tx = gx - static_cast<float>(x0), tz = gz - static_cast<float>(z0);
        const float top = get(at(x0, z0)) + (get(at(x1, z0)) - get(at(x0, z0))) * tx;
        const float bottom = get(at(x0, z1)) + (get(at(x1, z1)) - get(at(x0, z1))) * tx;
        return top + (bottom - top) * tz;
    };
    const float drawnCell = cellSize() / static_cast<float>(m_settings.drawDetail);
    const glm::vec2 o = origin();
    const float wx = o.x + (static_cast<float>(x) + 0.5f) * drawnCell, wz = o.y + (static_cast<float>(z) + 0.5f) * drawnCell;
    const float gx = (wx - o.x) / cellSize() - 0.5f, gz = (wz - o.y) / cellSize() - 0.5f;
    const float ground = blend(gx, gz, [&](size_t i) { return m_cells[i].ground; });
    const float change = blend(gx - m_driftCells.x, gz - m_driftCells.y, [&](size_t i) { return m_cells[i].change; });
    const float edge = std::min(std::min(gx, n - 1.0f - gx), std::min(gz, n - 1.0f - gz));
    return glm::vec2(std::clamp(restAt(wx, wz) + change, 0.0f, kMostMist) * std::clamp(edge * 0.25f, 0.0f, 1.0f), ground);
}

glm::vec2 GroundMist::drawnAt(float x, float z) const {
    // lighting_ubo.glsl groundMistAt: the drawn grid, blended between its four nearest cells.
    const uint32_t side = drawnSize();
    if (m_drawnStale || m_drawn.size() != static_cast<size_t>(side) * side) {
        m_drawn.resize(static_cast<size_t>(side) * side);
        for (uint32_t cz = 0; cz < side; ++cz)
            for (uint32_t cx = 0; cx < side; ++cx) m_drawn[static_cast<size_t>(cz) * side + cx] = drawnCell(cx, cz);
        m_drawnStale = false;
    }
    const float n = static_cast<float>(side);
    const float perMetre = static_cast<float>(m_settings.drawDetail) / cellSize();
    const glm::vec2 o = origin();
    const float gx = (x - o.x) * perMetre - 0.5f, gz = (z - o.y) * perMetre - 0.5f;
    if (gx < 0.0f || gz < 0.0f || gx > n - 1.0f || gz > n - 1.0f) return glm::vec2(0.0f, -1e6f);
    const auto last = static_cast<uint32_t>(side - 1);
    const auto x0 = static_cast<uint32_t>(gx), z0 = static_cast<uint32_t>(gz);
    const uint32_t x1 = std::min(x0 + 1, last), z1 = std::min(z0 + 1, last);
    const float tx = gx - static_cast<float>(x0), tz = gz - static_cast<float>(z0);
    auto cell = [&](uint32_t cx, uint32_t cz) { return m_drawn[static_cast<size_t>(cz) * side + cx]; };
    const glm::vec2 top = cell(x0, z0) + (cell(x1, z0) - cell(x0, z0)) * tx;
    const glm::vec2 bottom = cell(x0, z1) + (cell(x1, z1) - cell(x0, z1)) * tx;
    return top + (bottom - top) * tz;
}

float GroundMist::seeThrough(const glm::vec3& ro, const glm::vec3& rd, float dist, float amount, int steps) const {
    const float extinction = m_settings.density * amount;
    if (extinction <= 0.0f) return 1.0f;
    float low = m_cells.front().ground, high = low;
    for (const Cell& c : m_cells) {
        low = std::min(low, c.ground);
        high = std::max(high, c.ground);
    }
    low -= 0.05f;
    high += m_settings.thickness * kMostMist + 0.05f;
    float t0 = 0.0f, t1 = dist < 0.0f ? 1e5f : dist;
    auto clip = [&](float o, float d, float mn, float mx) {
        if (std::abs(d) > 1e-6f) {
            const float a = (mn - o) / d, b = (mx - o) / d;
            t0 = std::max(t0, std::min(a, b));
            t1 = std::min(t1, std::max(a, b));
            return true;
        }
        return o >= mn && o <= mx;
    };
    const glm::vec2 boxMin = origin(), boxMax = boxMin + glm::vec2(m_settings.extent);
    if (!clip(ro.y, rd.y, low, high) || !clip(ro.x, rd.x, boxMin.x, boxMax.x) || !clip(ro.z, rd.z, boxMin.y, boxMax.y) || t1 <= t0) return 1.0f;
    if (steps < 1) steps = m_settings.drawSteps;
    const float step = (t1 - t0) / static_cast<float>(steps);
    float depth = 0.0f;
    for (int s = 0; s < steps; ++s) {
        const glm::vec3 p0 = ro + rd * (t0 + step * static_cast<float>(s)), p1 = p0 + rd * step;
        const glm::vec2 m = drawnAt((p0.x + p1.x) * 0.5f, (p0.z + p1.z) * 0.5f);
        const float top = m_settings.thickness * m.x;
        if (top <= 1e-3f) continue;
        const float h0 = std::min(p0.y, p1.y) - m.y, h1 = std::max(p0.y, p1.y) - m.y;
        const float span = std::max(h1 - h0, 1e-3f);
        if (h0 >= top || h1 <= 0.0f) continue;
        const float sa = 1.0f - std::clamp(h0, 0.0f, top) / top, sb = 1.0f - std::clamp(h1, 0.0f, top) / top;
        const float inside = top * ((sa * sa * sa - 0.5f * sa * sa * sa * sa) - (sb * sb * sb - 0.5f * sb * sb * sb * sb));
        depth += extinction * m.x * inside / span * step;
    }
    return std::exp(-depth);
}

float GroundMist::fastestStir() const {
    float most = 0.0f;
    for (const glm::vec2& v : m_velocity) most = std::max(most, glm::length(v));
    return most;
}

glm::vec2 GroundMist::totalStir() const {
    glm::vec2 sum(0.0f);
    for (const glm::vec2& v : m_velocity) sum += v;
    return sum;
}

float GroundMist::disturbance() const {
    float sum = 0.0f;
    for (const Cell& cell : m_cells) sum += std::abs(cell.change);
    return sum;
}

} // namespace kke
