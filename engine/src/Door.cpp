// Doors you open on purpose (task 210): khy/Door.h.

#include "khy/Door.h"

#include <algorithm>
#include <cmath>

namespace khy::door {

const char* toString(Lock l) {
    switch (l) {
    case Lock::None: return "none";
    case Lock::Key: return "key";
    case Lock::Rusty: return "rusty";
    case Lock::Barred: return "barred";
    }
    return "none";
}

bool parseLock(const std::string& name, Lock& out) {
    for (Lock l : { Lock::None, Lock::Key, Lock::Rusty, Lock::Barred })
        if (name == toString(l)) {
            out = l;
            return true;
        }
    return false;
}

const char* lockedText() { return "Locked. We need a key."; }
const char* rustyText() { return "Rusty door. Maybe we can force it."; }
const char* barredText() { return "Barred from the other side."; }
const char* unlockText() { return "The key fits."; }

namespace {

glm::vec3 pushDir(const Door& d) {
    const float r = glm::radians(d.yaw);
    return { std::sin(r), 0.0f, std::cos(r) };
}

// Along the closed door, hinge to handle.
glm::vec3 alongDir(const Door& d) {
    const float r = glm::radians(d.yaw);
    return { std::cos(r), 0.0f, -std::sin(r) };
}

glm::vec3 leaf(const Door& d) {
    const float a = glm::radians(d.angle);
    return alongDir(d) * std::cos(a) + pushDir(d) * std::sin(a);
}

float flat(const glm::vec3& v) { return glm::length(glm::vec2(v.x, v.z)); }

} // namespace

glm::vec3 handleAt(const Door& d) { return d.hinge + leaf(d) * (d.width * 0.88f) + glm::vec3(0.0f, d.handle, 0.0f); }
glm::vec3 middleAt(const Door& d) { return d.hinge + leaf(d) * (d.width * 0.5f) + glm::vec3(0.0f, d.handle, 0.0f); }

bool onPushSide(const Door& d, const glm::vec3& p) {
    // The middle of the closed door, so a player at the hinge's end still counts on its side.
    const glm::vec3 mid = d.hinge + alongDir(d) * (d.width * 0.5f);
    return glm::dot(p - mid, pushDir(d)) < 0.0f;
}

Feedback step(Door& d, const Input& in, float dt, const Settings& s) {
    Feedback f;
    d.said += dt;
    f.pushSide = onPushSide(d, in.player);
    // The handle on the player's side of the leaf (a few centimetres off its face).
    const glm::vec3 h = handleAt(d);
    const glm::vec3 face = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), leaf(d)));
    glm::vec3 side = face * (glm::dot(in.player - h, face) >= 0.0f ? 0.06f : -0.06f);
    f.hand = h + side;
    // In reach of the handle, or (walking with a door you push or pull) of the leaf's middle.
    const float toHandle = std::min(flat(in.player - h), flat(in.player - middleAt(d)) - d.width * 0.1f);
    f.reach = in.hold && toHandle <= s.reach;
    // A key it fits opens the lock at the first try.
    if (d.lock == Lock::Key && !d.unlocked && f.reach && std::find(in.keys.begin(), in.keys.end(), d.level) != in.keys.end()) {
        d.unlocked = true;
        f.unlockedNow = true;
        f.say = unlockText();
        d.said = 0.0f;
        f.noise = 55.0f; // the lock clicks
    }
    const bool stuck = (d.lock == Lock::Key && !d.unlocked) || (d.lock == Lock::Rusty && !d.broken) || (d.lock == Lock::Barred && !in.fromOtherSide);
    // Bash: running into it from the push side, a plain or rusty door bursts open.
    const float speed = flat(in.velocity);
    if (!d.broken && (d.lock == Lock::None || d.lock == Lock::Rusty || (d.lock == Lock::Key && d.unlocked)) && f.pushSide && d.angle < s.passableAngle && speed >= s.bashSpeed) {
        const glm::vec3 mid = d.hinge + alongDir(d) * (d.width * 0.5f);
        const glm::vec3 toward = glm::normalize(glm::vec3(in.velocity.x, 0.0f, in.velocity.z));
        if (flat(in.player - mid) <= s.bashReach + d.width * 0.25f && glm::dot(toward, pushDir(d)) > 0.6f) {
            d.broken = d.lock == Lock::Rusty;
            d.angle = d.maxAngle;
            d.speed = 0.0f;
            f.bashed = true;
            f.noise = d.lock == Lock::Rusty ? 105.0f : 95.0f;
            f.passable = true;
            return f;
        }
    }
    float want = 0.0f;
    if (f.reach && std::abs(in.stick) > 0.15f) want = (f.pushSide ? in.stick : -in.stick);
    if (stuck) {
        if (f.reach && std::abs(in.stick) > 0.15f) {
            // It won't move: it rattles in its frame and, after a moment, the bubble says why.
            d.trying += dt;
            f.budge = true;
            d.angle = 1.2f * std::sin(d.trying * 38.0f) * (d.lock == Lock::Rusty ? 1.6f : 1.0f);
            if (std::fmod(d.trying, 0.35f) < dt) f.noise = d.lock == Lock::Rusty ? 62.0f : 50.0f;
            if (d.trying >= s.sayAfter && d.said >= s.sayAgain) {
                f.say = d.lock == Lock::Key ? lockedText() : (d.lock == Lock::Rusty ? rustyText() : barredText());
                d.said = 0.0f;
            }
        } else {
            d.trying = 0.0f;
            d.angle = 0.0f;
        }
        f.passable = false;
        return f;
    }
    d.trying = 0.0f;
    // Free: it follows the stick at its swing speed (the wrong way: it sits against its frame).
    const float target = want * s.swing;
    d.speed += (target - d.speed) * std::min(1.0f, dt * 10.0f);
    const float before = d.angle;
    d.angle = std::clamp(d.angle + d.speed * dt, 0.0f, d.maxAngle);
    if (d.angle == 0.0f || d.angle == d.maxAngle) d.speed = 0.0f;
    if (std::abs(d.angle - before) > 0.5f && std::fmod(d.angle, 25.0f) < std::abs(d.angle - before)) f.noise = 40.0f; // a creak
    f.passable = d.angle >= s.passableAngle;
    return f;
}

} // namespace khy::door
