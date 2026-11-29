#pragma once

#include "khy/Module.h"
#include "khy/InputEvent.h"
#include "khy/Capabilities.h"
#include "khy/HeldKeys.h"
#include "khy/TouchGestures.h"
#include <glm/glm.hpp>

#include <cstdint>

namespace khy {

// A generic mouse-driven orbit camera: left-drag to orbit, right-drag to
// pan, scroll to zoom, plus an "auto-orbit" toggle. On touch screens two
// fingers turn the view (drag), zoom (pinch) and spin it (twist); one
// finger stays the game's (SDL delivers it as the mouse). Gamepads go
// through nudge(). Lives in the engine
// core (not app/) because essentially every 3D demo wants some version of
// this — it's a building block, not example content.
//
// Writes directly into Application::camera() every frame; doesn't own or
// render anything itself, so it has no init()/render() to speak of.
class OrbitCameraModule : public Module, public ISettingsListener {
public:
    // Defaults match this class's original hardcoded values (tuned
    // for the generic khy_demo_game's small-scale content — a unit
    // cube at distance 3.5). Any demo whose content lives at a
    // different scale — a real-world-scale physics scene with a
    // 100-unit floor, for instance — should pass its own values
    // rather than fight the defaults with a render-side scale hack.
    explicit OrbitCameraModule(float initialDistance = 3.5f, float initialPitch = 0.5f,
                                float initialYaw = -0.6f, glm::vec3 initialTarget = glm::vec3(0.0f))
        : m_yaw(initialYaw), m_pitch(initialPitch), m_distance(initialDistance), m_target(initialTarget) {}

    // The module's name in logs and the editor: "OrbitCamera".
    const char* name() const override { return "OrbitCamera"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; sets the camera

    // Points the camera at the target and, with pad controls on, defines their actions.
    void init(Application& app) override;
    // Turns, pans and zooms the camera from the mouse, keys, pad and auto-orbit (not while the UI has the mouse), and writes it to Application::camera().
    void update(const UpdateContext& ctx) override;
    // Tracks held keys and the fingers of two-finger gestures.
    void onInput(const InputEvent& event) override;
    // The Camera debug window: the controls, auto-orbit and its speed.
    void renderUi() override;
    // Takes the mouse sensitivity and invert-Y from the settings.
    void onSettingsChanged(const EngineSettings& settings) override;

    // Turns the automatic orbit on or off, at a speed in degrees per second.
    void setAutoOrbit(bool enabled, float degreesPerSecond = 20.0f) { m_autoOrbit = enabled; m_autoOrbitSpeedDegPerSec = degreesPerSecond; }

    // Viewer (default): left-drag orbit, right-drag pan, scroll zoom.
    // Editor: left click is free for the tool (select/place), so orbit is
    // right-drag, pan is middle-drag, and WASD moves the target across
    // the ground (Shift = faster, Q/E = down/up), scaled by distance.
    enum class Controls : uint8_t { Viewer, Editor };
    // Picks the Viewer or Editor mouse layout (see Controls).
    void setControls(Controls c) { m_controls = c; }
    // How close and how far zooming may go.
    void setDistanceLimits(float minDistance, float maxDistance) { m_minDistance = minDistance; m_maxDistance = maxDistance; }
    // The closest zoom.
    float minDistance() const { return m_minDistance; }
    // The furthest zoom.
    float maxDistance() const { return m_maxDistance; }
    // Radians; negative looks down. E.g. (-1.45, -0.12) keeps the view
    // above the ground and never quite level (a toy box, not a flight).
    void setPitchLimits(float minPitch, float maxPitch);
    // Follow something (the view angles and distance stay the user's).
    void setTarget(const glm::vec3& target);
    // The point the camera looks at.
    glm::vec3 target() const;
    // Jump to a view (e.g. when a demo switches scenes). Angles in radians.
    void setView(const glm::vec3& target, float distance, float pitch, float yaw);
    // The distance from the target.
    float distance() const { return m_distance; }
    // The pitch in radians (negative looks down).
    float pitch() const { return m_pitch; }
    // The yaw in radians.
    float yaw() const { return m_yaw; }
    // Turn (radians) and zoom (factor on the distance, < 1 = closer) from
    // anything that isn't the mouse: a gamepad's right stick, a script.
    void nudge(float yawRadians, float pitchRadians, float zoomFactor = 1.0f);
    // Two-finger turning and zooming on or off (a game can claim a gesture
    // for its own UI, e.g. the sandbox's node graph).
    void setTouchGestures(bool enabled) { m_touchGestures = enabled; }
    // A controller turns and zooms the view (needs an InputModule):
    // camera.orbit is the right stick, camera.zoom the d-pad up (closer)
    // and down (further). Both are "game" context actions, so they rest
    // while a menu or khy::DemoPanelModule has the controller; rebind
    // them like any other. Off by default: games that already read the
    // right stick for something else keep it.
    void setPadControls(bool enabled);
    // Whether pad controls are on.
    bool padControls() const { return m_padControls; }
    // With pad controls: the left stick also moves the point the camera
    // looks at across the ground (camera.pan), for demos where the stick
    // isn't driving anything else and the player aims with the middle of
    // the screen (khy::DemoPanelModule::setPadCrosshair).
    void setPadPan(bool enabled) { m_padPan = enabled; }
    // The shared demo controls (khy/DemoControls.h, set by
    // khy::DemoControlsModule): "move" (WASD, left stick) moves the point
    // the camera looks at across the ground, "sprint" (Shift, a left-stick
    // click) hurries it, "look.rate" (right stick) turns, "camera.closer"
    // (d-pad up/down) and the wheel zoom. The mouse turns with a
    // right-drag and pans with a middle-drag, so a left click stays the
    // demo's main action. Replaces the pad controls above.
    void setWalkControls(bool enabled);
    // Whether walk controls are on.
    bool walkControls() const { return m_walk; }
    // With walk controls: whether "move" moves the view (on by default).
    // Off for a demo where the stick walks a character the camera follows.
    void setWalkMoves(bool enabled) { m_walkMoves = enabled; }
    // Whether "move" moves the view.
    bool walkMoves() const { return m_walkMoves; }
    // The two-finger gesture tracker (fingers down, pinch, twist).
    const TouchGestures& touches() const { return m_touches; }

private:
    Application* m_app = nullptr;

    float m_yaw;
    float m_pitch; // radians, clamped away from the poles
    float m_distance;
    glm::vec3 m_target;

    Controls m_controls = Controls::Viewer;
    HeldKeys m_keys; // tape-played keys too (editor controls)
    float m_minDistance = 0.5f;
    float m_maxDistance = 30.0f;
    float m_minPitch = -(1.5707963f - 0.05f), m_maxPitch = 1.5707963f - 0.05f; // clear of the poles

    bool m_autoOrbit = false;
    float m_autoOrbitSpeedDegPerSec = 20.0f;

    float m_orbitSensitivity = 0.005f;
    float m_panSensitivity = 0.003f;
    float m_zoomSensitivity = 0.3f;
    float m_sensitivityScale = 1.0f; // from EngineSettings::controls.mouseSensitivity
    bool m_invertY = false;
    TouchGestures m_touches;
    float m_touchOrbitSensitivity = 0.004f; // radians per pixel the two fingers move
    bool m_touchGestures = true;
    bool m_padControls = false;
    bool m_padPan = false;
    bool m_walk = false;
    bool m_walkMoves = true;
    // Defines camera.orbit, camera.zoom and camera.pan on every player's input map, with pad bindings where none are set.
    void definePadActions();
};

} // namespace khy
