// Credit: see khy/City.h.

#include "khy/City.h"
#include "khy/Isolation.h"
#include "khy/Steps.h"
#include "khy/Random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <system_error>

namespace khy::city {

using nlohmann::json;
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kHalfPi = kPi * 0.5f;

float angleDiff(float a, float b) { // a - b wrapped to -pi..pi
    float d = std::fmod(a - b, 2.0f * kPi);
    if (d > kPi) d -= 2.0f * kPi;
    if (d < -kPi) d += 2.0f * kPi;
    return d;
}

float polygonArea(const std::vector<glm::vec2>& p) {
    float a = 0.0f;
    for (size_t i = 0; i < p.size(); ++i) {
        const glm::vec2 &u = p[i], &v = p[(i + 1) % p.size()];
        a += u.x * v.y - v.x * u.y;
    }
    return a * 0.5f;
}

bool inside(const std::vector<glm::vec2>& poly, const glm::vec2& p) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        if (((poly[i].y > p.y) != (poly[j].y > p.y)) && p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x) in = !in;
    return in;
}

float distToSegment(const glm::vec2& p, const glm::vec2& a, const glm::vec2& b) {
    const glm::vec2 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

float distToPolygon(const std::vector<glm::vec2>& poly, const glm::vec2& p) {
    float d = 1e9f;
    for (size_t i = 0; i < poly.size(); ++i) d = std::min(d, distToSegment(p, poly[i], poly[(i + 1) % poly.size()]));
    return d;
}

// Where segment p..p2 crosses q..q2: t along the first, u along the second.
bool crossing(const glm::vec2& p, const glm::vec2& p2, const glm::vec2& q, const glm::vec2& q2, float& t, float& u) {
    const glm::vec2 r = p2 - p, s = q2 - q;
    const float den = r.x * s.y - r.y * s.x;
    if (std::fabs(den) < 1e-6f) return false;
    t = ((q.x - p.x) * s.y - (q.y - p.y) * s.x) / den;
    u = ((q.x - p.x) * r.y - (q.y - p.y) * r.x) / den;
    return t > 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

const char* styleName(Style s) {
    switch (s) {
    case Style::Auto: return "Auto";
    case Style::Residential: return "Residential";
    case Style::Shops: return "Shops";
    case Style::Mixed: return "Mixed";
    case Style::Park: return "Park";
    case Style::Work: return "Work";
    }
    return "Auto";
}

bool styleFromName(const std::string& name, Style& out) {
    const std::string n = lower(name);
    for (Style s : { Style::Auto, Style::Residential, Style::Shops, Style::Mixed, Style::Park, Style::Work })
        if (n == lower(styleName(s))) {
            out = s;
            return true;
        }
    return false;
}

City::City(Params p) : params(p) {
    params.cells = std::clamp(params.cells, 8, 256);
    params.size = std::clamp(params.size, 64.0f, 8192.0f);
    const size_t n = size_t(params.cells) * size_t(params.cells);
    population.assign(n, 0.0f);
    direction.assign(n, 0.0f);
    directed.assign(n, 0);
}

// ---- painting ----------------------------------------------------------------------

void City::paintPopulation(const glm::vec2& at, float radius, float amount) {
    if (!(radius > 0.0f)) return;
    const float cell = params.size / float(params.cells), half = params.size * 0.5f;
    const int x0 = std::max(0, int(std::floor((at.x - radius + half) / cell))), x1 = std::min(params.cells - 1, int(std::ceil((at.x + radius + half) / cell)));
    const int z0 = std::max(0, int(std::floor((at.y - radius + half) / cell))), z1 = std::min(params.cells - 1, int(std::ceil((at.y + radius + half) / cell)));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 c(-half + (float(x) + 0.5f) * cell, -half + (float(z) + 0.5f) * cell);
            const float d = glm::length(c - at) / radius;
            if (d >= 1.0f) continue;
            const float fall = 1.0f - d * d;
            float& v = population[size_t(cellIndex(x, z))];
            v = std::clamp(v + amount * fall, 0.0f, 1.0f);
        }
}

void City::paintDirection(const glm::vec2& at, float radius, float angle) {
    if (!(radius > 0.0f) || !std::isfinite(angle)) return;
    const float cell = params.size / float(params.cells), half = params.size * 0.5f;
    const int x0 = std::max(0, int(std::floor((at.x - radius + half) / cell))), x1 = std::min(params.cells - 1, int(std::ceil((at.x + radius + half) / cell)));
    const int z0 = std::max(0, int(std::floor((at.y - radius + half) / cell))), z1 = std::min(params.cells - 1, int(std::ceil((at.y + radius + half) / cell)));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 c(-half + (float(x) + 0.5f) * cell, -half + (float(z) + 0.5f) * cell);
            if (glm::length(c - at) >= radius) continue;
            const size_t i = size_t(cellIndex(x, z));
            if (!directed[i]) {
                direction[i] = angle;
                directed[i] = 1;
            } else {
                // Move towards the new angle by the shortest way, a quarter turn counting as the same.
                float d = angleDiff(angle, direction[i]);
                d = std::fmod(d + kHalfPi * 0.5f + 4.0f * kPi, kHalfPi) - kHalfPi * 0.5f;
                direction[i] += d * 0.6f;
            }
        }
}

float City::populationAt(const glm::vec2& at) const {
    const float cell = params.size / float(params.cells), half = params.size * 0.5f;
    const float fx = (at.x + half) / cell - 0.5f, fz = (at.y + half) / cell - 0.5f;
    if (fx < -0.5f || fz < -0.5f || fx > float(params.cells) - 0.5f || fz > float(params.cells) - 0.5f) return 0.0f;
    const int x0 = int(std::floor(fx)), z0 = int(std::floor(fz));
    const float tx = fx - float(x0), tz = fz - float(z0);
    auto at2 = [&](int x, int z) { return population[size_t(cellIndex(std::clamp(x, 0, params.cells - 1), std::clamp(z, 0, params.cells - 1)))]; };
    return (at2(x0, z0) * (1 - tx) + at2(x0 + 1, z0) * tx) * (1 - tz) + (at2(x0, z0 + 1) * (1 - tx) + at2(x0 + 1, z0 + 1) * tx) * tz;
}

float City::directionAt(const glm::vec2& at, bool* painted) const {
    const float cell = params.size / float(params.cells), half = params.size * 0.5f;
    const int x = std::clamp(int(std::floor((at.x + half) / cell)), 0, params.cells - 1), z = std::clamp(int(std::floor((at.y + half) / cell)), 0, params.cells - 1);
    const size_t i = size_t(cellIndex(x, z));
    if (painted) *painted = directed[i] != 0;
    return directed[i] ? direction[i] : 0.0f;
}

// ---- centres -----------------------------------------------------------------------

void City::addCentre(const glm::vec2& at) { centres.push_back(at); }

bool City::removeCentre(const glm::vec2& at, float radius) {
    int best = -1;
    float bestD = radius;
    for (size_t i = 0; i < centres.size(); ++i) {
        const float d = glm::length(centres[i] - at);
        if (d <= bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best < 0) return false;
    centres.erase(centres.begin() + best);
    return true;
}

// ---- roads -------------------------------------------------------------------------

int City::addNode(const glm::vec2& p) {
    nodes.push_back({ p });
    return int(nodes.size()) - 1;
}

void City::addEdgeIfNew(int a, int b, uint8_t kind, bool manual) {
    if (a == b) return;
    for (const Edge& e : edges)
        if ((e.a == a && e.b == b) || (e.a == b && e.b == a)) return;
    edges.push_back({ a, b, kind, manual });
}

void City::splitEdge(size_t edge, int middle) {
    const Edge e = edges[edge];
    edges[edge].b = middle;
    edges.push_back({ middle, e.b, e.kind, e.manual });
}

void City::clearRoads() {
    // Keep manual roads and the nodes they use.
    std::vector<Edge> keep;
    for (const Edge& e : edges)
        if (e.manual) keep.push_back(e);
    std::vector<int> remap(nodes.size(), -1);
    std::vector<Node> kept;
    for (Edge& e : keep) {
        for (int* end : { &e.a, &e.b }) {
            if (remap[size_t(*end)] < 0) {
                remap[size_t(*end)] = int(kept.size());
                kept.push_back(nodes[size_t(*end)]);
            }
            *end = remap[size_t(*end)];
        }
    }
    nodes = std::move(kept);
    edges = std::move(keep);
    blocks.clear();
}

void City::grow() {
    clearRoads();
    Rng rng(params.seed);
    auto rand01 = [&] { return rng.unit(); };
    struct Front {
        int node;
        float heading;
        uint8_t kind;
    };
    std::deque<Front> queue;
    const float half = params.size * 0.5f;
    auto inCity = [&](const glm::vec2& p) { return p.x > -half && p.x < half && p.y > -half && p.y < half; };
    // No centre placed: grow from the most populated spot, so painting people and pressing Grow is enough.
    std::vector<glm::vec2> from = centres;
    if (from.empty()) {
        float best = params.minPopulation;
        const float cell = std::max(params.size / 64.0f, 1.0f);
        for (const float y : khy::stepsBelow<float>(-half + cell * 0.5f, half, cell))
            for (const float x : khy::stepsBelow<float>(-half + cell * 0.5f, half, cell)) {
                const float pop = populationAt({ x, y });
                if (pop > best) {
                    best = pop;
                    from.assign(1, glm::vec2(x, y));
                }
            }
    }
    for (const glm::vec2& c : from) {
        if (!inCity(c)) continue;
        int n = nodeAt(c, 1.0f);
        if (n < 0) n = addNode(c);
        const float a = directionAt(c);
        for (int k = 0; k < 4; ++k) queue.push_back({ n, a + float(k) * kHalfPi, 0 });
    }
    const float step = std::max(params.step, 2.0f), snap = step * 0.6f;
    while (!queue.empty() && nodes.size() < kMaxNodes) {
        Front f = queue.front();
        queue.pop_front();
        int cur = f.node;
        float heading = f.heading, since = 0.0f;
        for (int s = 0; s < 80 && nodes.size() < kMaxNodes; ++s) {
            const glm::vec2 here = nodes[size_t(cur)].p;
            // Follow the direction map: the nearest of its four directions, turning a little at a time.
            bool painted = false;
            const float field = directionAt(here, &painted);
            {
                float best = 1e9f;
                for (int k = 0; k < 4; ++k) {
                    const float d = angleDiff(field + float(k) * kHalfPi, heading);
                    if (std::fabs(d) < std::fabs(best)) best = d;
                }
                heading += std::clamp(best, -0.35f, 0.35f);
            }
            const glm::vec2 dir(std::cos(heading), std::sin(heading));
            const glm::vec2 next = here + dir * step;
            if (!inCity(next) || populationAt(next) < params.minPopulation) break;
            // A road in the way: end on it (splitting it), or on a node close by.
            float bestT = 2.0f;
            size_t hitEdge = 0;
            float hitU = 0.0f;
            for (size_t e = 0; e < edges.size(); ++e) {
                if (edges[e].a == cur || edges[e].b == cur) continue;
                float t, u;
                if (crossing(here, next, nodes[size_t(edges[e].a)].p, nodes[size_t(edges[e].b)].p, t, u) && t < bestT) {
                    bestT = t;
                    hitEdge = e;
                    hitU = u;
                }
            }
            if (bestT <= 1.0f) {
                const Edge e = edges[hitEdge];
                const glm::vec2 a = nodes[size_t(e.a)].p, b = nodes[size_t(e.b)].p;
                const glm::vec2 at = a + (b - a) * hitU;
                int end;
                if (glm::length(at - a) < snap) end = e.a;
                else if (glm::length(at - b) < snap) end = e.b;
                else {
                    end = addNode(at);
                    splitEdge(hitEdge, end);
                }
                addEdgeIfNew(cur, end, f.kind, false);
                break;
            }
            const int near = nodeAt(next, snap);
            if (near >= 0 && near != cur) {
                addEdgeIfNew(cur, near, f.kind, false);
                break;
            }
            const int nn = addNode(next);
            addEdgeIfNew(cur, nn, f.kind, false);
            cur = nn;
            since += step;
            if (since >= params.spacing) {
                since = 0.0f;
                if (rand01() < 0.85f && populationAt(next) > params.minPopulation * 1.3f) {
                    queue.push_back({ cur, heading + kHalfPi, 1 });
                    queue.push_back({ cur, heading - kHalfPi, 1 });
                }
            }
        }
    }
    rebuildBlocks();
}

bool City::moveNode(int node, const glm::vec2& to) {
    if (node < 0 || size_t(node) >= nodes.size()) return false;
    const float half = params.size * 0.5f;
    nodes[size_t(node)].p = glm::clamp(to, glm::vec2(-half), glm::vec2(half));
    rebuildBlocks();
    return true;
}

int City::nodeAt(const glm::vec2& at, float radius) const {
    int best = -1;
    float bestD = radius;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const float d = glm::length(nodes[i].p - at);
        if (d <= bestD) {
            bestD = d;
            best = int(i);
        }
    }
    return best;
}

void City::addRoad(const glm::vec2& from, const glm::vec2& to, float snap) {
    if (nodes.size() + 2 > kMaxNodes) return;
    int a = nodeAt(from, snap);
    if (a < 0) a = addNode(from);
    int b = nodeAt(to, snap);
    if (b < 0) b = addNode(to);
    addEdgeIfNew(a, b, 1, true);
    rebuildBlocks();
}

bool City::removeRoadAt(const glm::vec2& at, float radius) {
    int best = -1;
    float bestD = radius;
    for (size_t i = 0; i < edges.size(); ++i) {
        const float d = distToSegment(at, nodes[size_t(edges[i].a)].p, nodes[size_t(edges[i].b)].p);
        if (d <= bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best < 0) return false;
    edges.erase(edges.begin() + best);
    rebuildBlocks();
    return true;
}

// ---- blocks ------------------------------------------------------------------------

void City::rebuildBlocks() {
    // Remember what was asked for, by where each block lies, so growing or dragging a road keeps the styles.
    for (const Block& b : blocks)
        if (b.style != Style::Auto) {
            bool known = false;
            for (StyleMemory& m : m_styles)
                if (glm::length(m.at - b.centre) < 1.0f) {
                    m.style = b.style;
                    known = true;
                }
            if (!known) m_styles.push_back({ b.centre, b.style });
        }
    blocks.clear();
    const size_t n = nodes.size();
    // Neighbours of each node, by angle; dead ends cut off (they are roads, not block edges).
    std::vector<std::vector<std::pair<float, int>>> adj(n);
    for (const Edge& e : edges) {
        if (e.a == e.b) continue;
        const glm::vec2 d = nodes[size_t(e.b)].p - nodes[size_t(e.a)].p;
        adj[size_t(e.a)].push_back({ std::atan2(d.y, d.x), e.b });
        adj[size_t(e.b)].push_back({ std::atan2(-d.y, -d.x), e.a });
    }
    std::vector<int> degree(n);
    std::deque<int> dead;
    for (size_t i = 0; i < n; ++i) {
        degree[i] = int(adj[i].size());
        if (degree[i] <= 1) dead.push_back(int(i));
    }
    std::vector<bool> gone(n, false);
    while (!dead.empty()) {
        const int d = dead.front();
        dead.pop_front();
        if (gone[size_t(d)]) continue;
        gone[size_t(d)] = true;
        for (const auto& [ang, nb] : adj[size_t(d)])
            if (!gone[size_t(nb)] && --degree[size_t(nb)] <= 1) dead.push_back(nb);
    }
    for (size_t i = 0; i < n; ++i) {
        auto& list = adj[i];
        list.erase(std::remove_if(list.begin(), list.end(), [&](const std::pair<float, int>& x) { return gone[i] || gone[size_t(x.second)]; }), list.end());
        std::sort(list.begin(), list.end());
    }
    // Walk the faces: each directed road once, turning to the next road clockwise at each end.
    std::set<std::pair<int, int>> seen;
    for (size_t u = 0; u < n && blocks.size() < kMaxBlocks; ++u)
        for (const auto& [ang, v0] : adj[u]) {
            if (seen.count({ int(u), v0 })) continue;
            std::vector<glm::vec2> poly;
            int a = int(u), b = v0;
            bool ok = true;
            for (size_t guard = 0; guard < n * 2 + 8; ++guard) {
                seen.insert({ a, b });
                poly.push_back(nodes[size_t(a)].p);
                const auto& list = adj[size_t(b)];
                size_t at = list.size();
                for (size_t k = 0; k < list.size(); ++k)
                    if (list[k].second == a) at = k;
                if (at == list.size()) {
                    ok = false;
                    break;
                }
                const int c = list[(at + list.size() - 1) % list.size()].second;
                a = b;
                b = c;
                if (a == int(u) && b == v0) break;
            }
            if (!ok || poly.size() < 3) continue;
            const float area = polygonArea(poly);
            if (area < params.minBlock || area > params.maxBlock) continue;
            Block block;
            block.outline = std::move(poly);
            block.area = area;
            glm::vec2 c(0.0f);
            for (const glm::vec2& p : block.outline) c += p;
            block.centre = c / float(block.outline.size());
            for (const StyleMemory& m : m_styles)
                if (glm::length(m.at - block.centre) < 20.0f) block.style = m.style;
            blocks.push_back(std::move(block));
        }
    for (Block& b : blocks) {
        const float pop = populationAt(b.centre);
        b.resolved = b.style != Style::Auto ? b.style : pop > 0.75f ? Style::Shops : pop > 0.4f ? Style::Mixed : Style::Residential;
        fillLots(b);
    }
    // Score: how many of home, shop, work and park a walk from the block's middle reaches.
    std::vector<unsigned> kinds(blocks.size(), 0);
    for (size_t i = 0; i < blocks.size(); ++i) {
        const Block& b = blocks[i];
        unsigned k = 0;
        if (b.resolved == Style::Park) k |= 8u;
        for (const Lot& l : b.lots) k |= 1u << unsigned(l.use);
        kinds[i] = k;
    }
    for (size_t i = 0; i < blocks.size(); ++i) {
        unsigned k = 0;
        for (size_t j = 0; j < blocks.size(); ++j)
            if (glm::length(blocks[i].centre - blocks[j].centre) <= params.walk) k |= kinds[j];
        int count = 0;
        for (unsigned bit = 1; bit <= 8; bit <<= 1) count += (k & bit) ? 1 : 0;
        blocks[i].score = float(count) / 4.0f;
    }
}

void City::fillLots(Block& b) const {
    b.lots.clear();
    if (b.resolved == Style::Park || b.outline.size() < 3) return;
    // The turn that gives the smallest box round the outline.
    float bestArea = 1e18f, bestAngle = 0.0f;
    glm::vec2 bestLo(0.0f), bestHi(0.0f);
    for (size_t i = 0; i < b.outline.size(); ++i) {
        const glm::vec2 d = b.outline[(i + 1) % b.outline.size()] - b.outline[i];
        if (glm::length(d) < 1e-3f) continue;
        const float ang = std::atan2(d.y, d.x), c = std::cos(-ang), s = std::sin(-ang);
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (const glm::vec2& p : b.outline) {
            const glm::vec2 q(p.x * c - p.y * s, p.x * s + p.y * c);
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
        const float area = (hi.x - lo.x) * (hi.y - lo.y);
        if (area < bestArea) {
            bestArea = area;
            bestAngle = ang;
            bestLo = lo;
            bestHi = hi;
        }
    }
    if (bestArea >= 1e17f) return;
    const float c = std::cos(bestAngle), s = std::sin(bestAngle);
    auto back = [&](const glm::vec2& q) { return glm::vec2(q.x * c - q.y * s, q.x * s + q.y * c); };
    const float w = std::max(params.lotWidth, 3.0f), d = std::max(params.lotDepth, 3.0f), margin = params.roadHalfWidth + 0.5f;
    size_t index = 0;
    for (const float y : khy::steps<float>(bestLo.y + margin, bestHi.y - margin + 0.01f - d, d))
        for (const float x : khy::steps<float>(bestLo.x + margin, bestHi.x - margin + 0.01f - w, w)) {
            const glm::vec2 centre = back(glm::vec2(x + w * 0.5f, y + d * 0.5f));
            bool fits = true;
            for (const glm::vec2 corner : { glm::vec2(x, y), glm::vec2(x + w, y), glm::vec2(x + w, y + d), glm::vec2(x, y + d) }) {
                const glm::vec2 p = back(corner);
                if (!inside(b.outline, p) || distToPolygon(b.outline, p) < margin) {
                    fits = false;
                    break;
                }
            }
            if (!fits) continue;
            Lot lot;
            lot.centre = centre;
            lot.size = glm::vec2(w, d);
            lot.angle = bestAngle;
            switch (b.resolved) {
            case Style::Shops: lot.use = Use::Shop; break;
            case Style::Work: lot.use = Use::Work; break;
            case Style::Mixed: lot.use = index % 5 == 0 ? Use::Shop : index % 7 == 3 ? Use::Work : Use::Home; break;
            default: lot.use = Use::Home; break;
            }
            ++index;
            b.lots.push_back(lot);
            if (b.lots.size() >= kMaxLotsPerBlock) return;
        }
}

int City::blockAt(const glm::vec2& at) const {
    for (size_t i = 0; i < blocks.size(); ++i)
        if (inside(blocks[i].outline, at)) return int(i);
    return -1;
}

bool City::setStyle(int block, Style style) {
    if (block < 0 || size_t(block) >= blocks.size()) return false;
    const glm::vec2 at = blocks[size_t(block)].centre;
    bool known = false;
    for (StyleMemory& m : m_styles)
        if (glm::length(m.at - at) < 1.0f) {
            m.style = style;
            known = true;
        }
    if (!known) m_styles.push_back({ at, style });
    blocks[size_t(block)].style = style;
    rebuildBlocks();
    return true;
}

// ---- files -------------------------------------------------------------------------

json City::toJson() const {
    json j;
    j["format"] = "khy-city-1";
    j["size"] = params.size;
    j["cells"] = params.cells;
    j["seed"] = params.seed;
    j["spacing"] = params.spacing;
    j["step"] = params.step;
    j["minPopulation"] = params.minPopulation;
    j["roadHalfWidth"] = params.roadHalfWidth;
    j["lotWidth"] = params.lotWidth;
    j["lotDepth"] = params.lotDepth;
    j["walk"] = params.walk;
    json pop = json::array(), dir = json::array();
    for (size_t i = 0; i < population.size(); ++i) {
        pop.push_back(std::round(population[i] * 100.0f) / 100.0f);
        dir.push_back(directed[i] ? json(std::round(direction[i] * 1000.0f) / 1000.0f) : json(nullptr));
    }
    j["population"] = pop;
    j["direction"] = dir;
    json cs = json::array();
    for (const glm::vec2& c : centres) cs.push_back({ c.x, c.y });
    j["centres"] = cs;
    json ns = json::array();
    for (const Node& n : nodes) ns.push_back({ n.p.x, n.p.y });
    j["nodes"] = ns;
    json es = json::array();
    for (const Edge& e : edges) es.push_back({ { "a", e.a }, { "b", e.b }, { "kind", e.kind }, { "manual", e.manual } });
    j["roads"] = es;
    json st = json::array();
    for (const Block& b : blocks)
        if (b.style != Style::Auto) st.push_back({ { "x", b.centre.x }, { "z", b.centre.y }, { "style", styleName(b.style) } });
    j["styles"] = st;
    return j;
}

bool City::fromJson(const json& j, City& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!j.is_object() || j.value("format", "") != "khy-city-1") return fail("not a khy city file (format khy-city-1)");
    Params p;
    p.size = j.value("size", p.size);
    p.cells = j.value("cells", p.cells);
    p.seed = j.value("seed", p.seed);
    p.spacing = j.value("spacing", p.spacing);
    p.step = j.value("step", p.step);
    p.minPopulation = j.value("minPopulation", p.minPopulation);
    p.roadHalfWidth = j.value("roadHalfWidth", p.roadHalfWidth);
    p.lotWidth = j.value("lotWidth", p.lotWidth);
    p.lotDepth = j.value("lotDepth", p.lotDepth);
    p.walk = j.value("walk", p.walk);
    if (p.cells < 8 || p.cells > 256) return fail("cells must be 8 to 256");
    City c(p);
    const size_t cells = size_t(c.params.cells) * size_t(c.params.cells);
    if (!j.contains("population") || !j["population"].is_array() || j["population"].size() != cells) return fail("population must hold cells x cells numbers");
    if (!j.contains("direction") || !j["direction"].is_array() || j["direction"].size() != cells) return fail("direction must hold cells x cells numbers or null");
    for (size_t i = 0; i < cells; ++i) {
        if (!j["population"][i].is_number()) return fail("population[" + std::to_string(i) + "]: a number please");
        c.population[i] = std::clamp(j["population"][i].get<float>(), 0.0f, 1.0f);
        if (j["direction"][i].is_number()) {
            c.direction[i] = j["direction"][i].get<float>();
            c.directed[i] = 1;
        }
    }
    for (const json& v : j.value("centres", json::array())) {
        if (!v.is_array() || v.size() != 2) return fail("centres: [x, z] pairs");
        c.centres.push_back({ v[0].get<float>(), v[1].get<float>() });
    }
    const json ns = j.value("nodes", json::array());
    if (ns.size() > kMaxNodes) return fail("too many nodes");
    for (const json& v : ns) {
        if (!v.is_array() || v.size() != 2) return fail("nodes: [x, z] pairs");
        c.nodes.push_back({ { v[0].get<float>(), v[1].get<float>() } });
    }
    for (const json& v : j.value("roads", json::array())) {
        Edge e;
        e.a = v.value("a", -1);
        e.b = v.value("b", -1);
        e.kind = uint8_t(v.value("kind", 1));
        e.manual = v.value("manual", false);
        if (e.a < 0 || e.b < 0 || size_t(e.a) >= c.nodes.size() || size_t(e.b) >= c.nodes.size()) return fail("roads: a and b must be node numbers");
        c.edges.push_back(e);
    }
    for (const json& v : j.value("styles", json::array())) {
        Style s;
        if (!styleFromName(v.value("style", ""), s)) return fail("styles: unknown style '" + v.value("style", "") + "'");
        c.m_styles.push_back({ { v.value("x", 0.0f), v.value("z", 0.0f) }, s });
    }
    c.rebuildBlocks();
    out = std::move(c);
    return true;
}

bool City::save(const std::filesystem::path& file, std::string* error) const {
    std::error_code ec;
    if (file.has_parent_path()) khy::isolation::makeFolders(file.parent_path(), ec);
    khy::isolation::ofstream out(file, std::ios::binary);
    if (!out) {
        if (error) *error = file.string() + ": can't write";
        return false;
    }
    out << toJson().dump(1) << "\n";
    if (!out) {
        if (error) *error = file.string() + ": write failed";
        return false;
    }
    return true;
}

bool City::load(const std::filesystem::path& file, City& out, std::string* error) {
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file.string() + ": can't open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    json j = json::parse(ss.str(), nullptr, false);
    if (j.is_discarded()) {
        if (error) *error = file.string() + ": not valid JSON";
        return false;
    }
    std::string why;
    if (!fromJson(j, out, &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    return true;
}

} // namespace khy::city
