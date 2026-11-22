#include "TownWalk.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace kke_crowd {

namespace {

float pointSegment(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-8f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

float cross2(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }

bool segmentsCross(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d) {
    const float d1 = cross2(b - a, c - a), d2 = cross2(b - a, d - a), d3 = cross2(d - c, a - c), d4 = cross2(d - c, b - c);
    return ((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f)) && d1 != 0.0f && d2 != 0.0f && d3 != 0.0f && d4 != 0.0f;
}

float segmentSegment(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d) {
    if (segmentsCross(a, b, c, d)) return 0.0f;
    return std::min({ pointSegment(a, c, d), pointSegment(b, c, d), pointSegment(c, a, b), pointSegment(d, a, b) });
}

bool isWallRole(KitRole r) {
    return r <= KitRole::ShopGlassDoor || r == KitRole::InnerWall || r == KitRole::InnerDoor || r == KitRole::ElevatorDoor || r == KitRole::Fence ||
           r == KitRole::Hedge;
}

bool isDoorRole(KitRole r) { return r == KitRole::WallDoor || r == KitRole::ShopGlassDoor || r == KitRole::InnerDoor || r == KitRole::ElevatorDoor; }

} // namespace

WalkPlan walkPlan(const std::vector<KitPiece>& kit, int storey, glm::vec2 near, float reach, bool liftsOpen, bool cellsSolid) {
    WalkPlan out;
    constexpr float kHalfDoor = 0.45f;
    for (const KitPiece& p : kit) {
        if (p.storey != storey) continue;
        const glm::vec2 at(p.pos.x, p.pos.z);
        if (glm::length(at - near) > reach + kKitModule * 1.5f) continue;
        const float yaw = glm::radians(p.yaw);
        const glm::vec2 along(std::cos(yaw), -std::sin(yaw)), out2(std::sin(yaw), std::cos(yaw));
        if (p.role == KitRole::Pillar) {
            out.walls.push_back({ at, at, 0.2f });
            continue;
        }
        if (p.role == KitRole::Stair || p.role == KitRole::ElevatorCar) {
            if (!cellsSolid) continue;
            // The cell (pivot at its corner, the plan's frame: x along `along`, z along `out2`): its square.
            const glm::vec2 c0 = at, c1 = at + along * kKitModule, c2 = c1 + out2 * kKitModule, c3 = at + out2 * kKitModule;
            const glm::vec2 corners[4] = { c0, c1, c2, c3 };
            for (int k = 0; k < 4; ++k) out.walls.push_back({ corners[k], corners[(k + 1) % 4], 0.05f });
            continue;
        }
        if (!isWallRole(p.role)) continue;
        const float thick = p.role == KitRole::InnerWall || p.role == KitRole::InnerDoor || p.role == KitRole::ElevatorDoor ? 0.06f : kKitWallHalf;
        const glm::vec2 a = at, b = at + along * kKitModule, mid = at + along * (0.5f * kKitModule);
        const bool door = isDoorRole(p.role) && (p.role != KitRole::ElevatorDoor || liftsOpen);
        if (!door) {
            out.walls.push_back({ a, b, thick });
            continue;
        }
        out.walls.push_back({ a, mid - along * kHalfDoor, thick });
        out.walls.push_back({ mid + along * kHalfDoor, b, thick });
        out.doors.push_back({ mid, out2 });
    }
    return out;
}

bool walkClear(const WalkPlan& plan, glm::vec2 a, glm::vec2 b, float radius) {
    for (const WalkWall& w : plan.walls)
        if (segmentSegment(a, b, w.a, w.b) < radius + w.thick) return false;
    return true;
}

std::vector<glm::vec2> walkRoute(const WalkPlan& plan, glm::vec2 from, glm::vec2 to, float radius) {
    if (walkClear(plan, from, to, radius)) return { to };
    // The nodes: from, to, and each doorway's middle and approach points either side.
    std::vector<glm::vec2> nodes{ from, to };
    for (const WalkDoor& d : plan.doors) {
        nodes.push_back(d.mid + d.normal * 0.7f);
        nodes.push_back(d.mid);
        nodes.push_back(d.mid - d.normal * 0.7f);
    }
    const size_t n = nodes.size();
    std::vector<float> dist(n, std::numeric_limits<float>::max());
    std::vector<int> prev(n, -1);
    std::vector<bool> done(n, false);
    dist[0] = 0.0f;
    for (size_t step = 0; step < n; ++step) {
        int u = -1;
        for (size_t i = 0; i < n; ++i)
            if (!done[i] && dist[i] < std::numeric_limits<float>::max() && (u < 0 || dist[i] < dist[static_cast<size_t>(u)])) u = static_cast<int>(i);
        if (u < 0 || u == 1) break;
        done[static_cast<size_t>(u)] = true;
        for (size_t v = 0; v < n; ++v) {
            if (done[v]) continue;
            const float len = glm::length(nodes[v] - nodes[static_cast<size_t>(u)]);
            if (dist[static_cast<size_t>(u)] + len >= dist[v]) continue;
            // A doorway's middle sits between its jambs: only reached straight through (approach to middle).
            if (!walkClear(plan, nodes[static_cast<size_t>(u)], nodes[v], radius)) {
                const bool throughDoor = (u >= 2 && v >= 2 && (static_cast<size_t>(u) - 2) / 3 == (v - 2) / 3);
                if (!throughDoor) continue;
            }
            dist[v] = dist[static_cast<size_t>(u)] + len;
            prev[v] = u;
        }
    }
    if (prev[1] < 0) return { to };
    std::vector<glm::vec2> route;
    for (int k = 1; k > 0; k = prev[static_cast<size_t>(k)]) route.push_back(nodes[static_cast<size_t>(k)]);
    std::reverse(route.begin(), route.end());
    return route;
}

glm::vec2 walkKeepClear(const WalkPlan& plan, glm::vec2 p, float radius) {
    for (int pass = 0; pass < 4; ++pass) {
        bool moved = false;
        for (const WalkWall& w : plan.walls) {
            const glm::vec2 ab = w.b - w.a;
            const float len2 = glm::dot(ab, ab);
            const float t = len2 > 1e-8f ? std::clamp(glm::dot(p - w.a, ab) / len2, 0.0f, 1.0f) : 0.0f;
            const glm::vec2 c = w.a + ab * t, off = p - c;
            const float d = glm::length(off), need = radius + w.thick;
            if (d >= need) continue;
            glm::vec2 dir = d > 1e-5f ? off / d : (len2 > 1e-8f ? glm::vec2(-ab.y, ab.x) / std::sqrt(len2) : glm::vec2(1.0f, 0.0f));
            p = c + dir * need;
            moved = true;
        }
        if (!moved) break;
    }
    return p;
}

} // namespace kke_crowd
