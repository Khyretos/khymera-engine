#pragma once

// Trailer shots (G356): mark where the camera starts and where it ends, then play a smooth move between them with
// the UI hidden, for clean footage. The developer console's "trailer" drives it (DroneCameraModule): fly the drone
// (F4) to the first spot, "trailer a" (or Z while flying), to the second, "trailer b" (or X), then "trailer go 6"
// (or R): six seconds from a to b, eased in and out. Record it with KHY_VIDEO_RECORD (and KHY_FIXED_DT for even
// frames however slow the machine is). Pure logic: tests/test_dev_console.cpp.

#include "khy/Application.h" // Camera

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

// One end of a trailer move: a camera position and where it looks.
struct TrailerMark {
    glm::vec3 position{ 0.0f };
    float yaw = 0.0f;   // radians, 0 looks down -Z, +X at +90 degrees (as DroneCamera)
    float pitch = 0.0f; // radians, up positive
    float fovDegrees = 60.0f;
    bool set = false;

    // A mark at that camera.
    static TrailerMark of(const Camera& c) {
        TrailerMark m;
        m.position = c.position;
        glm::vec3 dir = c.target - c.position;
        const float len = glm::length(dir);
        dir = len > 1e-6f ? dir / len : glm::vec3(0.0f, 0.0f, -1.0f);
        m.yaw = std::atan2(dir.x, -dir.z);
        m.pitch = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
        if (c.fovDegrees > 1.0f) m.fovDegrees = c.fovDegrees;
        m.set = true;
        return m;
    }
    // Which way the mark looks.
    glm::vec3 forward() const { return { std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) }; }
    void applyTo(Camera& c) const {
        c.position = position;
        c.target = position + forward() * 10.0f;
        c.up = glm::vec3(0.0f, 1.0f, 0.0f);
        c.fovDegrees = fovDegrees;
    }
};

// A smooth camera move from mark a to mark b, for trailer shots (the trailer command).
class TrailerMove {
public:
    TrailerMark a, b;
    float seconds = 6.0f;

    // True when both marks are set.
    bool ready() const { return a.set && b.set; }
    bool playing() const { return m_playing; }
    // Starts from a; false (and nothing changes) until both marks are set.
    bool play(float overSeconds) {
        if (!ready()) return false;
        seconds = std::max(0.1f, overSeconds);
        m_t = 0.0f;
        m_playing = true;
        return true;
    }
    // Stops the move where it is.
    void stop() { m_playing = false; }
    // Advances; the camera for this frame. The move ends holding on b (playing() turns false).
    TrailerMark step(float dt) {
        m_t = std::min(1.0f, m_t + dt / seconds);
        if (m_t >= 1.0f) m_playing = false;
        return at(m_t);
    }
    // How far the move is, 0..1.
    float progress() const { return m_t; }

    // Eased in and out (smoothstep): no jolt at either end. The turn goes the short way round.
    TrailerMark at(float t) const {
        const float s = std::clamp(t, 0.0f, 1.0f);
        const float e = s * s * (3.0f - 2.0f * s);
        TrailerMark m;
        m.position = glm::mix(a.position, b.position, e);
        const float twoPi = 6.28318530718f;
        float dyaw = std::fmod(b.yaw - a.yaw, twoPi);
        if (dyaw > twoPi * 0.5f) dyaw -= twoPi;
        if (dyaw < -twoPi * 0.5f) dyaw += twoPi;
        m.yaw = a.yaw + dyaw * e;
        m.pitch = a.pitch + (b.pitch - a.pitch) * e;
        m.fovDegrees = a.fovDegrees + (b.fovDegrees - a.fovDegrees) * e;
        m.set = true;
        return m;
    }

private:
    float m_t = 0.0f;
    bool m_playing = false;
};

} // namespace khy
