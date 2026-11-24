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
// across it pointing to the top hand's side and up (D-51, Kees 18:46/18:49: you swing from the side of the
// hand that is on top, the most comfortable one, with the hips wound up as far as they go; the right hand
// on top: the head comes round from behind the right shoulder, the right side of the body, to the target
// in front, the hands to its left), the hands on the handle's other end. Wind-up and follow-through are
// that same pose turned about one axis (the handle x the face) through the chest: back 105 degrees (the
// head behind the top hand's shoulder, raised) and on 65 degrees past. Turning it rigidly keeps the face leading the head the whole way round (the face is
// always the way the head moves), and the head's path is one smooth arc, never a straight cut through
// the body. The hands go round only as far as the shoulders turn (D-51): the wrists and the handle do the rest.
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
    // Carried: slanted across the chest, the head up past the top hand's shoulder, the top (right) hand at
    // the chest's right, the other a hand's width lower and nearer the middle (both within an easy reach of
    // their shoulders: D-51's pose check found the old carry's lower hand 8 cm past the left arm's length).
    Key carry{ { 0.15f, 1.28f, 0.3f }, glm::normalize(glm::vec3(0.55f, 0.75f, 0.2f)), { 0.0f, 0.0f, 1.0f }, 0.0f };
    // Where the top hand goes, in the chest's own frame (x right, about the spine; turned with the shoulders):
    // wound up close in front of the top hand's shoulder (a batter's hands at the back shoulder), followed
    // through low in front of the other side. Mirrored for a left hand on top.
    glm::vec3 windupGrip{ 0.0f, 1.38f, 0.28f };
    glm::vec3 followGrip{ -0.1f, 1.18f, 0.33f };
    float stanceReach = 0.3f;  // m the hands are in front of the chest at the hit (the stance steps so)
    // Which hand is on top (nearer the head): +1 right, -1 left (D-51). The whole swing mirrors.
    float side = 1.0f;
    void setSide(float s) {
        s = s < 0.0f ? -1.0f : 1.0f;
        if (s == side) return;
        side = s;
        carry.grip.x = -carry.grip.x;
        carry.handle.x = -carry.handle.x;
        windupGrip.x = -windupGrip.x;
        followGrip.x = -followGrip.x;
    }

    float windupDegrees = 105.0f;  // contact -> wound up, about the swing axis
    float followDegrees = 65.0f;   // contact -> followed through (a swing through the air)
    // D-51: an aimed swing at something solid stops there: the head does not go on through the wall (the pose check
    // and the PC frames had it 65 degrees past the surface), it bounces back this far and returns to the carry.
    bool solid = false;
    float recoilDegrees = 12.0f;
    float windupTilt = 1.2f;       // the handle tilts up this much (of up) in the wind-up
    float windupTwist = 55.0f;     // shoulders turned to the top hand's side when wound up (the hips lead: as far as they go)
    float followTwist = -45.0f;    // and to the other side after
    float throughSeconds = 0.16f;  // contact -> followed through
    float maxHandReach = 0.55f;    // m from the chest the hands can be (arms out)
    glm::vec3 chest{ 0.05f, 1.3f, 0.05f };

    float t = -1.0f;      // seconds into the swing, -1 = none
    float seconds = 1.2f; // the whole swing, back to carried
    float hitAt = 0.6f;   // when the head meets the target
    Key contact = carry;
    glm::vec3 axis{ 0.0f, 1.0f, 0.0f };
    bool reached = true;  // false: the target was further than the arms and handle reach (the head stops short)

    bool active() const { return t >= 0.0f; }

    // The contact pose for a target (body space) hit with the face looking `face`; `length` is grip -> head centre.
    float contactTilt = 0.05f;     // the handle at the hit: left and this much up (a diagonal chop, the head above the hands)
    // The handle's way at the hit for a face looking `face` (body space): across it, to the left, tilted up by contactTilt.
    glm::vec3 handleFor(glm::vec3 face) const {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        glm::vec3 flat(face.x, 0.0f, face.z);
        if (glm::dot(flat, flat) < 0.04f) flat = { 0.0f, 0.0f, 1.0f }; // hitting the floor: the swing still goes right to left
        flat = glm::normalize(flat);
        // To the top hand's side of the face (x is right), and up.
        glm::vec3 h = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), flat) * side + glm::vec3(0.0f, contactTilt, 0.0f));
        h = h - face * glm::dot(h, face);
        return glm::dot(h, h) > 1e-6f ? glm::normalize(h) : glm::vec3(side, 0.0f, 0.0f);
    }
    // `faceOffset`: how far the striking face is ahead of the handle's axis (half the head), so the face, not
    // the handle's line, meets the target.
    void aim(const glm::vec3& target, glm::vec3 face, float length, float faceOffset = 0.0f) {
        if (glm::dot(face, face) < 1e-8f) face = { 0.0f, 0.0f, 1.0f };
        face = glm::normalize(face);
        const glm::vec3 h = handleFor(face);
        glm::vec3 grip = target - h * length - face * faceOffset;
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
        Key k;
        k.handle = glm::normalize(q * contact.handle);
        k.face = glm::normalize(q * contact.face);
        // D-51: the hands in the chest's frame (turned with the shoulders), from where they are at the hit
        // to the wind-up's or the follow-through's place: the arms never go round further than the chest
        // turns (the pose check found them reaching across it past their range), and they come in close
        // to the shoulder in the wind-up. The tool's own turn (the head's arc) is the wrists' and the handle's.
        auto inChest = [](const glm::vec3& p, float twist) { return glm::angleAxis(glm::radians(-twist), glm::vec3(0.0f, 1.0f, 0.0f)) * p; };
        const glm::vec3 atHit = inChest(contact.grip, contact.twist);
        glm::vec3 g = atHit;
        if (deg < 0.0f) { // the wind-up: the handle tilted up, the face still leading
            const float s = std::min(1.0f, -deg / windupDegrees);
            g = glm::mix(atHit, windupGrip, s);
            k.handle = glm::normalize(k.handle + glm::vec3(0.0f, windupTilt * s, 0.0f));
            k.face = glm::normalize(k.face - k.handle * glm::dot(k.face, k.handle));
            k.twist = contact.twist + (windupTwist * side - contact.twist) * s;
        } else {
            const float s = std::min(1.0f, deg / followDegrees);
            g = glm::mix(atHit, followGrip, s);
            k.twist = contact.twist + (followTwist * side - contact.twist) * s;
        }
        k.grip = glm::angleAxis(glm::radians(k.twist), glm::vec3(0.0f, 1.0f, 0.0f)) * g; // + twist = right (z toward +x)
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
        if (solid) { // D-51: a wall stops the head: it bounces back off it a little, then the tool comes back to the carry
            if (at < through) {
                const float x = (at - hitAt) / (through - hitAt);
                return around(-recoilDegrees * std::sin(x * 1.5707963f));
            }
            return mix(around(-recoilDegrees), carry, smooth((at - through) / std::max(0.05f, seconds - through)));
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
