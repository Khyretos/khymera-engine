// Credit: see kke/DroneCamera.h.
#include "kke/DroneCamera.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

float DroneCamera::follow(float dt, float tau) {
    if (!(dt > 0.0f)) return 0.0f;
    if (!(tau > 1e-4f)) return 1.0f;
    return 1.0f - std::exp(-dt / tau);
}

DroneCamera DroneCamera::from(const Camera& c) {
    DroneCamera d;
    d.placeAt(c);
    return d;
}

void DroneCamera::placeAt(const Camera& c) {
    position = c.position;
    glm::vec3 dir = c.target - c.position;
    const float len = glm::length(dir);
    dir = len > 1e-6f ? dir / len : glm::vec3(0.0f, 0.0f, -1.0f);
    yaw = std::atan2(dir.x, -dir.z);
    pitch = std::clamp(std::asin(std::clamp(dir.y, -1.0f, 1.0f)), glm::radians(settings.pitchMin), glm::radians(settings.pitchMax));
    if (c.fovDegrees > 1.0f) fovDegrees = c.fovDegrees;
    stop();
}

void DroneCamera::stop() {
    m_velocity = glm::vec3(0.0f);
    m_turnRate = glm::vec2(0.0f);
    m_lookLeft = glm::vec2(0.0f);
    m_zoomLeft = 0.0f;
    m_panLeft = glm::vec3(0.0f);
}

glm::vec3 DroneCamera::forward() const {
    const float cp = std::cos(pitch);
    return { std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp };
}

glm::vec3 DroneCamera::right() const { return { std::cos(yaw), 0.0f, std::sin(yaw) }; }

glm::vec3 DroneCamera::flatForward() const { return { std::sin(yaw), 0.0f, -std::cos(yaw) }; }

void DroneCamera::update(float dt, const Input& in, const GroundFn& ground, float viewHeightPixels) {
    if (!(dt > 0.0f)) return;
    dt = std::min(dt, 0.1f); // a long hitch (a load) never flings the camera away
    const Settings& s = settings;

    float groundY = 0.0f;
    const bool hasGround = ground && ground(position.x, position.z, groundY);
    m_height = std::max(0.0f, position.y - (hasGround ? groundY : 0.0f));

    // Higher up, faster: a drone at 200 m crosses a town as fast as one at 2 m crosses a street.
    const float heightScale = 1.0f + std::max(0.0f, s.heightSpeed) * std::max(0.0f, m_height - s.heightReference) / std::max(1.0f, s.heightReference);
    const float boost = in.boost ? std::max(1.0f, s.boost) : 1.0f;
    const float level = std::min(s.speed * heightScale * boost, s.maxSpeed);
    const float climb = std::min(s.climbSpeed * std::sqrt(heightScale) * boost, s.maxSpeed);

    glm::vec2 move = in.move;
    if (glm::length(move) > 1.0f) move = glm::normalize(move);
    const float rise = std::clamp(in.rise, -1.0f, 1.0f);
    const glm::vec3 want = (right() * move.x + flatForward() * move.y) * level + glm::vec3(0.0f, rise * climb, 0.0f);
    // Speeding up (wanting more in the way it already goes) answers fast; letting go or turning back glides.
    const bool speeding = glm::length(want) > glm::length(m_velocity) * 0.98f && glm::dot(want, m_velocity) >= 0.0f;
    m_velocity += (want - m_velocity) * follow(dt, speeding ? s.accelTime : s.brakeTime);
    if (glm::length(want) < 1e-4f && glm::length(m_velocity) < 0.01f) m_velocity = glm::vec3(0.0f);

    // Turning: the stick sets a rate that eases in and out; the mouse sets an amount eaten up smoothly.
    const glm::vec2 wantRate = glm::clamp(in.turn, glm::vec2(-1.0f), glm::vec2(1.0f)) * glm::radians(s.turnRate);
    m_turnRate += (wantRate - m_turnRate) * follow(dt, s.turnTime);
    if (glm::length(wantRate) < 1e-5f && glm::length(m_turnRate) < 1e-3f) m_turnRate = glm::vec2(0.0f);
    m_lookLeft += glm::vec2(in.lookPixels.x, -in.lookPixels.y) * s.lookSensitivity;
    const glm::vec2 look = m_lookLeft * follow(dt, s.lookTime);
    m_lookLeft -= look;
    yaw = std::remainder(yaw + m_turnRate.x * dt + look.x, glm::two_pi<float>());
    pitch = std::clamp(pitch + m_turnRate.y * dt + look.y, glm::radians(s.pitchMin), glm::radians(s.pitchMax));
    if (pitch <= glm::radians(s.pitchMin) || pitch >= glm::radians(s.pitchMax)) m_lookLeft.y = 0.0f;

    // The wheel: a step forward along the view, a share of the height (bigger steps high up).
    if (in.zoom != 0.0f) m_zoomLeft += in.zoom * std::max(1.0f, (m_height + 2.0f) * s.zoomStep);
    const float zoom = m_zoomLeft * follow(dt, s.zoomTime);
    m_zoomLeft -= zoom;

    // A middle drag slides the picture: a pixel's width at the distance of the ground ahead.
    if (viewHeightPixels > 0.0f && (in.panPixels.x != 0.0f || in.panPixels.y != 0.0f)) {
        const float distance = std::clamp(m_height / std::max(0.2f, -std::sin(pitch)), 2.0f, 2000.0f);
        const float perPixel = 2.0f * distance * std::tan(glm::radians(fovDegrees) * 0.5f) / viewHeightPixels * s.panSensitivity;
        const glm::vec3 up = glm::normalize(glm::cross(right(), forward()));
        m_panLeft += (-right() * in.panPixels.x + up * in.panPixels.y) * perPixel;
    }
    const glm::vec3 pan = m_panLeft * follow(dt, s.lookTime);
    m_panLeft -= pan;

    position += m_velocity * dt + forward() * zoom + pan;

    // Never under the ground: met softly (the downward speed goes, the rest stays).
    if (ground) {
        float y = 0.0f;
        if (ground(position.x, position.z, y) && position.y < y + s.minHeight) {
            position.y = y + s.minHeight;
            m_velocity.y = std::max(0.0f, m_velocity.y);
            if (forward().y < 0.0f && m_zoomLeft > 0.0f) m_zoomLeft = 0.0f; // zooming into the ground: stop there
        }
    }
}

void DroneCamera::applyTo(Camera& c) const {
    c.position = position;
    c.target = position + forward() * std::max(1.0f, m_height);
    c.up = glm::vec3(0.0f, 1.0f, 0.0f);
    c.fovDegrees = fovDegrees;
}

} // namespace kke
