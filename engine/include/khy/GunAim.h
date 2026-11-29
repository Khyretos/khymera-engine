#pragma once
// A held gun that shoots where it points, and points where you aim
// (task 188, Kees 2026-11-15: "it shoots, but it goes into another
// direction"). Two things went wrong in every demo:
//  - the barrel pointed where the arm clip or the hand put it, while the
//    bullet went from the muzzle to the crosshair: the shot left at an
//    angle to the gun;
//  - from the hip, the first shot left the same frame the trigger was
//    pulled, before the arms had brought the gun up and the body had
//    turned to the aim: it came out sideways.
// So: turn the gun about its grip until the barrel is on the line to the
// aim point (pointGunAt: the hands follow it through the arm IK), and hold
// a shot until the barrel is on that line (ShotGate), a fifth of a second
// at most. Shared by khy_demo's guns and the destruction demo's.
//
//   const glm::mat4 aimed = khy::pointGunAt(gunWorld, fit.grip, fit.muzzle, fit.forward, aimPoint, weight);
//   // put the hands on `aimed` (Equipment::handFor), draw the gun there
//   if (triggerPulled) gate.request();
//   if (gate.update(dt, khy::barrelOffTarget(gunWorld, fit.muzzle, fit.forward, aimPoint))) fire();

#include <glm/glm.hpp>

namespace khy {

// The barrel's direction in the world (the gun's frame may carry a scale).
glm::vec3 barrelDirection(const glm::mat4& gun, const glm::vec3& forwardLocal);

// Degrees between the barrel and the line from its muzzle to `target`
// (0: a shot along the barrel lands on the target). 0 when the target is
// right at the muzzle.
float barrelOffTarget(const glm::mat4& gun, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal, const glm::vec3& target);

// The gun turned about `pivotLocal` (the grip: the hand stays on it) so the
// barrel points at `target`, `weight` of the way (0: as held, 1: on the
// line). The turn is the shortest one, at most `maxTurnDegrees` (a target
// behind the shooter is not reached by twisting the wrist round).
glm::mat4 pointGunAt(const glm::mat4& gun, const glm::vec3& pivotLocal, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal,
                     const glm::vec3& target, float weight, float maxTurnDegrees = 35.0f);

// A shot that waits for the gun to be on target. request() when the
// trigger is pulled; update() each frame with how far off the barrel is;
// it says true once, the frame the shot should leave: when the barrel is
// within onLineDegrees, or after maxWait (a gun that can't line up, up
// against a wall, still fires).
class ShotGate {
public:
    struct Settings {
        float onLineDegrees = 3.0f; // the barrel this close to the line: fire
        float maxWait = 0.22f;      // s: fire anyway after this (a person raises a gun in about 0.2 s)
    };
    Settings settings;

    // Asks to shoot.
    void request() {
        if (m_waited < 0.0f) m_waited = 0.0f;
    }
    // Cancels the shot.
    void cancel() { m_waited = -1.0f; }
    // True while the shot waits for the gun to point right.
    bool waiting() const { return m_waited >= 0.0f; }
    // How long it has waited.
    float waited() const { return m_waited < 0.0f ? 0.0f : m_waited; }
    // Moves it forward; true when the shot should fire.
    bool update(float dt, float offDegrees) {
        if (m_waited < 0.0f) return false;
        if (offDegrees <= settings.onLineDegrees || m_waited >= settings.maxWait) {
            m_lastWait = m_waited;
            m_waited = -1.0f;
            return true;
        }
        m_waited += dt;
        return false;
    }
    float lastWait() const { return m_lastWait; } // s the last shot waited (a log, the tests)

private:
    float m_waited = -1.0f;
    float m_lastWait = 0.0f;
};

} // namespace khy
