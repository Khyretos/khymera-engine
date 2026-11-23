#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace starter {

// A long tool held in two hands (a sledgehammer), carried and swung (docs/DECISIONS.md D-43).
//
// Kees 2026-11-23: "a sledgehammer, you hold it with both arms, at the base and a little
// bit higher"; "a swing, the hips go towards one side"; "you mostly put it horizontal with the
// face, the hitting part, facing the direction you're going to swing".
//
// So the tool is posed, not the arms: each key says, in the body's own space (x right, y up,
// z forward, metres from the feet), where the upper hand's grip is, which way the handle points
// (grip toward the head) and which way the head travels (the face looks that way), and how far
// the shoulders turn (degrees, + to the right). The arms follow with IK: the upper (right) hand
// on its grip, the lower (left) hand at the end of the handle. A right-handed swing: the head
// goes back and up past the right shoulder (the shoulders turn right), comes round level at
// chest height into the target in front (they turn back), and carries on past it to the left.
struct TwoHandSwing {
    struct Key {
        glm::vec3 grip;   // the upper hand's grip, body space
        glm::vec3 handle; // grip -> head
        glm::vec3 travel; // the way the head moves (its face looks that way)
        float twist;      // degrees the shoulders (and a little the hips) turn, + right
    };
    // Carried: slanted up in front of the right shoulder, the right (upper) hand at the belly's
    // right, the left at the end of the handle below it, the head up by the right shoulder.
    Key carry{ { 0.15f, 1.15f, 0.35f }, { 0.4f, 0.85f, 0.25f }, { 0.0f, 0.0f, 1.0f }, 0.0f };
    // Wound up: the head out behind the right shoulder, level-ish.
    Key windup{ { 0.3f, 1.25f, -0.02f }, { 0.7f, 0.35f, -0.6f }, { 0.0f, 0.0f, 1.0f }, 45.0f };
    // The hit: the head level in front at chest height, a little right of the middle
    // (it comes from the right), moving left and into the target.
    Key contact{ { -0.25f, 1.1f, 0.35f }, { 0.6f, 0.0f, 0.8f }, { -0.8f, 0.0f, 0.6f }, -5.0f };
    // Followed through: the head past the target to the left, dropping.
    Key follow{ { -0.3f, 1.0f, 0.2f }, { -0.8f, -0.15f, 0.5f }, { -0.5f, 0.0f, -0.8f }, -40.0f };
    float throughSeconds = 0.18f; // contact -> follow

    float t = -1.0f;      // seconds into the swing, -1 = none
    float seconds = 1.2f; // the whole swing, back to carried
    float hitAt = 0.6f;   // when the head meets the target

    bool active() const { return t >= 0.0f; }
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

    static Key mix(const Key& a, const Key& b, float s) {
        auto nl = [s](const glm::vec3& p, const glm::vec3& q) {
            const glm::vec3 v = glm::normalize(p) * (1.0f - s) + glm::normalize(q) * s;
            const float l = glm::length(v);
            return l > 1e-5f ? v / l : glm::normalize(q);
        };
        return { a.grip + (b.grip - a.grip) * s, nl(a.handle, b.handle), nl(a.travel, b.travel), a.twist + (b.twist - a.twist) * s };
    }
    // The pose now: carried, or where the swing is.
    Key now() const {
        if (t < 0.0f) return carry;
        const float wind = hitAt * 0.6f;
        const float through = hitAt + throughSeconds;
        auto smooth = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
        if (t < wind) return mix(carry, windup, smooth(t / wind));
        if (t < hitAt) { // speeding up into the hit
            const float x = std::clamp((t - wind) / (hitAt - wind), 0.0f, 1.0f);
            return mix(windup, contact, x * x);
        }
        if (t < through) { // slowing down after it
            const float x = std::clamp((t - hitAt) / (through - hitAt), 0.0f, 1.0f);
            return mix(contact, follow, 1.0f - (1.0f - x) * (1.0f - x));
        }
        return mix(follow, carry, smooth((t - through) / std::max(0.05f, seconds - through)));
    }
};

} // namespace starter
