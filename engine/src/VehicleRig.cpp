// A vehicle's rig at play (khy/VehicleRig.h).
#include "khy/VehicleRig.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy::vehicle {

namespace {
float inputOf(const std::map<std::string, float>& inputs, const std::string& name) {
    if (name.empty()) return 0.0f;
    const auto it = inputs.find(name);
    if (it == inputs.end() || !std::isfinite(it->second)) return 0.0f;
    return std::clamp(it->second, -1.0f, 1.0f);
}
// A control's lever angle for a deflection: -1 at min, 0 halfway, 1 at max.
float leverDegrees(const interact::VehicleControl& c, float deflection) {
    return c.minDegrees + (deflection + 1.0f) * 0.5f * (c.maxDegrees - c.minDegrees);
}
} // namespace

void tankDrive(float left, float right, float maxSpeed, float turnRate, float& speed, float& turn) {
    left = std::clamp(left, -1.0f, 1.0f);
    right = std::clamp(right, -1.0f, 1.0f);
    speed = 0.5f * (left + right) * maxSpeed;
    turn = 0.5f * (left - right) * turnRate;
}

Rig::Rig(interact::Vehicle vehicle) : m_vehicle(std::move(vehicle)) {
    for (const interact::VehicleControl& c : m_vehicle.controls) m_state.controls[c.name] = 0.0f;
    for (const interact::VehicleJoint& j : m_vehicle.joints) m_state.joints[j.name] = j.spin ? 0.0f : std::clamp(0.0f, j.minDegrees, j.maxDegrees);
}

void Rig::step(const std::map<std::string, float>& inputs, float dt) {
    if (!(dt > 0.0f) || !std::isfinite(dt)) return;
    dt = std::min(dt, 0.25f);
    // Each stick eases toward its input: the share `stickFollow` of the way in 0.1 s (a hand moves a lever, it never jumps).
    const float follow = 1.0f - std::pow(std::clamp(1.0f - stickFollow, 0.0f, 1.0f), dt / 0.1f);
    for (const interact::VehicleControl& c : m_vehicle.controls) {
        float& d = m_state.controls[c.name];
        d += (inputOf(inputs, c.input) - d) * follow;
    }
    for (const interact::VehicleJoint& j : m_vehicle.joints) {
        float& a = m_state.joints[j.name];
        const float in = inputOf(inputs, j.input);
        if (j.spin) a = std::fmod(a + in * j.speed * 360.0f * dt, 360.0f);
        else a = std::clamp(a + in * j.speed * dt, j.minDegrees, j.maxDegrees);
    }
    switch (m_vehicle.drive) {
    case interact::DriveKind::Tank:
        tankDrive(inputOf(inputs, m_vehicle.leftInput), inputOf(inputs, m_vehicle.rightInput), m_vehicle.maxSpeed, m_vehicle.turnRate, m_state.speed, m_state.turn);
        break;
    case interact::DriveKind::Car: {
        m_state.speed = inputOf(inputs, m_vehicle.throttleInput) * m_vehicle.maxSpeed;
        // A car turns only while it rolls (forward or back), at most turnRate at full speed.
        const float rolling = m_vehicle.maxSpeed > 0.0f ? m_state.speed / m_vehicle.maxSpeed : 0.0f;
        m_state.turn = inputOf(inputs, m_vehicle.steerInput) * m_vehicle.turnRate * rolling;
        break;
    }
    default:
        m_state.speed = 0.0f;
        m_state.turn = 0.0f;
        break;
    }
}

void Rig::setJoint(const std::string& name, float degrees) {
    const interact::VehicleJoint* j = m_vehicle.joint(name);
    if (!j || !std::isfinite(degrees)) return;
    m_state.joints[j->name] = j->spin ? std::fmod(degrees, 360.0f) : std::clamp(degrees, j->minDegrees, j->maxDegrees);
}

interact::ObjectKey Rig::key() const {
    interact::ObjectKey k;
    for (const interact::VehicleControl& c : m_vehicle.controls) {
        if (c.part.empty()) continue;
        const auto it = m_state.controls.find(c.name);
        k.parts[c.part] = leverDegrees(c, it == m_state.controls.end() ? 0.0f : it->second);
    }
    for (const interact::VehicleJoint& j : m_vehicle.joints) {
        if (j.part.empty()) continue;
        const auto it = m_state.joints.find(j.name);
        k.parts[j.part] = it == m_state.joints.end() ? 0.0f : it->second;
    }
    return k;
}

} // namespace khy::vehicle
