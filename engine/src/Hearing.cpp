// Learned from (textbook): Dijkstra 1959, "A note on two problems in connexion with graphs" (Numerische Mathematik 1):
// the way through open portals that loses least. Idea only, no code taken.
// Hearing for enemies (task 210): khy/Hearing.h.

#include "khy/Hearing.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <queue>
#include <utility>

namespace khy::hearing {

const char* toString(PortalState s) {
    switch (s) {
    case PortalState::Open: return "open";
    case PortalState::Closed: return "closed";
    case PortalState::Window: return "window";
    case PortalState::Sealed: return "sealed";
    }
    return "open";
}

bool parsePortalState(const std::string& name, PortalState& out) {
    for (PortalState s : { PortalState::Open, PortalState::Closed, PortalState::Window, PortalState::Sealed })
        if (name == toString(s)) {
            out = s;
            return true;
        }
    return false;
}

float Listener::thresholdFor(float radius) { return 60.0f - 20.0f * std::log10(std::max(radius, 1.0f)); }

int World::addZone(Zone zone) {
    m_zones.push_back(std::move(zone));
    return static_cast<int>(m_zones.size()) - 1;
}

int World::addPortal(Portal portal) {
    m_portals.push_back(portal);
    return static_cast<int>(m_portals.size()) - 1;
}

void World::setState(int portal, PortalState state) {
    if (portal >= 0 && static_cast<size_t>(portal) < m_portals.size()) m_portals[static_cast<size_t>(portal)].state = state;
}

void World::clear() {
    m_zones.clear();
    m_portals.clear();
    cellZone.clear();
    gridWidth = gridHeight = 0;
}

glm::vec3 World::cellPos(int x, int y) const {
    return { (static_cast<float>(x) - static_cast<float>(gridWidth - 1) * 0.5f) * gridCell, 0.0f, (static_cast<float>(y) - static_cast<float>(gridHeight - 1) * 0.5f) * gridCell };
}

int World::zoneAt(const glm::vec3& pos) const {
    if (gridWidth > 0 && gridHeight > 0) {
        const int x = static_cast<int>(std::floor(pos.x / gridCell + static_cast<float>(gridWidth) * 0.5f));
        const int y = static_cast<int>(std::floor(pos.z / gridCell + static_cast<float>(gridHeight) * 0.5f));
        if (x < 0 || y < 0 || x >= gridWidth || y >= gridHeight) return -1;
        return cellZone[static_cast<size_t>(y) * static_cast<size_t>(gridWidth) + static_cast<size_t>(x)];
    }
    int best = -1;
    float bestArea = std::numeric_limits<float>::max();
    for (size_t i = 0; i < m_zones.size(); ++i) {
        const Zone& z = m_zones[i];
        if (pos.x < z.lo.x || pos.x > z.hi.x || pos.z < z.lo.z || pos.z > z.hi.z) continue;
        const float area = (z.hi.x - z.lo.x) * (z.hi.z - z.lo.z);
        if (area < bestArea) { bestArea = area; best = static_cast<int>(i); }
    }
    return best;
}

namespace {

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)) + std::abs(a.y - b.y) * 0.5f; }

float lossOf(const Portal& p) {
    switch (p.state) {
    case PortalState::Open: return 0.0f;
    case PortalState::Closed: return p.closedLoss;
    case PortalState::Window: return p.windowLoss;
    case PortalState::Sealed: return std::numeric_limits<float>::infinity();
    }
    return 0.0f;
}

float levelAt(float loudness, float metres, float loss, float air) { return loudness - 20.0f * std::log10(std::max(metres, 1.0f)) - air * metres - loss; }

// The portal standing at pos (a noise made on a door: knocking, bashing), -1 none.
int portalAt(const World& w, const glm::vec3& pos) {
    float best = w.gridWidth > 0 ? w.gridCell * 0.75f : 1.0f;
    int found = -1;
    for (size_t i = 0; i < w.portals().size(); ++i) {
        const float d = flatDistance(w.portals()[i].pos, pos);
        if (d < best) { best = d; found = static_cast<int>(i); }
    }
    return found;
}

} // namespace

std::vector<Heard> World::noise(const glm::vec3& pos, float loudness, const std::vector<Listener>& listeners,
                                const std::function<float(const glm::vec3&, const glm::vec3&)>& through) const {
    // Dijkstra over the portals: the way that loses least (portal losses plus the air, plus about
    // 0.2 dB a metre for the distance law), then the real level from that way's length and losses.
    const size_t n = m_portals.size();
    std::vector<float> cost(n, std::numeric_limits<float>::infinity()), len(n, 0.0f), loss(n, 0.0f);
    std::vector<int> count(n, 0);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    const int zone = zoneAt(pos);
    auto seed = [&](size_t i, float metres, float lost) {
        const float c = lost + (airLoss + 0.2f) * metres;
        if (!std::isfinite(lost) || c >= cost[i]) return;
        cost[i] = c; len[i] = metres; loss[i] = lost; count[i] = 1;
        q.push({ c, static_cast<int>(i) });
    };
    const int onDoor = zone < 0 ? portalAt(*this, pos) : -1;
    if (onDoor >= 0) {
        // A knock rings the door itself: heard on both sides, its far side through half its loss.
        const Portal& p = m_portals[static_cast<size_t>(onDoor)];
        seed(static_cast<size_t>(onDoor), flatDistance(pos, p.pos), std::isfinite(lossOf(p)) ? lossOf(p) * 0.5f : lossOf(p));
    }
    for (size_t i = 0; i < n; ++i) {
        const Portal& p = m_portals[i];
        if (zone >= 0 && (p.a == zone || p.b == zone)) seed(i, flatDistance(pos, p.pos), lossOf(p));
    }
    while (!q.empty()) {
        const auto [c, u] = q.top();
        q.pop();
        if (c > cost[static_cast<size_t>(u)]) continue;
        const Portal& pu = m_portals[static_cast<size_t>(u)];
        for (size_t v = 0; v < n; ++v) {
            if (static_cast<int>(v) == u) continue;
            const Portal& pv = m_portals[v];
            const bool shares = pv.a == pu.a || pv.a == pu.b || pv.b == pu.a || pv.b == pu.b;
            if (!shares) continue;
            const float lv = lossOf(pv);
            if (!std::isfinite(lv)) continue;
            const float metres = len[static_cast<size_t>(u)] + flatDistance(pu.pos, pv.pos);
            const float lost = loss[static_cast<size_t>(u)] + lv;
            const float cv = lost + (airLoss + 0.2f) * metres;
            if (cv < cost[v]) {
                cost[v] = cv; len[v] = metres; loss[v] = lost; count[v] = count[static_cast<size_t>(u)] + 1;
                q.push({ cv, static_cast<int>(v) });
            }
        }
    }
    std::vector<Heard> out;
    for (const Listener& l : listeners) {
        int lz = zoneAt(l.pos);
        Heard best;
        best.listener = l.id;
        best.level = -std::numeric_limits<float>::infinity();
        if (zone >= 0 && lz == zone) {
            const float d = flatDistance(pos, l.pos);
            best.level = levelAt(loudness, d, 0.0f, airLoss);
            best.from = pos;
            best.path = d;
        }
        for (size_t i = 0; i < n; ++i) {
            if (!std::isfinite(cost[i])) continue;
            const Portal& p = m_portals[i];
            if (lz >= 0 ? (p.a != lz && p.b != lz) : flatDistance(p.pos, l.pos) > (gridWidth > 0 ? gridCell * 0.75f : 1.0f)) continue;
            const float metres = len[i] + flatDistance(p.pos, l.pos);
            const float lv = levelAt(loudness, metres, loss[i], airLoss);
            if (lv > best.level) {
                best.level = lv;
                best.from = p.pos;
                best.path = metres;
                best.portals = count[i];
                best.direct = false;
            }
        }
        if (through) {
            const float t = through(pos, l.pos);
            if (t > 1e-4f) {
                const float d = flatDistance(pos, l.pos);
                const float lv = levelAt(loudness, d, -20.0f * std::log10(std::min(t, 1.0f)), airLoss);
                if (lv > best.level) {
                    best.level = lv;
                    best.from = pos;
                    best.path = d;
                    best.portals = 0;
                    best.direct = true;
                }
            }
        }
        if (!std::isfinite(best.level) || best.level < l.threshold) continue;
        best.over = best.level - l.threshold;
        out.push_back(best);
    }
    std::sort(out.begin(), out.end(), [](const Heard& a, const Heard& b) { return a.level != b.level ? a.level > b.level : a.listener < b.listener; });
    return out;
}

World World::fromGrid(const std::vector<std::string>& rows, float cell, const std::function<bool(char, PortalState&)>& portalOf) {
    World w;
    w.gridHeight = static_cast<int>(rows.size());
    w.gridWidth = 0;
    for (const std::string& r : rows) w.gridWidth = std::max(w.gridWidth, static_cast<int>(r.size()));
    w.gridCell = cell;
    const int W = w.gridWidth, H = w.gridHeight;
    auto at = [&](int x, int y) -> char {
        if (x < 0 || y < 0 || y >= H) return '#';
        const std::string& r = rows[static_cast<size_t>(y)];
        return x < static_cast<int>(r.size()) ? r[static_cast<size_t>(x)] : '#';
    };
    std::vector<int8_t> portal(static_cast<size_t>(W) * static_cast<size_t>(H), 0);
    std::vector<PortalState> state(portal.size(), PortalState::Open);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            PortalState s = PortalState::Open;
            if (at(x, y) != '#' && portalOf && portalOf(at(x, y), s)) {
                portal[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)] = 1;
                state[static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)] = s;
            }
        }
    w.cellZone.assign(portal.size(), -1);
    const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            if (at(x, y) == '#' || portal[i] || w.cellZone[i] >= 0) continue;
            const int z = static_cast<int>(w.m_zones.size());
            Zone zone;
            zone.lo = glm::vec3(std::numeric_limits<float>::max());
            zone.hi = glm::vec3(-std::numeric_limits<float>::max());
            std::deque<std::pair<int, int>> q{ { x, y } };
            w.cellZone[i] = z;
            while (!q.empty()) {
                const auto [cx, cy] = q.front();
                q.pop_front();
                const glm::vec3 c = w.cellPos(cx, cy);
                zone.lo = glm::min(zone.lo, c - glm::vec3(cell * 0.5f, 0.0f, cell * 0.5f));
                zone.hi = glm::max(zone.hi, c + glm::vec3(cell * 0.5f, 4.0f, cell * 0.5f));
                for (int k = 0; k < 4; ++k) {
                    const int nx = cx + dx[k], ny = cy + dy[k];
                    if (nx < 0 || ny < 0 || nx >= W || ny >= H || at(nx, ny) == '#') continue;
                    const size_t ni = static_cast<size_t>(ny) * static_cast<size_t>(W) + static_cast<size_t>(nx);
                    if (portal[ni] || w.cellZone[ni] >= 0) continue;
                    w.cellZone[ni] = z;
                    q.push_back({ nx, ny });
                }
            }
            zone.name = "zone " + std::to_string(z);
            w.m_zones.push_back(zone);
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const size_t i = static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x);
            if (!portal[i]) continue;
            std::vector<int> sides;
            for (int k = 0; k < 4; ++k) {
                const int nx = x + dx[k], ny = y + dy[k];
                if (nx < 0 || ny < 0 || nx >= W || ny >= H) continue;
                const int z = w.cellZone[static_cast<size_t>(ny) * static_cast<size_t>(W) + static_cast<size_t>(nx)];
                if (z >= 0 && std::find(sides.begin(), sides.end(), z) == sides.end()) sides.push_back(z);
            }
            if (sides.empty()) continue;
            Portal p;
            p.a = sides[0];
            p.b = sides.size() > 1 ? sides[1] : sides[0];
            p.pos = w.cellPos(x, y);
            p.state = state[i];
            w.m_portals.push_back(p);
        }
    return w;
}

Alert::State update(Alert& a, const Heard* heard, float dt) {
    if (heard) {
        a.level = std::min(1.0f, a.level + a.gainPerDb * std::max(0.0f, heard->over) + 0.05f);
        a.lastHeard = heard->from;
        a.since = 0.0f;
    } else {
        a.since += dt;
        if (a.since > 3.0f) a.level = std::max(0.0f, a.level - a.decay * dt);
    }
    a.state = a.level >= a.alerted ? Alert::State::Alerted : (a.level >= a.curious ? Alert::State::Curious : Alert::State::Calm);
    return a.state;
}

const char* toString(Alert::State s) {
    switch (s) {
    case Alert::State::Calm: return "calm";
    case Alert::State::Curious: return "curious";
    case Alert::State::Alerted: return "alerted";
    }
    return "calm";
}

} // namespace khy::hearing
