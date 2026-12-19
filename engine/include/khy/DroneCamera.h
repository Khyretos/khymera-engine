#pragma once
// Learned from, written anew (nothing copied): Fiedler 2004, "Fix Your Timestep!" (https://gafferongames.com/post/fix_your_timestep/).

#include "khy/Application.h"

#include <glm/glm.hpp>

#include <functional>

namespace khy {

// A free camera that flies like a camera drone (task 217, Kees 2026-11-15:
// "the free camera is annoying, it does not feel like a drone"): it speeds
// up and slows down instead of starting and stopping dead, glides a little
// when you let go, climbs and drops on its own buttons, turns at a steady
// rate on a stick and smoothly with the mouse, and goes faster the higher
// it is, so one stick crosses a street near the ground and a town from
// 200 m up. The view stays level (a gimbal): moving never tilts the picture.
//
// How it works (learned from how drone and photo-mode cameras are usually
// built, reimplemented here): every input sets a wanted velocity, and the
// real one follows it with a first-order lag, v += (want - v) * (1 - e^(-dt/T)),
// which is the same on every frame rate (exact for a constant input). The
// time T is shorter while speeding up than while braking, so it answers at
// once and still coasts to a stop. Mouse look and wheel zoom go into a
// pending amount the camera eats up the same way, so a jerk of the mouse
// becomes a smooth turn. Sources: Glenn Fiedler, "Fix Your Timestep!"
// (frame-rate independence); Rory Driscoll, "Frame Rate Independent Damping
// Using Lerp" (the exponential form); DJI's "smooth" (tripod/cine) flight
// modes for the feel (slow, damped, level gimbal).
//
// Yaw 0 looks along -z (north), 90 degrees along +x, as editor::FlyCamera.
// Pure logic, no window: unit-tested (tests/test_drone_camera.cpp);
// khy::DroneCameraModule feeds it the keyboard, mouse and controller.
class DroneCamera {
public:
    // Every number a player or a demo may want to tune (the module's panel shows them).
    struct Settings {
        float speed = 10.0f;           // m/s level flight near the ground (Shift / stick click: boost times)
        float climbSpeed = 6.0f;       // m/s up and down near the ground
        float boost = 3.0f;            // the speed while boosting, times speed
        float heightSpeed = 1.0f;      // 0: the same speed at every height; 1: twice as fast at 2 x heightReference
        float heightReference = 15.0f; // metres over the ground where the height speed-up starts
        float maxSpeed = 400.0f;       // m/s, whatever the height and boost
        float accelTime = 0.30f;       // s: how fast it gets going (the lag's time constant)
        float brakeTime = 0.55f;       // s: how long it glides after you let go
        float turnRate = 100.0f;       // degrees a second, a stick or keys at full
        float turnTime = 0.12f;        // s: the stick's turning eases in and out
        float lookSensitivity = 0.0030f; // radians a mouse pixel
        float lookTime = 0.07f;        // s: mouse turns are smoothed this much (0 = raw)
        float zoomStep = 0.18f;        // a wheel notch moves this share of the height over the ground (at least 1 m)
        float zoomTime = 0.20f;        // s: a notch's move is spread over about this long
        float panSensitivity = 1.0f;   // a middle-drag moves the picture a pixel's width per pixel
        float minHeight = 0.6f;        // metres over the ground (with a ground function) it never goes under
        float pitchMin = -89.0f, pitchMax = 75.0f; // degrees
    };

    // Each frame's input. Sticks and keys are -1..1, already dead-zoned.
    struct Input {
        glm::vec2 move{0.0f};     // x right, y forward, level (W A S D, the left stick)
        float rise = 0.0f;        // up (+) and down (-): Space/E and C/Q, the triggers
        glm::vec2 turn{0.0f};     // x right, y up, a rate (the right stick, arrow keys)
        glm::vec2 lookPixels{0.0f}; // mouse movement while looking: x right, y down
        glm::vec2 panPixels{0.0f};  // mouse movement while panning (middle drag): x right, y down
        float zoom = 0.0f;        // wheel notches (+ closer) or a held d-pad times dt * 8
        bool boost = false;
    };

    // Height of the ground at (x, z), or false when there is none.
    using GroundFn = std::function<bool(float x, float z, float& groundY)>;

    Settings settings;
    glm::vec3 position{0.0f, 10.0f, 0.0f};
    float yaw = 0.0f, pitch = 0.0f; // radians
    float fovDegrees = 60.0f;

    // Starts where `c` is, looking where it looks, standing still.
    static DroneCamera from(const Camera& c);
    void placeAt(const Camera& c); // the same as from(), on this drone (its settings kept)

    glm::vec3 forward() const; // where it looks
    glm::vec3 right() const;   // level
    glm::vec3 flatForward() const; // where it looks, level

    // One frame. `viewHeightPixels`: for panning by pixels (0 = no pan).
    void update(float dt, const Input& in, const GroundFn& ground = {}, float viewHeightPixels = 0.0f);
    // Writes position, target (ahead) and the field of view; planes stay as they are.
    void applyTo(Camera& c) const;

    // The speed now, metres a second (tests, the panel).
    float speedNow() const { return glm::length(m_velocity); }
    const glm::vec3& velocity() const { return m_velocity; } // m/s, world
    // Height over the ground under it at the last update (or over y = 0 without a ground).
    float heightOverGround() const { return m_height; }
    // Stops at once (a new place, a cut).
    void stop();

    // The lag's step: the share of the gap closed in `dt` with time constant `tau` (0 = all of it).
    static float follow(float dt, float tau);

private:
    glm::vec3 m_velocity{0.0f};
    glm::vec2 m_turnRate{0.0f};   // radians a second, eased
    glm::vec2 m_lookLeft{0.0f};   // radians still to turn from the mouse (yaw, pitch)
    float m_zoomLeft = 0.0f;      // metres still to move forward from the wheel
    glm::vec3 m_panLeft{0.0f};    // metres still to slide from a middle drag
    float m_height = 10.0f;
};

} // namespace khy
