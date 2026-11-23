#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace starter {

// A long tool held in two hands (a sledgehammer), carried and swung (docs/DECISIONS.md D-43, D-46).
//
// Kees 2026-11-23: hold it with both hands, "at the base and a little bit higher"; "you swing from
// the hips, the first thing that moves when you hit with force is your hips"; "you always swing toward
// where you're looking": the blunt face meets the point the crosshair is on, facing it.
//
// So the tool is posed and the arms follow with IK. A pose (Key) is in the body's own space (x right,
// y up, z forward, metres from the feet): where the upper hand's grip is, which way the handle points
// (grip toward the head) and which way the striking face looks.
//
// The swing is aimed: start() gets the target point and the way the face must look there (into the
// surface). The contact pose follows from that: the head on the target, the face into it, the handle
// across it pointing to the player's left and up (a right-handed diagonal chop), the hands on the handle's other
// end. Wind-up and follow-through are that same pose turned about one axis (the handle x the face)
// through the chest: back 125 degrees (the head behind the right shoulder, a little raised) and on
// 65 degrees past. Turning it rigidly keeps the face leading the head the whole way round (the face is
// always the way the head moves), and the head's path is one smooth arc, never a straight cut through
// the body. The hands turn on a smaller circle (0.6 of the angle): the wrists cock in the wind-up.
//
// The body turns with it, hips first: twist(lead) is how far the shoulders are turned at t + lead,
// so the pelvis can be posed a few hundredths of a second ahead of the chest (the proximal-to-distal
// sequence: pelvis peaks before the trunk, about 33 ms in elite pitching, Leenen et al. 2022).
struct TwoHandSwing {
    struct Key {
        glm::vec3 grip;   // the upper hand's grip, body space
        glm::vec3 handle; // grip -> head, unit
        glm::vec3 face;   // the way the striking face looks, unit, across the handle
        float twist;      // degrees the shoulders turn, + right
    };
    // Carried: slanted up in front of the right shoulder, the right (upper) hand at the belly's right,
    // the left at the end of the handle below it, the face looking ahead.
    Key carry{ { 0.15f, 1.15f, 0.35f }, glm::normalize(glm::vec3(0.4f, 0.85f, 0.25f)), { 0.0f, 0.0f, 1.0f }, 0.0f };

    float windupDegrees = 125.0f;  // contact -> wound up, about the swing axis
    float followDegrees = 65.0f;   // contact -> followed through
    float handsShare = 0.6f;       // the hands' circle turns this much of the head's angle
    float windupLift = 0.12f;      // m the hands rise in the wind-up
    float windupTilt = 0.5f;       // the handle tilts up this much (of up) in the wind-up
    float windupTwist = 40.0f;     // shoulders turned right when wound up
    float followTwist = -45.0f;    // and left after
    float throughSeconds = 0.16f;  // contact -> followed through
    float maxHandReach = 0.62f;    // m from the chest the hands can be (arms out)
    glm::vec3 chest{ 0.05f, 1.3f, 0.05f };

    float t = -1.0f;      // seconds into the swing, -1 = none
    float seconds = 1.2f; // the whole swing, back to carried
    float hitAt = 0.6f;   // when the head meets the target
    Key contact = carry;
    glm::vec3 axis{ 0.0f, 1.0f, 0.0f };
    bool reached = true;  // false: the target was further than the arms and handle reach (the head stops short)

    bool active() const { return t >= 0.0f; }

    // The contact pose for a target (body space) hit with the face looking `face`; `length` is grip -> head centre.
    float contactTilt = 0.2f;      // the handle at the hit: left and this much up (a diagonal chop, the head above the hands)
    // The handle's way at the hit for a face looking `face` (body space): across it, to the left, tilted up by contactTilt.
    glm::vec3 handleFor(glm::vec3 face) const {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        glm::vec3 flat(face.x, 0.0f, face.z);
        if (glm::dot(flat, flat) < 0.04f) flat = { 0.0f, 0.0f, 1.0f }; // hitting the floor: the swing still goes right to left
        flat = glm::normalize(flat);
        glm::vec3 h = glm::normalize(glm::cross(flat, glm::vec3(0.0f, 1.0f, 0.0f)) + glm::vec3(0.0f, contactTilt, 0.0f)); // left of the face (x is right), up
        h = h - face * glm::dot(h, face);
        return glm::dot(h, h) > 1e-6f ? glm::normalize(h) : glm::vec3(-1.0f, 0.0f, 0.0f);
    }
    void aim(const glm::vec3& target, glm::vec3 face, float length) {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        const glm::vec3 h = handleFor(face);
        glm::vec3 grip = target - h * length;
        reached = true;
        const glm::vec3 out = grip - chest;
        if (const float d = glm::length(out); d > maxHandReach) { // the arms can't reach: the whole tool comes in, short of the target
            grip = chest + out * (maxHandReach / d);
            reached = false;
        }
        const float twist = glm::degrees(std::atan2(grip.x, std::max(0.1f, grip.z))) * 0.6f;
        contact = { grip, h, face, twist };
        axis = glm::normalize(glm::cross(h, face)); // turning +angle about it takes the handle toward the face
    }
    void start(float swingSeconds, float hitSeconds) {
        hitAt = std::max(0.15f, hitSeconds);
        seconds = std::max(swingSeconds, hitAt + throughSeconds + 0.25f);
        t = 0.0f;
    }
    void advance(float dt) {
        if (t < 0.0f) return;
        t += dt;
        if (t >= seconds) t = -1.0f;
    }

    // The contact pose turned `deg` about the swing axis (- = back into the wind-up).
    Key around(float deg) const {
        const glm::quat q = glm::angleAxis(glm::radians(deg), axis);
        const glm::quat qh = glm::angleAxis(glm::radians(deg * handsShare), axis);
        Key k;
        k.handle = glm::normalize(q * contact.handle);
        k.face = glm::normalize(q * contact.face);
        k.grip = chest + qh * (contact.grip - chest);
        if (deg < 0.0f) { // the wind-up: up a little, the handle tilted up, the face still leading
            const float s = std::min(1.0f, -deg / windupDegrees);
            k.grip.y += windupLift * s;
            k.handle = glm::normalize(k.handle + glm::vec3(0.0f, windupTilt * s, 0.0f));
            k.face = glm::normalize(k.face - k.handle * glm::dot(k.face, k.handle));
            k.twist = contact.twist + (windupTwist - contact.twist) * s;
        } else {
            const float s = std::min(1.0f, deg / followDegrees);
            k.grip.y -= 0.1f * s;
            k.twist = contact.twist + (followTwist - contact.twist) * s;
        }
        return k;
    }

    static float smooth(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }
    // Between two poses: the tool's turn slerped (never through a flip), the grip and twist lerped.
    static Key mix(const Key& a, const Key& b, float s) {
        auto rot = [](const Key& k) {
            const glm::vec3 f = glm::normalize(k.face - k.handle * glm::dot(k.face, k.handle));
            return glm::quat_cast(glm::mat3(k.handle, f, glm::cross(k.handle, f)));
        };
        const glm::mat3 m = glm::mat3_cast(glm::slerp(rot(a), rot(b), s));
        return { a.grip + (b.grip - a.grip) * s, m[0], m[1], a.twist + (b.twist - a.twist) * s };
    }

    // The pose at time `at` (seconds into the swing; < 0 or past the end = carried).
    Key at(float at) const {
        if (t < 0.0f || at < 0.0f || at >= seconds) return carry;
        const float wind = hitAt * 0.55f;
        const float through = hitAt + throughSeconds;
        if (at < wind) return mix(carry, around(-windupDegrees), smooth(at / wind));
        if (at < hitAt) { // speeding up into the hit
            const float x = (at - wind) / (hitAt - wind);
            return around(-windupDegrees * (1.0f - x * x));
        }
        if (at < through) { // slowing down after it
            const float x = (at - hitAt) / (through - hitAt);
            return around(followDegrees * (1.0f - (1.0f - x) * (1.0f - x)));
        }
        return mix(around(followDegrees), carry, smooth((at - through) / std::max(0.05f, seconds - through)));
    }
    Key now() const { return at(t); }
    // The shoulders' turn `lead` seconds ahead (the hips lead the chest, the chest the arms).
    float twistAhead(float lead) const { return t < 0.0f ? carry.twist : at(std::min(t + lead, seconds - 1e-3f)).twist; }
};

} // namespace starter
