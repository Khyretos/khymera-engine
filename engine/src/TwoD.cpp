#include "khy/TwoD.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy {

namespace {
constexpr float kSkin = 1e-4f; // how far apart touching boxes are kept
constexpr uint8_t kSolid = 1, kOneWay = 2, kSet = 4, kSlope = 8;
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
    uint16_t& c = m_cells[size_t(y) * size_t(m_w) + size_t(x)];
    if (c != tile) ++m_version;
    c = tile;
}

void Tilemap::fromText(const std::vector<std::string>& rows, const std::string& legend) {
    size_t width = 0;
    for (const std::string& r : rows) width = std::max(width, r.size());
    m_w = int(width);
    m_h = int(rows.size());
    m_cells.assign(size_t(m_w) * size_t(m_h), 0);
    m_flips.clear();
    ++m_version;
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
    ++m_version;
}

bool Tilemap::solid(uint16_t tile) const { return (flags(tile) & kSolid) != 0; }

void Tilemap::setOneWay(uint16_t tile, bool oneWay) {
    if (m_flags.size() <= tile) m_flags.resize(size_t(tile) + 1, 0);
    uint8_t f = flags(tile) | kSet;
    m_flags[tile] = oneWay ? uint8_t(f | kOneWay) : uint8_t(f & ~kOneWay);
    ++m_version;
}

bool Tilemap::oneWay(uint16_t tile) const { return (flags(tile) & kOneWay) != 0; }

void Tilemap::setSlope(uint16_t tile, float left, float right) {
    if (tile == 0) return;
    if (m_flags.size() <= tile) m_flags.resize(size_t(tile) + 1, 0);
    if (m_slopes.size() <= tile) m_slopes.resize(size_t(tile) + 1, glm::vec2(0.0f));
    m_flags[tile] = uint8_t(flags(tile) | kSet | kSolid | kSlope);
    m_slopes[tile] = glm::clamp(glm::vec2(left, right), glm::vec2(0.0f), glm::vec2(1.0f));
    ++m_version;
}

void Tilemap::clearSlope(uint16_t tile) {
    if (tile >= m_flags.size() || !(m_flags[tile] & kSlope)) return;
    m_flags[tile] = uint8_t(m_flags[tile] & ~kSlope);
    ++m_version;
}

bool Tilemap::slope(uint16_t tile, glm::vec2* leftRight) const {
    if (!(flags(tile) & kSlope)) return false;
    if (leftRight) *leftRight = m_slopes[tile];
    return true;
}

float Tilemap::slopeSurface(int x, int y, float worldX) const {
    glm::vec2 lr(1.0f);
    slope(at(x, y), &lr);
    const glm::vec2 c = cellMin(x, y);
    const float u = std::clamp((worldX - c.x) / m_tile, 0.0f, 1.0f);
    return c.y + (lr.x + (lr.y - lr.x) * u) * m_tile;
}

glm::ivec2 Tilemap::cellAt(const glm::vec2& world) const {
    const glm::vec2 c = (world - m_origin) / m_tile;
    return glm::ivec2(int(std::floor(c.x)), int(std::floor(c.y)));
}

void Tilemap::setIsometric(const glm::vec2& cell, const glm::vec2& base, float unitsPerPixel) {
    m_isoCell = cell;
    m_isoBase = base;
    m_isoPx = unitsPerPixel;
    ++m_version;
}

// Tiled's isometric map: cell (i, j) (j counted from the top) has its box at ((i - j + rows - 1) w / 2, (i + j) h / 2) pixels
// from the picture's top-left, w x h big, and the diamond's corners are the middles of its sides.
std::array<glm::vec2, 4> Tilemap::isoDiamond(int x, int y) const {
    const int j = m_h - 1 - y;
    const float left = float(x - j + m_h - 1) * m_isoCell.x * 0.5f, top = float(x + j) * m_isoCell.y * 0.5f;
    auto at = [&](float px, float py) { return m_isoBase + glm::vec2(px, -py) * m_isoPx; };
    const float w = m_isoCell.x, h = m_isoCell.y;
    return { at(left, top + h * 0.5f), at(left + w * 0.5f, top + h), at(left + w, top + h * 0.5f), at(left + w * 0.5f, top) };
}

std::vector<Tilemap::Box> Tilemap::solidBoxes() const {
    std::vector<Box> out;
    if (isometric()) return out; // see setIsometric
    std::vector<uint8_t> used(m_cells.size(), 0);
    auto kind = [&](int x, int y) -> int { // 0 none, 1 solid, 2 one-way
        const uint16_t t = at(x, y);
        if (!solid(t) || slope(t)) return 0;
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

void Tilemap::setFlip(int x, int y, uint8_t flip) {
    if (x < 0 || y < 0 || x >= m_w || y >= m_h) return;
    if (m_flips.empty()) {
        if (!flip) return;
        m_flips.assign(m_cells.size(), 0);
    }
    m_flips[size_t(y) * size_t(m_w) + size_t(x)] = uint8_t(flip & 7);
}

uint8_t Tilemap::flip(int x, int y) const {
    if (m_flips.empty() || x < 0 || y < 0 || x >= m_w || y >= m_h) return 0;
    return m_flips[size_t(y) * size_t(m_w) + size_t(x)];
}

void Tilemap::setAnimation(uint16_t tile, Animation animation) {
    m_anims.erase(std::remove_if(m_anims.begin(), m_anims.end(), [tile](const auto& a) { return a.first == tile; }), m_anims.end());
    animation.seconds.resize(animation.frames.size(), 0.1f);
    float total = 0.0f;
    for (float& s : animation.seconds) total += (s = std::max(s, 1e-3f));
    if (tile == 0 || animation.frames.empty() || !(total > 0.0f)) return;
    m_anims.emplace_back(tile, std::move(animation));
}

uint16_t Tilemap::shown(uint16_t tile, float time) const {
    for (const auto& [t, a] : m_anims) {
        if (t != tile) continue;
        float total = 0.0f;
        for (float s : a.seconds) total += s;
        float at = std::fmod(std::max(time, 0.0f), total);
        for (size_t i = 0; i < a.frames.size(); ++i) {
            if (at < a.seconds[i]) return a.frames[i];
            at -= a.seconds[i];
        }
        return a.frames.back();
    }
    return tile;
}

std::vector<Tilemap::Shape> Tilemap::solidShapes() const {
    std::vector<Shape> out;
    if (isometric()) {
        for (int y = 0; y < m_h; ++y)
            for (int x = 0; x < m_w; ++x) {
                const uint16_t t = at(x, y);
                if (!solid(t)) continue;
                const std::array<glm::vec2, 4> d = isoDiamond(x, y);
                out.push_back({ { d[0], d[1], d[2], d[3] }, oneWay(t) });
            }
        return out;
    }
    for (const Box& b : solidBoxes()) out.push_back({ { b.min, { b.max.x, b.min.y }, b.max, { b.min.x, b.max.y } }, b.oneWay });
    for (int y = 0; y < m_h; ++y)
        for (int x = 0; x < m_w; ++x) {
            const uint16_t t = at(x, y);
            glm::vec2 lr;
            if (!solid(t) || !slope(t, &lr) || (lr.x <= 0.0f && lr.y <= 0.0f)) continue;
            const glm::vec2 c = cellMin(x, y);
            Shape sh;
            sh.oneWay = oneWay(t);
            sh.points.push_back(c);
            sh.points.push_back(c + glm::vec2(m_tile, 0.0f));
            if (lr.y > 0.0f) sh.points.push_back(c + glm::vec2(m_tile, lr.y * m_tile));
            if (lr.x > 0.0f) sh.points.push_back(c + glm::vec2(0.0f, lr.x * m_tile));
            out.push_back(std::move(sh));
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

float SpriteAnim::length() const {
    if (frames.empty()) return 0.0f;
    if (seconds.size() == frames.size()) {
        float total = 0.0f;
        for (float s : seconds) total += std::max(s, 0.0f);
        return total;
    }
    return fps <= 0.0f ? 0.0f : float(frames.size()) / fps;
}

int SpriteAnim::frameAt(float time) const {
    if (frames.empty()) return 0;
    if (seconds.size() == frames.size()) {
        const float total = length();
        if (total <= 0.0f) return frames.front();
        float at = std::max(time, 0.0f);
        if (!loop && at >= total) return frames.back();
        at = std::fmod(at, total);
        for (size_t i = 0; i < frames.size(); ++i) {
            if (at < std::max(seconds[i], 0.0f)) return frames[i];
            at -= std::max(seconds[i], 0.0f);
        }
        return frames.back();
    }
    if (fps <= 0.0f) return frames.front();
    int i = int(std::floor(std::max(time, 0.0f) * fps));
    const int n = int(frames.size());
    i = loop ? i % n : std::min(i, n - 1);
    return frames[size_t(i)];
}

// ---- World2D

int World2D::add(const Body2D& body) {
    Body2D b = body;
    // An id given (one id space with its owner's sprites and maps: twod.remove(id) never hits the
    // wrong kind) is kept if free; else the next one.
    if (b.id <= 0 || find(b.id)) b.id = m_next;
    m_next = std::max(m_next, b.id + 1);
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

namespace {

// Where a ray (unit `d`) from `from` enters a convex counter-clockwise polygon, within [0, best].
bool rayConvex(const glm::vec2& from, const glm::vec2& d, const std::vector<glm::vec2>& poly, float best, float& t) {
    float t0 = 0.0f, t1 = best;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 a = poly[i], b = poly[(i + 1) % n];
        const glm::vec2 normal(b.y - a.y, a.x - b.x); // outward for counter-clockwise
        const float denom = glm::dot(normal, d), dist = glm::dot(normal, a - from);
        if (std::abs(denom) < 1e-12f) {
            if (dist < 0.0f) return false; // parallel and outside
            continue;
        }
        const float s = dist / denom;
        if (denom < 0.0f) t0 = std::max(t0, s); // entering
        else t1 = std::min(t1, s);              // leaving
        if (t0 > t1) return false;
    }
    t = t0;
    return true;
}

// When a box (centre c, half size h) moving by `move` along one axis first
// overlaps a convex polygon (separating axes; kept `skin` apart): the
// fraction of the move in [0, 1] and the face's normal toward the box.
// Overlapping already: t = 0 when moving in deeper, else no hit.
bool sweepBox(const glm::vec2& c, const glm::vec2& h, const glm::vec2& move, const std::vector<glm::vec2>& poly, float skin, float& tHit, glm::vec2& normal) {
    float t0 = -std::numeric_limits<float>::max(), t1 = std::numeric_limits<float>::max();
    glm::vec2 n0(0.0f);
    const size_t count = poly.size();
    if (count < 3) return false;
    for (size_t i = 0; i < count + 2; ++i) {
        glm::vec2 n;
        if (i == count) n = glm::vec2(1.0f, 0.0f);
        else if (i == count + 1) n = glm::vec2(0.0f, 1.0f);
        else {
            const glm::vec2 e = poly[(i + 1) % count] - poly[i];
            const float len = glm::length(e);
            if (len < 1e-9f) continue;
            n = glm::vec2(e.y, -e.x) / len;
        }
        float pmin = std::numeric_limits<float>::max(), pmax = -pmin;
        for (const glm::vec2& p : poly) {
            const float d = glm::dot(p, n);
            pmin = std::min(pmin, d);
            pmax = std::max(pmax, d);
        }
        const float r = std::abs(n.x) * h.x + std::abs(n.y) * h.y, p = glm::dot(c, n), k = glm::dot(move, n);
        const float lo = pmin - r + skin, hi = pmax + r - skin;
        if (std::abs(k) < 1e-12f) {
            if (p <= lo || p >= hi) return false; // apart on this axis the whole way
            continue;
        }
        float ta = (lo - p) / k, tb = (hi - p) / k;
        if (ta > tb) std::swap(ta, tb);
        if (ta > t0) {
            t0 = ta;
            n0 = k > 0.0f ? -n : n;
        }
        t1 = std::min(t1, tb);
        if (t0 >= t1) return false;
    }
    if (t1 <= 0.0f || t0 > 1.0f) return false;
    if (t0 < 0.0f) {
        // Already inside it: hold it there if moving deeper, let it leave otherwise.
        if (glm::dot(move, n0) >= 0.0f) return false;
        t0 = 0.0f;
    }
    tHit = t0;
    normal = n0;
    return true;
}

glm::vec2 slopeNormal(const glm::vec2& lr) { return glm::normalize(glm::vec2(lr.x - lr.y, 1.0f)); }

} // namespace

void World2D::moveAxis(Body2D& b, int axis, float amount, std::span<const Tilemap* const> maps, float stepUp) {
    if (amount == 0.0f) return;
    float smallest = 1e9f;
    for (const Tilemap* m : maps) smallest = std::min(smallest, m->tileSize());
    const float limit = std::max(0.05f, 0.45f * std::min({ b.half.x * 2.0f, b.half.y * 2.0f, smallest }));
    const int steps = std::max(1, int(std::ceil(std::abs(amount) / limit)));
    const float d = amount / float(steps);
    const float sign = d > 0.0f ? 1.0f : -1.0f;
    const float lowest = -std::numeric_limits<float>::max();
    for (int s = 0; s < steps; ++s) {
        glm::vec2 next = b.position;
        next[axis] += d;
        const glm::vec2 lo = next - b.half, hi = next + b.half;
        const float bottom = lo.y, wasBottom = b.position.y - b.half.y;
        float edge = sign > 0.0f ? std::numeric_limits<float>::max() : lowest;
        bool blocked = false;
        float climb = lowest;     // x: the slope surface to rise onto (walking up a ramp)
        float stepTo = lowest;    // x: a tile top low enough to step onto (the top of a ramp)
        bool landSlope = false;   // y: what stops it going down is a slope
        glm::vec2 landNormal(0.0f, 1.0f);
        for (const Tilemap* map : maps) {
            const float ts = map->tileSize();
            const glm::ivec2 c0 = map->cellAt(lo + kSkin), c1 = map->cellAt(hi - kSkin);
            // The slope under the box's centre, if it stands on or over one: the
            // tiles beside the ramp no more than half the box higher don't hold it
            // up (the box follows the line at its centre, its corners overhang).
            const int centreCol = map->cellAt(next).x;
            float slopeUnder = lowest;
            for (int y = map->cellAt(lo - glm::vec2(0.0f, ts)).y; y <= c1.y; ++y)
                if (const uint16_t t = map->at(centreCol, y); map->solid(t) && map->slope(t))
                    slopeUnder = std::max(slopeUnder, map->slopeSurface(centreCol, y, next.x));
            if (bottom < slopeUnder - 0.25f * ts) slopeUnder = lowest; // under it, not on it
            for (int y = c0.y; y <= c1.y; ++y)
                for (int x = c0.x; x <= c1.x; ++x) {
                    const uint16_t t = map->at(x, y);
                    if (!map->solid(t)) continue;
                    const glm::vec2 tmin = map->cellMin(x, y), tmax = tmin + ts;
                    const bool oneWay = map->oneWay(t);
                    glm::vec2 lr;
                    if (map->slope(t, &lr)) {
                        // The box meets a slope at its centre column (clamped to the cell):
                        // walking along it lifts the box, its high side is a wall.
                        const float surface = map->slopeSurface(x, y, next.x);
                        if (axis == 0) {
                            if (oneWay) continue;
                            if (x == centreCol) {
                                // Walking along it: lifted onto the line after this step.
                                const float tolerance = std::abs(d) * std::abs(lr.y - lr.x) * ts + 4.0f * kSkin;
                                if (bottom >= surface - tolerance) {
                                    climb = std::max(climb, surface);
                                    continue;
                                }
                                b.velocity.x = 0.0f; // inside it from below: stop where it is
                                b.hitWall = true;
                                return;
                            }
                            // From beside it: only its side with height is a wall.
                            const bool facing = sign > 0.0f ? (next.x < tmin.x && lr.x > 0.0f) : (next.x > tmax.x && lr.y > 0.0f);
                            if (!facing || bottom >= surface - 4.0f * kSkin) continue;
                            if (surface <= slopeUnder + b.half.x + 4.0f * kSkin) continue; // the ramp it is on goes on
                            blocked = true;
                            edge = sign > 0.0f ? std::min(edge, tmin.x) : std::max(edge, tmax.x);
                        } else if (sign < 0.0f) {
                            // Above it, or already below its line (from beside it: only from above).
                            if (bottom >= surface || wasBottom < surface - (x == centreCol ? 0.25f * ts : 4.0f * kSkin)) continue;
                            if (x != centreCol && (next.x > tmax.x ? lr.y : lr.x) <= 0.0f) continue; // its foot: nothing to stand on
                            if (surface > edge) {
                                edge = surface;
                                landSlope = true;
                                landNormal = slopeNormal(lr);
                            }
                            blocked = true;
                        } else {
                            if (oneWay || b.position.y + b.half.y > tmin.y + 10.0f * kSkin) continue; // only its underside blocks
                            blocked = true;
                            edge = std::min(edge, tmin.y);
                        }
                        continue;
                    }
                    if (x != centreCol && tmax.y > slopeUnder - kSkin && tmax.y <= slopeUnder + b.half.x + 4.0f * kSkin) continue; // beside the ramp
                    // One-way: only landing on its top, from at or above it.
                    if (oneWay && !(axis == 1 && sign < 0.0f && wasBottom >= tmax.y - kSkin * 10.0f)) continue;
                    if (axis == 0 && !oneWay && stepUp > 0.0f && tmax.y - bottom <= stepUp) {
                        stepTo = std::max(stepTo, tmax.y);
                        continue;
                    }
                    blocked = true;
                    if (sign > 0.0f) edge = std::min(edge, tmin[axis]);
                    else if (tmax[axis] > edge) {
                        edge = tmax[axis];
                        if (axis == 1) { landSlope = false; landNormal = glm::vec2(0.0f, 1.0f); }
                    }
                }
        }
        for (const Body2D& o : m_bodies) {
            if (o.id == b.id || !o.solid || !b.solid) continue;
            const glm::vec2 olo = o.position - o.half, ohi = o.position + o.half;
            if (hi.x <= olo.x + kSkin || lo.x >= ohi.x - kSkin || hi.y <= olo.y + kSkin || lo.y >= ohi.y - kSkin) continue;
            // Only what lies ahead along this axis (not what it already overlaps from behind).
            if (sign > 0.0f ? b.position[axis] + b.half[axis] > olo[axis] + kSkin : b.position[axis] - b.half[axis] < ohi[axis] - kSkin) continue;
            blocked = true;
            if (sign > 0.0f) edge = std::min(edge, olo[axis]);
            else if (ohi[axis] > edge) {
                edge = ohi[axis];
                if (axis == 1) { landSlope = false; landNormal = glm::vec2(0.0f, 1.0f); }
            }
        }
        // Obstacles (rigid bodies): the first one the box would run into.
        const World2D::Obstacle* hitObstacle = nullptr;
        glm::vec2 obstacleNormal(0.0f, 1.0f);
        float obstacleEdge = 0.0f;
        if (b.solid) {
            glm::vec2 move(0.0f);
            move[axis] = d;
            for (const World2D::Obstacle& o : m_obstacles) {
                float t = 0.0f;
                glm::vec2 n;
                if (!sweepBox(b.position, b.half, move, o.points, kSkin, t, n)) continue;
                const float contact = b.position[axis] + t * d + sign * b.half[axis];
                if (!hitObstacle || (sign > 0.0f ? contact < obstacleEdge : contact > obstacleEdge)) {
                    hitObstacle = &o;
                    obstacleEdge = contact;
                    obstacleNormal = n;
                }
            }
            if (hitObstacle) {
                if (!blocked || (sign > 0.0f ? obstacleEdge <= edge : obstacleEdge >= edge)) {
                    edge = obstacleEdge;
                    if (axis == 1 && sign < 0.0f) { landSlope = false; landNormal = obstacleNormal; }
                } else {
                    hitObstacle = nullptr; // a tile or body stops it first
                }
                blocked = true;
            }
        }
        if (!blocked && axis == 0) {
            const float rise = std::max(climb, stepTo) - bottom;
            if (rise > 0.0f) {
                // Lifted onto the ramp (or the step at its top), if there is room above.
                glm::vec2 lifted = next;
                lifted.y += rise + kSkin;
                bool room = true;
                const glm::vec2 llo = lifted - b.half, lhi = lifted + b.half;
                for (const Tilemap* map : maps) {
                    const glm::ivec2 c0 = map->cellAt(llo + kSkin), c1 = map->cellAt(lhi - kSkin);
                    for (int y = c0.y; y <= c1.y && room; ++y)
                        for (int x = c0.x; x <= c1.x && room; ++x) {
                            const uint16_t t = map->at(x, y);
                            // Only what starts above its feet is in the way (a ceiling, a wall
                            // at head height); the ground beside the ramp is not.
                            if (!map->solid(t) || map->oneWay(t) || map->slope(t)) continue;
                            room = map->cellMin(x, y).y <= llo.y;
                        }
                }
                if (!room) {
                    b.velocity.x = 0.0f;
                    b.hitWall = true;
                    return;
                }
                next = lifted;
                b.onGround = true;
                b.onSlope = climb >= stepTo;
            }
        }
        if (!blocked) {
            b.position = next;
            continue;
        }
        const float wanted = b.velocity[axis];
        b.position[axis] = sign > 0.0f ? edge - b.half[axis] - kSkin : edge + b.half[axis] + kSkin;
        b.velocity[axis] = 0.0f;
        if (hitObstacle && hitObstacle->dynamic) {
            Push push;
            push.obstacle = hitObstacle->id;
            push.body = b.id;
            push.point = b.position;
            push.point[axis] = edge;
            if (axis == 0) {
                push.force = glm::vec2(sign * b.pushForce, 0.0f);
                push.speed = std::abs(wanted);
            } else if (sign < 0.0f) {
                push.force = gravity * b.gravityScale * b.mass;
                push.standing = true;
            }
            if (push.force != glm::vec2(0.0f)) m_pushes.push_back(push);
        }
        if (axis == 1) {
            if (sign < 0.0f) {
                b.onGround = true;
                b.onSlope = landSlope;
                b.groundNormal = landNormal;
                b.groundObstacle = hitObstacle ? hitObstacle->id : 0;
            } else {
                b.hitCeiling = true;
            }
        } else {
            b.hitWall = true;
        }
        return;
    }
}

void World2D::step(float dt, const Tilemap* map) {
    if (map) step(dt, std::span<const Tilemap* const>(&map, 1));
    else step(dt, std::span<const Tilemap* const>());
}

void World2D::step(float dt, std::span<const Tilemap* const> maps) {
    if (!(dt > 0.0f)) return;
    m_pushes.clear();
    for (Body2D& b : m_bodies) {
        if (!b.movable) continue;
        const bool wasGround = b.onGround, wasSlope = b.onSlope;
        // Standing on a moving obstacle (a platform, a log): carried along by it.
        glm::vec2 carry(0.0f);
        if (wasGround && b.groundObstacle)
            for (const Obstacle& o : m_obstacles)
                if (o.id == b.groundObstacle) carry = o.velocityAt(b.position - glm::vec2(0.0f, b.half.y));
        b.onGround = b.hitCeiling = b.hitWall = b.onSlope = false;
        b.groundNormal = glm::vec2(0.0f, 1.0f);
        b.groundObstacle = 0;
        b.velocity += gravity * b.gravityScale * dt;
        b.velocity.y = std::max(b.velocity.y, -maxFall);
        // Horizontal first, then vertical: walking into a wall keeps falling down it.
        // On a slope, the tile at its top may be up to half the box's width higher.
        const float dx = b.velocity.x * dt;
        moveAxis(b, 0, dx + carry.x * dt, maps, wasSlope ? b.half.x + 4.0f * kSkin : 0.0f);
        const bool climbed = b.onGround;
        const float vy = b.velocity.y;
        moveAxis(b, 1, (b.velocity.y + std::min(carry.y, 0.0f)) * dt, maps, 0.0f);
        if (carry.y > 0.0f && b.velocity.y == 0.0f && vy <= 0.0f && b.onGround) {
            // A rising platform lifts what stands on it.
            Body2D lifted = b;
            moveAxis(lifted, 1, carry.y * dt, maps, 0.0f);
            b.position = lifted.position;
            b.hitCeiling = lifted.hitCeiling;
        }
        if (climbed && b.velocity.y <= 0.0f && !b.hitCeiling) b.onGround = true;
        // Walking down a slope: stay on it rather than hopping off in little falls.
        if (b.snap && wasGround && !b.onGround && b.velocity.y <= 0.0f && dx != 0.0f) {
            Body2D probe = b;
            moveAxis(probe, 1, -(std::abs(dx) + 8.0f * kSkin), maps, 0.0f);
            if (probe.onGround) {
                b.position = probe.position;
                b.velocity.y = 0.0f;
                b.onGround = true;
                b.onSlope = probe.onSlope;
                b.groundNormal = probe.groundNormal;
            }
        }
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
    if (map) return raycast(from, dir, length, std::span<const Tilemap* const>(&map, 1), hit, bodyId);
    return raycast(from, dir, length, std::span<const Tilemap* const>(), hit, bodyId);
}

bool World2D::raycast(const glm::vec2& from, const glm::vec2& dir, float length, std::span<const Tilemap* const> maps, glm::vec2& hit, int* bodyId) const {
    const float len = glm::length(dir);
    if (len < 1e-8f || !(length > 0.0f)) return false;
    const glm::vec2 d = dir / len;
    float best = length;
    int bestBody = 0;
    bool found = false;
    for (const Tilemap* map : maps) {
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
            glm::vec2 lr;
            if (map->solid(tile) && !map->oneWay(tile)) {
                if (!map->slope(tile, &lr)) {
                    best = t;
                    found = true;
                    bestBody = 0;
                    break;
                }
                // A slope: where the ray meets its solid part, if it does in this cell.
                const glm::vec2 c = map->cellMin(cell.x, cell.y);
                std::vector<glm::vec2> poly{ c, c + glm::vec2(ts, 0.0f) };
                if (lr.y > 0.0f) poly.push_back(c + glm::vec2(ts, lr.y * ts));
                if (lr.x > 0.0f) poly.push_back(c + glm::vec2(0.0f, lr.x * ts));
                float th = 0.0f;
                if (poly.size() >= 3 && rayConvex(from, d, poly, best, th)) {
                    best = th;
                    found = true;
                    bestBody = 0;
                    break;
                }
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

glm::vec3 Light2D::lightAt(const glm::vec2& at, const glm::vec3& normal) const {
    const glm::vec3 dir = glm::normalize(glm::vec3(position - at, std::max(height, 1e-3f)));
    const float len = glm::length(normal);
    const glm::vec3 n = len > 1e-6f ? normal / len : glm::vec3(0.0f, 0.0f, 1.0f);
    return lightAt(at) * (std::max(glm::dot(n, dir), 0.0f) / std::max(dir.z, 0.25f));
}

// ---- ShadowMap2D

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
}

void ShadowMap2D::build(const Light2D& light, std::span<const glm::vec2> segments) {
    distance.assign(size_t(kBins), light.radius);
    const glm::vec2 o = light.position;
    const float r = light.radius;
    for (size_t k = 0; k + 1 < segments.size(); k += 2) {
        const glm::vec2 a = segments[k] - o, b = segments[k + 1] - o;
        // Too far to matter: the segment's nearest point is beyond the radius.
        const glm::vec2 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        const float t = len2 > 0.0f ? std::clamp(-glm::dot(a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        if (glm::length(a + ab * t) >= r) continue;
        // The directions it spans (the shorter way round), as bins whose centres it covers.
        float a0 = std::atan2(a.y, a.x), a1 = std::atan2(b.y, b.x);
        float span = a1 - a0;
        if (span > kTwoPi * 0.5f) span -= kTwoPi;
        if (span < -kTwoPi * 0.5f) span += kTwoPi;
        if (span < 0.0f) {
            a0 = a0 + span;
            span = -span;
        }
        const float binF = a0 / kTwoPi * float(kBins) - 0.5f;
        const int first = int(std::ceil(binF)), last = int(std::floor(binF + span / kTwoPi * float(kBins)));
        for (int i = first; i <= last; ++i) {
            const int bin = ((i % kBins) + kBins) % kBins;
            const float ang = (float(bin) + 0.5f) / float(kBins) * kTwoPi;
            const glm::vec2 dir(std::cos(ang), std::sin(ang));
            // Where the ray o + dir * s crosses the segment a + ab * u.
            const float den = dir.x * ab.y - dir.y * ab.x;
            if (std::abs(den) < 1e-9f) continue;
            const float s = (a.x * ab.y - a.y * ab.x) / den;
            const float u = (a.x * dir.y - a.y * dir.x) / den;
            if (s < 0.0f || u < -1e-4f || u > 1.0f + 1e-4f) continue;
            distance[size_t(bin)] = std::min(distance[size_t(bin)], s);
        }
    }
}

float ShadowMap2D::visibility(const Light2D& light, const glm::vec2& at) const {
    const glm::vec2 d = at - light.position;
    const float dist = glm::length(d);
    float ang = std::atan2(d.y, d.x);
    if (ang < 0.0f) ang += kTwoPi;
    const float f = ang / kTwoPi * float(kBins) - 0.5f;
    const float fl = std::floor(f);
    const int i0 = ((int(fl) % kBins) + kBins) % kBins, i1 = (i0 + 1) % kBins;
    const float frac = f - fl;
    const float v0 = dist <= distance[size_t(i0)] + light.shadowDepth ? 1.0f : 0.0f;
    const float v1 = dist <= distance[size_t(i1)] + light.shadowDepth ? 1.0f : 0.0f;
    return v0 + (v1 - v0) * frac;
}

} // namespace khy
