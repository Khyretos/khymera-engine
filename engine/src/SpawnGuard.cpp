// The spawn guard: see khy/SpawnGuard.h.

#include "khy/SpawnGuard.h"

#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Text.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace khy {

namespace {

std::string where(const glm::vec3& p) {
    char b[96];
    std::snprintf(b, sizeof(b), "(%.2f, %.2f, %.2f)", double(p.x), double(p.y), double(p.z));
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
        out.why = "outside the map (x " + khy::floatText(double(g.boundsMin.x)) + ".." + khy::floatText(double(g.boundsMax.x)) + ", z " + khy::floatText(double(g.boundsMin.y)) +
                  ".." + khy::floatText(double(g.boundsMax.y)) + ")";
        return out;
    }
    // 1. ground: straight down from a little over its bottom (it may stand sunk a few cm), through its own bodies.
    const float lift = 0.3f;
    const RigidWorld::RayHit ground = world.raycast(bottom + glm::vec3(0.0f, lift, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), g.groundReach + lift,
                                                    [&](RigidWorld::BodyId id, RigidWorld::Motion) { return !ignored(ignore, id); });
    if (!ground.hit) {
        char b[96];
        std::snprintf(b, sizeof(b), "no ground under it within %.1f m (it would fall)", double(g.groundReach));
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
        corners.reserve(16);
        if (s.round) { // eight sides round its middle, their corners on its radius less the inset (SpawnShape::round)
            for (int k = 0; k < 8; ++k) {
                const float a = glm::quarter_pi<float>() * (float(k) + 0.5f);
                for (const float y : { lo, hi }) corners.push_back(s.centre + s.rotation * glm::vec3(h.x * std::cos(a), y, h.x * std::sin(a)));
            }
        } else {
            for (const float x : { -h.x, h.x })
                for (const float y : { lo, hi })
                    for (const float z : { -h.z, h.z }) corners.push_back(s.centre + s.rotation * glm::vec3(x, y, z));
        }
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
        for (const glm::vec3& c : corners) { boxLo = glm::min(boxLo, c); boxHi = glm::max(boxHi, c); }
        std::vector<RigidWorld::BodyBox> near;
        world.bodiesInBox(boxLo, boxHi, near);
        const glm::quat back = glm::inverse(s.rotation);
        const glm::vec3 mid = s.centre + s.rotation * glm::vec3(0.0f, 0.5f * (lo + hi), 0.0f), size(h.x, 0.5f * (hi - lo), h.z);
        for (const RigidWorld::BodyBox& b : near) {
            if (ignored(ignore, b.id)) continue;
            const glm::vec3 local = back * (b.center - mid);
            const bool inside = s.round ? std::abs(local.y) <= size.y && local.x * local.x + local.z * local.z <= h.x * h.x
                                        : glm::all(glm::lessThanEqual(glm::abs(local), size));
            if (inside) {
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
        const auto through = [&](RigidWorld::BodyId id, RigidWorld::Motion m) { return !ignored(ignore, id) && m != RigidWorld::Motion::Kinematic; };
        // G172 (walk_demo's stairs proof, 15ad44dee: 734 "faces a wall" on every run up the stone stairs): a flight ahead is
        // not a wall. Where the ray meets a face whose top is at most stepUp over the ground just before it (a riser, a kerb,
        // a ramp), it goes on from that much higher, so a wall at the head of the flight is still met.
        glm::vec3 at = from;
        float left = front + g.clearAhead, gone = 0.0f;
        for (int k = 0; k < 64 && left > 0.0f; ++k) {
            const RigidWorld::RayHit wall = world.raycast(at, dir, left, through);
            if (!wall.hit) break;
            float rise = -1.0f;
            if (g.stepUp > 0.0f) {
                const RigidWorld::RayHit before = world.raycast(wall.point - dir * 0.03f, -up, 3.0f, through);
                // (the face's top is at or over where the ray met it: looked for only between there and stepUp over it, so a
                // tall wall, which this probe starts inside, is never read as a step by the floor under it)
                const glm::vec3 over = wall.point + dir * 0.03f + up * (g.stepUp + 0.05f);
                const RigidWorld::RayHit top = world.raycast(over, -up, g.stepUp + 0.06f, through);
                if (before.hit && top.hit && top.distance > 1e-3f) rise = (over.y - top.distance) - (wall.point.y - before.distance);
            }
            if (rise >= -0.01f && rise <= g.stepUp) { // a step up: on over it
                const float on = wall.distance + 0.03f;
                at += dir * on + up * std::max(0.0f, rise);
                left -= on;
                gone += on;
                continue;
            }
            char b[160];
            std::snprintf(b, sizeof(b), "faces a wall %.1f m ahead (body %u at %s): it would walk straight into it", double(std::max(0.0f, gone + wall.distance - front)),
                          static_cast<unsigned>(wall.body), where(wall.point).c_str());
            out.ok = false;
            out.clash = wall.body;
            out.clashPoint = wall.point;
            out.why = b;
            break;
        }
    }
    return out;
}

std::string checkFall(const RigidWorld& world, const glm::vec3& at, const SpawnGuardSettings& g) {
    if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return "its position is not a number (the physics blew up)";
    if (at.y < g.fallDeep) {
        char b[96];
        std::snprintf(b, sizeof(b), "below %.0f m", double(g.fallDeep));
        return b;
    }
    if (at.y >= g.fallFloor) return {};
    // Under the floor: fine only with static ground under it (a quarry, a basement, a level built low).
    const RigidWorld::RayHit hit = world.raycast(at, glm::vec3(0.0f, -1.0f, 0.0f), g.fallGroundReach,
                                                 [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; });
    if (hit.hit) return {};
    char b[128];
    std::snprintf(b, sizeof(b), "below y %.1f with no ground under it within %.0f m (fell out of the level)", double(g.fallFloor), double(g.fallGroundReach));
    return b;
}

namespace spawnguard {

namespace {

std::mutex g_lock;
std::vector<std::string> g_failures;
bool g_exitArmed = false;
int g_checked = 0;

[[noreturn]] void exitWithFailure() {
    // After main returned and the game shut down: the run's exit code says the spawns were bad.
    std::fflush(stdout);
    std::_Exit(3);
}

// Counts a failure and arms the exit code (caller holds g_lock).
void failLocked(const std::string& line) {
    g_failures.push_back(line);
    if (!g_exitArmed) {
        g_exitArmed = true;
        std::atexit(exitWithFailure);
    }
}

struct Watched {
    int id = 0;
    std::string what, name;
    WhereNow where;
    bool allowed = false;
};
std::vector<Watched> g_watched;
int g_nextWatch = 1;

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
    failLocked(line);
    return c;
}
} // namespace

const std::vector<std::string>& failures() { return g_failures; }

int checked() { return g_checked; }

void reset() {
    std::lock_guard<std::mutex> hold(g_lock);
    g_failures.clear();
    g_checked = 0;
    g_watched.clear();
}

bool fallGuardOn() {
    static const bool on = [] {
        if (const char* v = dev::env("KHY_FALL_GUARD"); v && *v && v[0] == '0') return false;
        return enabled();
    }();
    return on;
}

int watchFall(const std::string& what, const std::string& name, WhereNow where) {
    if (!fallGuardOn() || !where) return 0;
    std::lock_guard<std::mutex> hold(g_lock);
    Watched w;
    w.id = g_nextWatch++;
    w.what = what;
    w.name = name;
    w.where = std::move(where);
    g_watched.push_back(std::move(w));
    return g_watched.back().id;
}

void forgetFall(int id) {
    std::lock_guard<std::mutex> hold(g_lock);
    g_watched.erase(std::remove_if(g_watched.begin(), g_watched.end(), [id](const Watched& w) { return w.id == id; }), g_watched.end());
}

void allowFall(int id, bool allowed) {
    std::lock_guard<std::mutex> hold(g_lock);
    for (Watched& w : g_watched)
        if (w.id == id) w.allowed = allowed;
}

void checkFalls(const RigidWorld& world, uint64_t step, float stepSeconds) {
    if (!fallGuardOn() || step % 6 != 0) return; // ten looks a second at 60 Hz: a fall of 5 m takes a second
    static const SpawnGuardSettings use = [] {
        SpawnGuardSettings g = settings();
        if (const char* v = dev::env("KHY_FALL_FLOOR"); v && *v) g.fallFloor = static_cast<float>(std::atof(v)); // a level built lower
        return g;
    }();
    std::lock_guard<std::mutex> hold(g_lock);
    for (size_t i = 0; i < g_watched.size();) {
        Watched& w = g_watched[i];
        const std::optional<glm::vec3> at = w.where(world);
        if (!at) { // gone (removed): nothing more to watch
            g_watched.erase(g_watched.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        const std::string why = w.allowed ? std::string() : checkFall(world, *at, use);
        if (why.empty()) {
            ++i;
            continue;
        }
        char t[64];
        std::snprintf(t, sizeof(t), " at physics step %llu (%.2f s)", static_cast<unsigned long long>(step), static_cast<double>(step) * double(stepSeconds));
        const std::string line = w.what + " '" + w.name + "' at " + where(*at) + t + ": " + why;
        log::get("SpawnGuard")->error("fell: {}", line);
        failLocked(line);
        g_watched.erase(g_watched.begin() + static_cast<std::ptrdiff_t>(i)); // said once
    }
}

} // namespace spawnguard

} // namespace khy
