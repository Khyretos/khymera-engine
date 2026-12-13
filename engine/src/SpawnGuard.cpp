// The spawn guard: see khy/SpawnGuard.h.

#include "khy/SpawnGuard.h"

#include "khy/DevTools.h"
#include "khy/Log.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace khy {

namespace {

std::string where(const glm::vec3& p) {
    char b[96];
    std::snprintf(b, sizeof(b), "(%.2f, %.2f, %.2f)", p.x, p.y, p.z);
    return b;
}

bool ignored(const std::vector<RigidWorld::BodyId>& ignore, RigidWorld::BodyId id) {
    return std::find(ignore.begin(), ignore.end(), id) != ignore.end();
}

} // namespace

SpawnCheck checkSpawn(const RigidWorld& world, const SpawnShape& s, const SpawnGuardSettings& g, const std::vector<RigidWorld::BodyId>& ignore) {
    SpawnCheck out;
    const glm::vec3 up = s.rotation * glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 bottom = s.centre - up * s.half.y;
    // 3. the map
    if (g.haveBounds && (bottom.x < g.boundsMin.x || bottom.x > g.boundsMax.x || bottom.z < g.boundsMin.y || bottom.z > g.boundsMax.y)) {
        out.ok = false;
        out.why = "outside the map (x " + std::to_string(g.boundsMin.x) + ".." + std::to_string(g.boundsMax.x) + ", z " + std::to_string(g.boundsMin.y) +
                  ".." + std::to_string(g.boundsMax.y) + ")";
        return out;
    }
    // 1. ground: straight down from a little over its bottom (it may stand sunk a few cm), through its own bodies.
    const float lift = 0.3f;
    const RigidWorld::RayHit ground = world.raycast(bottom + glm::vec3(0.0f, lift, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), g.groundReach + lift,
                                                    [&](RigidWorld::BodyId id, RigidWorld::Motion) { return !ignored(ignore, id); });
    if (!ground.hit) {
        char b[96];
        std::snprintf(b, sizeof(b), "no ground under it within %.1f m (it would fall)", g.groundReach);
        out.ok = false;
        out.why = b;
        return out;
    }
    // 2. room: its box less the bottom and a skin, cast a millimetre up; touching at the start = standing in a body.
    glm::vec3 h = s.half - glm::vec3(g.inset, 0.0f, g.inset);
    h = glm::max(h, glm::vec3(0.01f));
    const float lo = -s.half.y + std::min(g.skipBottom, s.half.y), hi = s.half.y;
    if (hi - lo > 0.02f) {
        std::vector<glm::vec3> corners;
        corners.reserve(8);
        for (const float x : { -h.x, h.x })
            for (const float y : { lo, hi })
                for (const float z : { -h.z, h.z }) corners.push_back(s.centre + s.rotation * glm::vec3(x, y, z));
        const RigidWorld::ShapeHit clash = world.castConvex(corners, up * 0.001f, [&](RigidWorld::BodyId id, RigidWorld::Motion) { return !ignored(ignore, id); });
        if (clash.hit && clash.when <= 0.0f) {
            out.ok = false;
            out.clash = clash.body;
            out.clashPoint = clash.point;
            out.why = "stands inside another body (body " + std::to_string(clash.body) + ", touching at " + where(clash.point) + ")";
            return out;
        }
        // A body wholly inside the box (a loose piece of a house it stands on) is no surface the cast meets: any body whose
        // middle is in the box (meshes are not listed; the cast above sees those).
        glm::vec3 boxLo(1e9f), boxHi(-1e9f);
        for (const glm::vec3& c : corners) boxLo = glm::min(boxLo, c), boxHi = glm::max(boxHi, c);
        std::vector<RigidWorld::BodyBox> near;
        world.bodiesInBox(boxLo, boxHi, near);
        const glm::quat back = glm::inverse(s.rotation);
        const glm::vec3 mid = s.centre + s.rotation * glm::vec3(0.0f, 0.5f * (lo + hi), 0.0f), size(h.x, 0.5f * (hi - lo), h.z);
        for (const RigidWorld::BodyBox& b : near) {
            if (ignored(ignore, b.id)) continue;
            const glm::vec3 local = back * (b.center - mid);
            if (glm::all(glm::lessThanEqual(glm::abs(local), size))) {
                out.ok = false;
                out.clash = b.id;
                out.clashPoint = b.center;
                out.why = "stands inside another body (body " + std::to_string(b.id) + ", its middle at " + where(b.center) + ")";
                return out;
            }
        }
    }
    // 4. the way ahead: a level ray at chest height along its facing, through its own bodies and moving ones (people,
    // carried things), must meet nothing before clearAhead past the front of its box.
    const glm::vec3 flat(s.facing.x, 0.0f, s.facing.z);
    if (g.clearAhead > 0.0f && glm::dot(flat, flat) > 1e-6f) {
        const glm::vec3 dir = glm::normalize(flat);
        const glm::vec3 from = s.centre + up * (0.3f * s.half.y);
        const float front = std::max(s.half.x, s.half.z);
        const RigidWorld::RayHit wall = world.raycast(from, dir, front + g.clearAhead, [&](RigidWorld::BodyId id, RigidWorld::Motion m) {
            return !ignored(ignore, id) && m != RigidWorld::Motion::Kinematic;
        });
        if (wall.hit) {
            char b[160];
            std::snprintf(b, sizeof(b), "faces a wall %.1f m ahead (body %u at %s): it would walk straight into it", std::max(0.0f, wall.distance - front),
                          static_cast<unsigned>(wall.body), where(wall.point).c_str());
            out.ok = false;
            out.clash = wall.body;
            out.clashPoint = wall.point;
            out.why = b;
        }
    }
    return out;
}

namespace spawnguard {

namespace {

std::mutex g_lock;
std::vector<std::string> g_failures;
bool g_exitArmed = false;
int g_checked = 0;

void exitWithFailure() {
    // After main returned and the game shut down: the run's exit code says the spawns were bad.
    std::fflush(stdout);
    std::_Exit(3);
}

} // namespace

bool enabled() {
    static const bool on = [] {
        if (const char* v = dev::env("KHY_SPAWN_GUARD"); v && *v) return v[0] != '0';
        return dev::proofRun();
    }();
    return on;
}

SpawnGuardSettings& settings() {
    static SpawnGuardSettings s = [] {
        SpawnGuardSettings g;
        // KHY_SPAWN_BOUNDS="x0,z0,x1,z1": the map's bounds, metres.
        if (const char* v = dev::env("KHY_SPAWN_BOUNDS"); v && *v) {
            float a = 0, b = 0, c = 0, d = 0;
            if (std::sscanf(v, "%f,%f,%f,%f", &a, &b, &c, &d) == 4) {
                g.haveBounds = true;
                g.boundsMin = glm::vec2(std::min(a, c), std::min(b, d));
                g.boundsMax = glm::vec2(std::max(a, c), std::max(b, d));
            }
        }
        return g;
    }();
    return s;
}

namespace {
SpawnCheck guardWith(const RigidWorld& world, const SpawnShape& shape, const SpawnGuardSettings& use, const std::vector<RigidWorld::BodyId>& ignore);
} // namespace

SpawnCheck guard(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore) {
    return guardWith(world, shape, settings(), ignore);
}

SpawnCheck guardRun(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore, float upTo) {
    return guardWith(world, shape, runSettings(settings(), upTo), ignore);
}

SpawnGuardSettings runSettings(const SpawnGuardSettings& base, float upTo) {
    SpawnGuardSettings use = base;
    use.clearAhead = upTo >= 0.0f ? std::min(use.runClear, upTo) : use.runClear;
    return use;
}

namespace {
SpawnCheck guardWith(const RigidWorld& world, const SpawnShape& shape, const SpawnGuardSettings& use, const std::vector<RigidWorld::BodyId>& ignore) {
    if (!enabled()) return {};
    SpawnCheck c = checkSpawn(world, shape, use, ignore);
    {
        std::lock_guard<std::mutex> hold(g_lock);
        ++g_checked;
    }
    if (c.ok) {
        log::get("SpawnGuard")->debug("spawn ok: {} '{}' at {}", shape.what, shape.name, where(shape.centre));
        return c;
    }
    const std::string line = shape.what + " '" + shape.name + "' at " + where(shape.centre - shape.rotation * glm::vec3(0.0f, shape.half.y, 0.0f)) + ": " + c.why;
    log::get("SpawnGuard")->error("bad spawn: {}", line);
    std::lock_guard<std::mutex> hold(g_lock);
    g_failures.push_back(line);
    if (!g_exitArmed) {
        g_exitArmed = true;
        std::atexit(exitWithFailure);
    }
    return c;
}
} // namespace

const std::vector<std::string>& failures() { return g_failures; }

int checked() { return g_checked; }

void reset() {
    std::lock_guard<std::mutex> hold(g_lock);
    g_failures.clear();
    g_checked = 0;
}

} // namespace spawnguard

} // namespace khy
