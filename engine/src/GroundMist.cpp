#include "kke/GroundMist.h"

#include <algorithm>
#include <cmath>

namespace kke {

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kMaxStepsPerUpdate = 4;
constexpr int kPressureSweeps = 12; // Jacobi sweeps: enough for mist to curl round a push at this map size

// A repeatable number 0..1 for a lattice point (the same on every machine:
// integer maths only).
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

} // namespace

GroundMist::GroundMist(const GroundMistSettings& settings) : m_settings(settings) {
    m_settings.size = std::clamp<uint32_t>(m_settings.size, 16, 512);
    m_settings.extent = std::max(m_settings.extent, 1.0f);
    reset();
}

void GroundMist::configure(const GroundMistSettings& settings) {
    const uint32_t before = m_settings.size;
    const float extentBefore = m_settings.extent;
    m_settings = settings;
    m_settings.size = std::clamp<uint32_t>(m_settings.size, 16, 512);
    m_settings.extent = std::max(m_settings.extent, 1.0f);
    if (m_settings.size != before || m_settings.extent != extentBefore) {
        m_placed = false; // cells are a different size: place the map again
        reset();
    }
}

void GroundMist::setGround(std::function<float(float x, float z)> ground) {
    m_ground = std::move(ground);
    const int n = static_cast<int>(m_settings.size);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) m_cells[at(x, z)].ground = groundAt(m_originCell.x + x, m_originCell.y + z);
}

float GroundMist::groundAt(int cx, int cz) const {
    if (!m_ground) return m_settings.baseHeight;
    const float c = cellSize();
    return m_ground((static_cast<float>(cx) + 0.5f) * c, (static_cast<float>(cz) + 0.5f) * c);
}

float GroundMist::restAt(float x, float z) const {
    const float patch = std::max(m_settings.patchSize, 0.25f);
    const float u = (x - m_time * m_settings.drift) / patch, v = z / patch;
    // Two sizes of patch: big banks with smaller wisps on them.
    const float n = valueNoise(u, v) * 0.65f + valueNoise(u * 2.7f + 31.0f, v * 2.7f - 17.0f) * 0.35f;
    // coverage 0: only the densest tenth shows; coverage 1: everything is at least half full.
    const float cover = std::clamp(m_settings.coverage, 0.0f, 1.0f);
    const float low = 0.9f - cover * 1.3f; // noise value where mist starts
    return std::clamp((n - low) / 0.5f, 0.0f, 1.0f);
}

void GroundMist::reset() {
    const size_t count = static_cast<size_t>(m_settings.size) * m_settings.size;
    m_cells.assign(count, Cell{});
    m_velocity.assign(count, glm::vec2(0.0f));
    m_scratchMist.assign(count, 0.0f);
    m_scratchVelocity.assign(count, glm::vec2(0.0f));
    m_pressure.assign(count, 0.0f);
    m_pressureNext.assign(count, 0.0f);
    m_divergence.assign(count, 0.0f);
    m_rest.assign(count, 0.0f);
    m_restRow = 0;
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int cx = m_originCell.x + x, cz = m_originCell.y + z;
            m_rest[at(x, z)] = restAt((static_cast<float>(cx) + 0.5f) * c, (static_cast<float>(cz) + 0.5f) * c);
            m_cells[at(x, z)] = { m_rest[at(x, z)], groundAt(cx, cz) };
        }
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
    if (std::abs(shift.x) >= n || std::abs(shift.y) >= n) { // a teleport: nothing of the old map is left
        m_originCell = want;
        reset();
        return;
    }
    // Move what stays, fill what comes in from the resting pattern.
    std::vector<Cell> cells(m_cells.size());
    std::vector<glm::vec2> velocity(m_velocity.size(), glm::vec2(0.0f));
    std::vector<float> rest(m_rest.size());
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const int ox = x + shift.x, oz = z + shift.y; // where this cell was in the old map
            if (ox >= 0 && ox < n && oz >= 0 && oz < n) {
                cells[at(x, z)] = m_cells[at(ox, oz)];
                velocity[at(x, z)] = m_velocity[at(ox, oz)];
                rest[at(x, z)] = m_rest[at(ox, oz)];
            } else {
                const int cx = want.x + x, cz = want.y + z;
                rest[at(x, z)] = restAt((static_cast<float>(cx) + 0.5f) * c, (static_cast<float>(cz) + 0.5f) * c);
                cells[at(x, z)] = { rest[at(x, z)], groundAt(cx, cz) };
            }
        }
    m_cells.swap(cells);
    m_velocity.swap(velocity);
    m_rest.swap(rest);
    m_originCell = want;
}

void GroundMist::push(const glm::vec3& position, float radius, const glm::vec3& velocity) {
    if (radius <= 0.0f || m_settings.pushStrength <= 0.0f) return;
    if (m_pushes.size() < 256) m_pushes.push_back({ position, radius, velocity });
}

void GroundMist::update(float dt) {
    m_carry += std::max(dt, 0.0f);
    int steps = 0;
    while (m_carry >= kStep && steps < kMaxStepsPerUpdate) {
        step(kStep);
        m_carry -= kStep;
        ++steps;
    }
    if (m_carry > kStep) m_carry = 0.0f; // a hitch: drop the rest
    m_pushes.clear();
}

void GroundMist::applyPushes(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    m_pushesLanded = 0;
    for (const Push& p : m_pushes) {
        bool landed = false;
        // A push reaches a little past the thing itself: the air it shoves.
        const float reach = p.radius * 3.0f + c;
        const float gx = p.position.x / c - static_cast<float>(m_originCell.x), gz = p.position.z / c - static_cast<float>(m_originCell.y);
        const int x0 = std::max(static_cast<int>(std::floor(gx - reach / c)), 0), x1 = std::min(static_cast<int>(std::ceil(gx + reach / c)), n - 1);
        const int z0 = std::max(static_cast<int>(std::floor(gz - reach / c)), 0), z1 = std::min(static_cast<int>(std::ceil(gz + reach / c)), n - 1);
        const glm::vec2 along(p.velocity.x, p.velocity.z);
        const float speed = glm::length(along);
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
                // Outwards (a still thing still clears a hole), faster for a faster thing, and dragged along with it.
                glm::vec2& v = m_velocity[at(x, z)];
                v += (out * (2.5f + speed) + along * 0.8f) * (w * dt * 14.0f);
                // The thing itself leaves no room for mist, and thins it a little further out.
                cell.mist *= std::max(0.0f, 1.0f - w * dt * (dist < p.radius ? 14.0f : 8.0f));
            }
        if (landed) ++m_pushesLanded;
    }
}

// Takes the "piling up" out of the air's motion, so mist flows round a push
// and curls behind it (Stam 1999's projection, a few Jacobi sweeps).
void GroundMist::project() {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    const int ax0 = m_active[0], az0 = m_active[1], ax1 = m_active[2], az1 = m_active[3];
    auto vel = [&](int x, int z) { return m_velocity[at(std::clamp(x, 0, n - 1), std::clamp(z, 0, n - 1))]; };
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x)
            m_divergence[at(x, z)] = 0.5f * c * (vel(x + 1, z).x - vel(x - 1, z).x + vel(x, z + 1).y - vel(x, z - 1).y);
    // Pressure is solved inside the active rectangle; its edge cells mirror inwards (still air outside).
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) m_pressure[at(x, z)] = 0.0f;
    for (int sweep = 0; sweep < kPressureSweeps; ++sweep) {
        for (int z = az0; z <= az1; ++z) {
            const int zm = std::max(z - 1, az0), zp = std::min(z + 1, az1);
            for (int x = ax0; x <= ax1; ++x) {
                const int xm = std::max(x - 1, ax0), xp = std::min(x + 1, ax1);
                m_pressureNext[at(x, z)] =
                    (m_pressure[at(xm, z)] + m_pressure[at(xp, z)] + m_pressure[at(x, zm)] + m_pressure[at(x, zp)] - m_divergence[at(x, z)]) * 0.25f;
            }
        }
        for (int z = az0; z <= az1; ++z)
            for (int x = ax0; x <= ax1; ++x) m_pressure[at(x, z)] = m_pressureNext[at(x, z)];
    }
    auto pr = [&](int x, int z) { return m_pressure[at(std::clamp(x, ax0, ax1), std::clamp(z, az0, az1))]; };
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x)
            m_velocity[at(x, z)] -= glm::vec2(pr(x + 1, z) - pr(x - 1, z), pr(x, z + 1) - pr(x, z - 1)) * (0.5f / c);
}

// The air carries the mist and itself along: each cell takes what was
// upstream of it one step ago (semi-Lagrangian, stable at any speed).
void GroundMist::advect(float dt) {
    const int n = static_cast<int>(m_settings.size);
    const float perCell = dt / cellSize();
    const float last = static_cast<float>(n - 1);
    const int ax0 = m_active[0], az0 = m_active[1], ax1 = m_active[2], az1 = m_active[3];
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            const glm::vec2 v = m_velocity[at(x, z)];
            const size_t i = at(x, z);
            if (v.x == 0.0f && v.y == 0.0f) { // still air (most of the map): nothing moves
                m_scratchMist[i] = m_cells[i].mist;
                m_scratchVelocity[i] = v;
                continue;
            }
            const float sx = std::clamp(static_cast<float>(x) - v.x * perCell, 0.0f, last), sz = std::clamp(static_cast<float>(z) - v.y * perCell, 0.0f, last);
            const int x0 = static_cast<int>(sx), z0 = static_cast<int>(sz);
            const int x1 = std::min(x0 + 1, n - 1), z1 = std::min(z0 + 1, n - 1);
            const float tx = sx - static_cast<float>(x0), tz = sz - static_cast<float>(z0);
            const size_t a = at(x0, z0), b = at(x1, z0), c = at(x0, z1), d = at(x1, z1);
            const float w00 = (1.0f - tx) * (1.0f - tz), w10 = tx * (1.0f - tz), w01 = (1.0f - tx) * tz, w11 = tx * tz;
            m_scratchMist[i] = m_cells[a].mist * w00 + m_cells[b].mist * w10 + m_cells[c].mist * w01 + m_cells[d].mist * w11;
            m_scratchVelocity[i] = m_velocity[a] * w00 + m_velocity[b] * w10 + m_velocity[c] * w01 + m_velocity[d] * w11;
        }
    for (int z = az0; z <= az1; ++z)
        for (int x = ax0; x <= ax1; ++x) {
            m_cells[at(x, z)].mist = m_scratchMist[at(x, z)];
            m_velocity[at(x, z)] = m_scratchVelocity[at(x, z)];
        }
}

// The rectangle of cells where air moves or is pushed this step, grown by a
// margin the air can cross in one step. False when everything is at rest.
bool GroundMist::findActive() {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    int x0 = n, z0 = n, x1 = -1, z1 = -1;
    for (int z = 0; z < n; ++z) {
        const glm::vec2* row = &m_velocity[at(0, z)];
        int first = -1, last = -1;
        for (int x = 0; x < n; ++x)
            if (row[x].x != 0.0f || row[x].y != 0.0f) {
                if (first < 0) first = x;
                last = x;
            }
        if (first >= 0) {
            x0 = std::min(x0, first);
            x1 = std::max(x1, last);
            z0 = std::min(z0, z);
            z1 = std::max(z1, z);
        }
    }
    for (const Push& p : m_pushes) {
        const float reach = p.radius * 3.0f + c;
        const float gx = p.position.x / c - static_cast<float>(m_originCell.x), gz = p.position.z / c - static_cast<float>(m_originCell.y);
        x0 = std::min(x0, static_cast<int>(std::floor(gx - reach / c)));
        x1 = std::max(x1, static_cast<int>(std::ceil(gx + reach / c)));
        z0 = std::min(z0, static_cast<int>(std::floor(gz - reach / c)));
        z1 = std::max(z1, static_cast<int>(std::ceil(gz + reach / c)));
    }
    if (x1 < x0 || z1 < z0) return false;
    constexpr int kMargin = 3;
    m_active = { std::clamp(x0 - kMargin, 0, n - 1), std::clamp(z0 - kMargin, 0, n - 1), std::clamp(x1 + kMargin, 0, n - 1), std::clamp(z1 + kMargin, 0, n - 1) };
    return m_active[2] >= m_active[0] && m_active[3] >= m_active[1];
}

void GroundMist::refreshRest(int rows) {
    const int n = static_cast<int>(m_settings.size);
    const float c = cellSize();
    for (int r = 0; r < rows; ++r) {
        const int z = m_restRow;
        m_restRow = (m_restRow + 1) % n;
        for (int x = 0; x < n; ++x)
            m_rest[at(x, z)] = restAt((static_cast<float>(m_originCell.x + x) + 0.5f) * c, (static_cast<float>(m_originCell.y + z) + 0.5f) * c);
    }
}

void GroundMist::step(float dt) {
    m_time += dt;
    ++m_steps;
    const int n = static_cast<int>(m_settings.size);
    if (m_pushes.empty()) m_pushesLanded = 0;
    if (findActive()) {
        applyPushes(dt);
        project();
        advect(dt);
        const float keep = std::exp(-m_settings.drag * dt);
        for (int z = m_active[1]; z <= m_active[3]; ++z)
            for (int x = m_active[0]; x <= m_active[2]; ++x) {
                glm::vec2& v = m_velocity[at(x, z)];
                v *= keep;
                if (std::abs(v.x) < 0.01f && std::abs(v.y) < 0.01f) v = glm::vec2(0.0f); // at rest: off the active rectangle
            }
    }
    // The resting pattern creeps slowly, so a sixteenth of its rows are worked out again each step.
    refreshRest(std::max(n / 16, 1));
    // Grows back towards the resting pattern.
    const float grow = 1.0f - std::exp(-m_settings.refill * dt);
    for (size_t i = 0; i < m_cells.size(); ++i) m_cells[i].mist += (m_rest[i] - m_cells[i].mist) * grow;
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
    const float gx = x / c - static_cast<float>(m_originCell.x) - 0.5f, gz = z / c - static_cast<float>(m_originCell.y) - 0.5f;
    if (gx < -0.5f || gz < -0.5f || gx > static_cast<float>(n) - 0.5f || gz > static_cast<float>(n) - 0.5f) return 0.0f;
    const float sx = std::clamp(gx, 0.0f, static_cast<float>(n - 1)), sz = std::clamp(gz, 0.0f, static_cast<float>(n - 1));
    const int x0 = static_cast<int>(sx), z0 = static_cast<int>(sz);
    const int x1 = std::min(x0 + 1, n - 1), z1 = std::min(z0 + 1, n - 1);
    const float tx = sx - static_cast<float>(x0), tz = sz - static_cast<float>(z0);
    const float top = m_cells[at(x0, z0)].mist + (m_cells[at(x1, z0)].mist - m_cells[at(x0, z0)].mist) * tx;
    const float bottom = m_cells[at(x0, z1)].mist + (m_cells[at(x1, z1)].mist - m_cells[at(x0, z1)].mist) * tx;
    return top + (bottom - top) * tz;
}

} // namespace kke
