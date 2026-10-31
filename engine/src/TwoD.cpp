#include "kke/TwoD.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace kke {

namespace {
constexpr float kSkin = 1e-4f; // how far apart touching boxes are kept
constexpr uint8_t kSolid = 1, kOneWay = 2, kSet = 4;
} // namespace

// ---- Tilemap

Tilemap::Tilemap(int width, int height, float tileSize, const glm::vec2& origin)
    : m_w(std::max(width, 0)), m_h(std::max(height, 0)), m_tile(std::max(tileSize, 1e-3f)), m_origin(origin) {
    m_cells.assign(size_t(m_w) * size_t(m_h), 0);
}

uint16_t Tilemap::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= m_w || y >= m_h) return 0;
    return m_cells[size_t(y) * size_t(m_w) + size_t(x)];
}

void Tilemap::set(int x, int y, uint16_t tile) {
    if (x < 0 || y < 0 || x >= m_w || y >= m_h) return;
    m_cells[size_t(y) * size_t(m_w) + size_t(x)] = tile;
}

void Tilemap::fromText(const std::vector<std::string>& rows, const std::string& legend) {
    size_t width = 0;
    for (const std::string& r : rows) width = std::max(width, r.size());
    m_w = int(width);
    m_h = int(rows.size());
    m_cells.assign(size_t(m_w) * size_t(m_h), 0);
    for (int row = 0; row < m_h; ++row) {
        const std::string& r = rows[size_t(row)];
        const int y = m_h - 1 - row; // the top row first, y up
        for (int x = 0; x < int(r.size()); ++x) {
            const char c = r[size_t(x)];
            if (c == '.' || c == ' ') continue;
            const size_t i = legend.find(c);
            if (i != std::string::npos) set(x, y, uint16_t(i + 1));
        }
    }
}

uint8_t Tilemap::flags(uint16_t tile) const {
    if (tile == 0) return 0;
    if (tile < m_flags.size() && (m_flags[tile] & kSet)) return m_flags[tile];
    return kSolid;
}

void Tilemap::setSolid(uint16_t tile, bool solid) {
    if (m_flags.size() <= tile) m_flags.resize(size_t(tile) + 1, 0);
    uint8_t f = flags(tile) | kSet;
    m_flags[tile] = solid ? uint8_t(f | kSolid) : uint8_t(f & ~kSolid);
}

bool Tilemap::solid(uint16_t tile) const { return (flags(tile) & kSolid) != 0; }

void Tilemap::setOneWay(uint16_t tile, bool oneWay) {
    if (m_flags.size() <= tile) m_flags.resize(size_t(tile) + 1, 0);
    uint8_t f = flags(tile) | kSet;
    m_flags[tile] = oneWay ? uint8_t(f | kOneWay) : uint8_t(f & ~kOneWay);
}

bool Tilemap::oneWay(uint16_t tile) const { return (flags(tile) & kOneWay) != 0; }

glm::ivec2 Tilemap::cellAt(const glm::vec2& world) const {
    const glm::vec2 c = (world - m_origin) / m_tile;
    return glm::ivec2(int(std::floor(c.x)), int(std::floor(c.y)));
}

std::vector<Tilemap::Box> Tilemap::solidBoxes() const {
    std::vector<Box> out;
    std::vector<uint8_t> used(m_cells.size(), 0);
    auto kind = [&](int x, int y) -> int { // 0 none, 1 solid, 2 one-way
        const uint16_t t = at(x, y);
        if (!solid(t)) return 0;
        return oneWay(t) ? 2 : 1;
    };
    for (int y = 0; y < m_h; ++y)
        for (int x = 0; x < m_w; ++x) {
            const int k = kind(x, y);
            if (!k || used[size_t(y) * size_t(m_w) + size_t(x)]) continue;
            // As far right as the same kind runs, then as far up as that whole row repeats.
            int x1 = x;
            while (x1 + 1 < m_w && kind(x1 + 1, y) == k && !used[size_t(y) * size_t(m_w) + size_t(x1 + 1)]) ++x1;
            int y1 = y;
            for (;;) {
                if (y1 + 1 >= m_h || k == 2) break; // one-way platforms stay one row high
                bool full = true;
                for (int xi = x; xi <= x1 && full; ++xi) full = kind(xi, y1 + 1) == k && !used[size_t(y1 + 1) * size_t(m_w) + size_t(xi)];
                if (!full) break;
                ++y1;
            }
            for (int yi = y; yi <= y1; ++yi)
                for (int xi = x; xi <= x1; ++xi) used[size_t(yi) * size_t(m_w) + size_t(xi)] = 1;
            out.push_back({ cellMin(x, y), cellMin(x1 + 1, y1 + 1), k == 2 });
        }
    return out;
}

glm::vec4 Tilemap::tileUv(uint16_t tile, int columns, int rows) {
    if (tile == 0 || columns <= 0 || rows <= 0) return glm::vec4(0.0f);
    const int cell = int(tile) - 1;
    const int cx = cell % columns, cy = (cell / columns) % rows;
    const float du = 1.0f / float(columns), dv = 1.0f / float(rows);
    return glm::vec4(float(cx) * du, float(cy) * dv, float(cx + 1) * du, float(cy + 1) * dv);
}

// ---- SpriteAnim

int SpriteAnim::frameAt(float time) const {
    if (frames.empty()) return 0;
    if (fps <= 0.0f) return frames.front();
    int i = int(std::floor(std::max(time, 0.0f) * fps));
    const int n = int(frames.size());
    i = loop ? i % n : std::min(i, n - 1);
    return frames[size_t(i)];
}

// ---- World2D

int World2D::add(const Body2D& body) {
    Body2D b = body;
    b.id = m_next++;
    m_bodies.push_back(b);
    return b.id;
}

void World2D::remove(int id) {
    m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [id](const Body2D& b) { return b.id == id; }), m_bodies.end());
}

Body2D* World2D::find(int id) {
    for (Body2D& b : m_bodies)
        if (b.id == id) return &b;
    return nullptr;
}

void World2D::moveAxis(Body2D& b, int axis, float amount, const Tilemap* map) {
    if (amount == 0.0f) return;
    const float limit = std::max(0.05f, 0.45f * std::min({ b.half.x * 2.0f, b.half.y * 2.0f, map ? map->tileSize() : 1e9f }));
    const int steps = std::max(1, int(std::ceil(std::abs(amount) / limit)));
    const float d = amount / float(steps);
    const float sign = d > 0.0f ? 1.0f : -1.0f;
    for (int s = 0; s < steps; ++s) {
        glm::vec2 next = b.position;
        next[axis] += d;
        const glm::vec2 lo = next - b.half, hi = next + b.half;
        float edge = sign > 0.0f ? std::numeric_limits<float>::max() : -std::numeric_limits<float>::max();
        bool blocked = false;
        if (map) {
            const glm::ivec2 c0 = map->cellAt(lo + kSkin), c1 = map->cellAt(hi - kSkin);
            for (int y = c0.y; y <= c1.y; ++y)
                for (int x = c0.x; x <= c1.x; ++x) {
                    const uint16_t t = map->at(x, y);
                    if (!map->solid(t)) continue;
                    const glm::vec2 tmin = map->cellMin(x, y), tmax = tmin + map->tileSize();
                    // One-way: only landing on its top, from at or above it.
                    if (map->oneWay(t) && !(axis == 1 && sign < 0.0f && b.position.y - b.half.y >= tmax.y - kSkin * 10.0f)) continue;
                    blocked = true;
                    edge = sign > 0.0f ? std::min(edge, tmin[axis]) : std::max(edge, tmax[axis]);
                }
        }
        for (const Body2D& o : m_bodies) {
            if (o.id == b.id || !o.solid || !b.solid) continue;
            const glm::vec2 olo = o.position - o.half, ohi = o.position + o.half;
            if (hi.x <= olo.x + kSkin || lo.x >= ohi.x - kSkin || hi.y <= olo.y + kSkin || lo.y >= ohi.y - kSkin) continue;
            // Only what lies ahead along this axis (not what it already overlaps from behind).
            if (sign > 0.0f ? b.position[axis] + b.half[axis] > olo[axis] + kSkin : b.position[axis] - b.half[axis] < ohi[axis] - kSkin) continue;
            blocked = true;
            edge = sign > 0.0f ? std::min(edge, olo[axis]) : std::max(edge, ohi[axis]);
        }
        if (!blocked) {
            b.position = next;
            continue;
        }
        b.position[axis] = sign > 0.0f ? edge - b.half[axis] - kSkin : edge + b.half[axis] + kSkin;
        b.velocity[axis] = 0.0f;
        if (axis == 1) (sign < 0.0f ? b.onGround : b.hitCeiling) = true;
        else b.hitWall = true;
        return;
    }
}

void World2D::step(float dt, const Tilemap* map) {
    if (!(dt > 0.0f)) return;
    for (Body2D& b : m_bodies) {
        if (!b.movable) continue;
        b.onGround = b.hitCeiling = b.hitWall = false;
        b.velocity += gravity * b.gravityScale * dt;
        b.velocity.y = std::max(b.velocity.y, -maxFall);
        // Horizontal first, then vertical: walking into a wall keeps falling down it.
        moveAxis(b, 0, b.velocity.x * dt, map);
        moveAxis(b, 1, b.velocity.y * dt, map);
    }
    m_overlaps.clear();
    for (size_t i = 0; i < m_bodies.size(); ++i)
        for (size_t j = i + 1; j < m_bodies.size(); ++j) {
            const Body2D &a = m_bodies[i], &c = m_bodies[j];
            if (a.solid && c.solid) continue;
            const glm::vec2 d = glm::abs(a.position - c.position), r = a.half + c.half;
            if (d.x < r.x && d.y < r.y) m_overlaps.emplace_back(a.id, c.id);
        }
}

bool World2D::raycast(const glm::vec2& from, const glm::vec2& dir, float length, const Tilemap* map, glm::vec2& hit, int* bodyId) const {
    const float len = glm::length(dir);
    if (len < 1e-8f || !(length > 0.0f)) return false;
    const glm::vec2 d = dir / len;
    float best = length;
    int bestBody = 0;
    bool found = false;
    if (map) {
        // Grid walk (Amanatides & Woo).
        const float ts = map->tileSize();
        glm::vec2 p = (from - map->origin()) / ts;
        glm::ivec2 cell(int(std::floor(p.x)), int(std::floor(p.y)));
        const glm::ivec2 stepDir(d.x > 0.0f ? 1 : -1, d.y > 0.0f ? 1 : -1);
        glm::vec2 tMax, tDelta;
        for (int a = 0; a < 2; ++a) {
            if (std::abs(d[a]) < 1e-9f) {
                tMax[a] = tDelta[a] = std::numeric_limits<float>::max();
            } else {
                const float boundary = float(cell[a] + (stepDir[a] > 0 ? 1 : 0));
                tMax[a] = (boundary - p[a]) / d[a] * ts;
                tDelta[a] = ts / std::abs(d[a]);
            }
        }
        float t = 0.0f;
        while (t <= best) {
            const uint16_t tile = map->at(cell.x, cell.y);
            if (map->solid(tile) && !map->oneWay(tile)) {
                best = t;
                found = true;
                break;
            }
            const int a = tMax.x < tMax.y ? 0 : 1;
            t = tMax[a];
            tMax[a] += tDelta[a];
            cell[a] += stepDir[a];
            if (cell.x < -1 || cell.y < -1 || cell.x > map->width() || cell.y > map->height()) break;
        }
    }
    for (const Body2D& b : m_bodies) {
        if (!b.solid) continue;
        float t0 = 0.0f, t1 = best;
        bool miss = false;
        for (int a = 0; a < 2 && !miss; ++a) {
            const float lo = b.position[a] - b.half[a], hi = b.position[a] + b.half[a];
            if (std::abs(d[a]) < 1e-9f) {
                if (from[a] < lo || from[a] > hi) miss = true;
                continue;
            }
            float ta = (lo - from[a]) / d[a], tb = (hi - from[a]) / d[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            if (t0 > t1) miss = true;
        }
        if (!miss && t0 < best) {
            best = t0;
            bestBody = b.id;
            found = true;
        }
    }
    if (!found) return false;
    hit = from + d * best;
    if (bodyId) *bodyId = bestBody;
    return true;
}

// ---- Light2D

glm::vec3 Light2D::lightAt(const glm::vec2& at) const {
    const float t = glm::length(at - position) / std::max(radius, 1e-3f);
    const float w = std::clamp(1.0f - t * t, 0.0f, 1.0f);
    return color * intensity * w * w;
}

} // namespace kke
