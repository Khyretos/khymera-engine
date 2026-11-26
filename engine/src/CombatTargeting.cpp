// Credit: see kke/CombatTargeting.h.
#include "kke/CombatTargeting.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace kke::targeting {

namespace {

glm::vec3 flat(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }

// The direction as a unit vector on the ground; zero when it has none.
glm::vec3 unit(const glm::vec3& v) {
    const glm::vec3 f = flat(v);
    const float len = glm::length(f);
    return len > 1e-4f ? f / len : glm::vec3(0.0f);
}

float angleBetween(const glm::vec3& a, const glm::vec3& b) { return std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f)); }

float yawOf(const glm::vec3& dir) { return glm::degrees(std::atan2(dir.x, dir.z)); }

} // namespace

CombatantId pick(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& aim, const std::vector<Candidate>& enemies, CombatantId current,
                 const Config& config, float* chosenScore) {
    const glm::vec3 point = unit(aim);
    const glm::vec3 fwd = unit(facing);
    const bool pointed = glm::length(point) > 0.0f;
    const float cone = glm::radians(std::max(config.coneDegrees, 1.0f));
    CombatantId best = 0;
    float bestScore = -1e9f;
    for (const Candidate& e : enemies) {
        if (e.id == 0) continue;
        const glm::vec3 to = flat(e.feet - self);
        const float dist = glm::length(to);
        const glm::vec3 dir = dist > 1e-4f ? to / dist : fwd;
        // The way that counts: the stick's, else where the fighter faces.
        const glm::vec3 way = pointed ? point : fwd;
        const float angle = glm::length(way) > 0.0f ? angleBetween(way, dir) : 0.0f;
        if (pointed && angle > cone) continue; // not that way
        float score = config.angleWeight * (1.0f - angle / glm::pi<float>());
        score += config.distanceWeight * (1.0f - std::min(dist / std::max(config.maxLockRange, 1.0f), 1.0f));
        score += config.threatWeight * glm::clamp(e.threat, 0.0f, 1.0f);
        if (e.id == current) score += config.stickiness;
        if (score > bestScore || (score == bestScore && e.id < best)) {
            bestScore = score;
            best = e.id;
        }
    }
    if (chosenScore) *chosenScore = best ? bestScore : 0.0f;
    return best;
}

bool Lock::toggle(const glm::vec3& self, const glm::vec3& facing, const std::vector<Candidate>& enemies, const Config& config) {
    if (hard) {
        hard = false;
        return false;
    }
    // Locking on picks what is in front, whatever the stick says: the nearest wins among those within range.
    Config near = config;
    near.coneDegrees = 180.0f;
    std::vector<Candidate> inRange;
    for (const Candidate& e : enemies)
        if (glm::length(flat(e.feet - self)) <= config.maxLockRange) inRange.push_back(e);
    const CombatantId id = pick(self, facing, glm::vec3(0.0f), inRange, target, near);
    if (!id) return false;
    target = id;
    hard = true;
    return true;
}

bool Lock::update(const glm::vec3& self, const std::vector<Candidate>& enemies, const Config& config) {
    if (!hard) return false;
    for (const Candidate& e : enemies)
        if (e.id == target) {
            if (glm::length(flat(e.feet - self)) <= config.maxLockRange) return true;
            break;
        }
    hard = false;
    target = 0;
    return false;
}

CombatantId Lock::flick(const glm::vec3& aim, const std::vector<Candidate>& enemies, const Config& config) {
    if (!hard) return target;
    const glm::vec3 point = unit(aim);
    if (glm::length(point) == 0.0f) return target;
    glm::vec3 from(0.0f);
    bool found = false;
    for (const Candidate& e : enemies)
        if (e.id == target) {
            from = e.feet;
            found = true;
        }
    if (!found) return target;
    const float cone = glm::radians(std::max(config.coneDegrees, 1.0f));
    CombatantId best = 0;
    float bestScore = -1e9f;
    for (const Candidate& e : enemies) {
        if (e.id == target || e.id == 0) continue;
        const glm::vec3 to = flat(e.feet - from);
        const float dist = glm::length(to);
        if (dist < 1e-4f) continue;
        const float angle = angleBetween(point, to / dist);
        if (angle > cone) continue;
        const float score = config.angleWeight * (1.0f - angle / glm::pi<float>()) + config.distanceWeight * (1.0f - std::min(dist / std::max(config.maxLockRange, 1.0f), 1.0f));
        if (score > bestScore) {
            bestScore = score;
            best = e.id;
        }
    }
    if (best) target = best;
    return target;
}

Approach approach(const glm::vec3& self, const glm::vec3& facing, const glm::vec3& target, float dt, const Config& config) {
    Approach a;
    const glm::vec3 to = flat(target - self);
    a.distance = glm::length(to);
    const glm::vec3 dir = a.distance > 1e-4f ? to / a.distance : unit(facing);
    const glm::vec3 fwd = unit(facing);
    // Turn: no faster than the body does.
    const float want = glm::length(dir) > 0.0f ? yawOf(dir) : 0.0f;
    const float have = glm::length(fwd) > 0.0f ? yawOf(fwd) : want;
    float delta = std::fmod(want - have + 540.0f, 360.0f) - 180.0f; // -180..180
    const float maxTurn = std::max(config.turnRate, 1.0f) * std::max(dt, 0.0f);
    delta = glm::clamp(delta, -maxTurn, maxTurn);
    a.yawDegrees = have + delta;
    a.reaches = a.distance <= config.reach;
    a.arrived = a.distance <= config.stopDistance;
    if (a.reaches && !a.arrived && dt > 1e-5f) {
        // Step: the gap to close, at most the body's speed (and not more than the gap in one step, so it never overshoots).
        const float gap = a.distance - config.stopDistance;
        const float speed = std::min(config.stepSpeed, gap / dt);
        a.velocity = dir * speed;
    }
    return a;
}

} // namespace kke::targeting
