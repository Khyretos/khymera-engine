// Learned from, written anew (nothing copied):
// - Holden 2021, "Spring-It-On: The Game Developer's Spring-Roll-Call" (https://theorangeduck.com/page/spring-roll-call):
//   the critically damped spring in its half-life form.
// - Bollo 2018, "Inertialization: High-Performance Animation Transitions in Gears of War" (GDC 2018): see khy/Inertialization.h.
#include "khy/Inertialization.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

// A rotation as axis times angle (radians), the short way round.
glm::vec3 toRotationVector(glm::quat q) {
    if (q.w < 0.0f) q = -q;
    const glm::vec3 v(q.x, q.y, q.z);
    const float s = glm::length(v);
    if (s < 1e-9f) return v * 2.0f; // small: angle ~ 2 * sin(angle / 2)
    return v * (2.0f * std::atan2(s, q.w) / s);
}

glm::quat fromRotationVector(const glm::vec3& v) {
    const float angle = glm::length(v);
    if (angle < 1e-9f) return glm::normalize(glm::quat(1.0f, v.x * 0.5f, v.y * 0.5f, v.z * 0.5f));
    return glm::angleAxis(angle, v / angle);
}

constexpr float kMaxRotVel = 17.5f; // rad/s, about 1000 degrees a second (task 122e)
constexpr float kMaxPosVel = 5.0f;  // m/s

glm::vec3 clampLength(const glm::vec3& v, float most) {
    const float len = glm::length(v);
    return len > most ? v * (most / len) : v;
}

// Holden's decay spring (critically damped, towards zero): `y` is half the
// damping, 2 ln 2 / half-life, so the offset halves every half-life.
void decay(glm::vec3& x, glm::vec3& v, float y, float dt) {
    const glm::vec3 j1 = v + x * y;
    const float e = std::exp(-y * dt);
    x = e * (x + j1 * dt);
    v = e * (v - j1 * (y * dt));
}

} // namespace

void PoseInertializer::reset() {
    m_off.clear();
    m_last.clear();
    m_lastSource.clear();
    m_lastRotVel.clear();
    m_lastPosVel.clear();
    m_haveLast = m_pending = m_fixVelocity = m_active = false;
}

float PoseInertializer::largestOffsetDegrees() const {
    float most = 0.0f;
    if (!m_active) return most;
    for (const Bone& b : m_off) most = std::max(most, glm::length(b.rot));
    return glm::degrees(most);
}

void PoseInertializer::seed(const Pose& lastShown) {
    if (m_haveLast || lastShown.empty()) return;
    const size_t n = lastShown.size();
    m_last = lastShown;
    m_lastSource = lastShown;
    m_off.assign(n, Bone{});
    m_lastRotVel.assign(n, glm::vec3(0.0f));
    m_lastPosVel.assign(n, glm::vec3(0.0f));
    m_haveLast = true;
    m_fixVelocity = m_active = false;
}

void PoseInertializer::apply(Pose& pose, float dt) {
    const size_t n = pose.size();
    if (!m_haveLast || m_last.size() != n) {
        m_last = pose;
        m_lastSource = pose;
        m_off.assign(n, Bone{});
        m_lastRotVel.assign(n, glm::vec3(0.0f));
        m_lastPosVel.assign(n, glm::vec3(0.0f));
        m_haveLast = true;
        m_pending = m_fixVelocity = m_active = false;
        return;
    }
    const float inv = dt > 1e-6f ? 1.0f / dt : 0.0f;
    if (m_pending) {
        // The switch: the offset takes the body from the new pose back to
        // where it was, moving the way it moved.
        for (size_t b = 0; b < n; ++b) {
            Bone& o = m_off[b];
            o.rot = toRotationVector(m_last[b].r * glm::inverse(pose[b].r));
            o.pos = m_last[b].t - pose[b].t;
            // Task 122e: no faster than a body moves. The output's velocity carries the last
            // offset's own spring; switches a few frames apart (walk, jump, fall and back as the
            // feet touched the edge of a ditch) fed it back into each new offset and the legs
            // whipped 100-160 degrees a frame. A limb's normal moves stay under ~1000 degrees
            // a second (PosePopDetector), a body part under ~5 m/s relative to its parent.
            o.rotVel = clampLength(m_lastRotVel[b], kMaxRotVel);
            o.posVel = clampLength(m_lastPosVel[b], kMaxPosVel);
        }
        m_pending = false;
        m_fixVelocity = true;
        m_active = true;
    } else if (m_fixVelocity) {
        // The frame after: the new pose's own velocity is known now, and
        // the offset only carries the difference.
        for (size_t b = 0; b < n; ++b) {
            m_off[b].rotVel = clampLength(m_off[b].rotVel - toRotationVector(pose[b].r * glm::inverse(m_lastSource[b].r)) * inv, kMaxRotVel);
            m_off[b].posVel = clampLength(m_off[b].posVel - (pose[b].t - m_lastSource[b].t) * inv, kMaxPosVel);
        }
        m_fixVelocity = false;
    }
    std::copy(pose.begin(), pose.end(), m_lastSource.begin());

    if (m_active) {
        const float y = 2.0f * 0.69314718f / std::max(halfLife, 1e-4f);
        bool still = false;
        for (size_t b = 0; b < n; ++b) {
            Bone& o = m_off[b];
            decay(o.rot, o.rotVel, y, dt);
            decay(o.pos, o.posVel, y, dt);
            pose[b].r = glm::normalize(fromRotationVector(o.rot) * pose[b].r);
            pose[b].t += o.pos;
            still = still || glm::length(o.rot) > 1.7e-4f || glm::length(o.pos) > 1e-4f || glm::length(o.rotVel) > 1e-3f ||
                    glm::length(o.posVel) > 1e-3f;
        }
        m_active = still || m_fixVelocity;
    }

    // The output's own velocity, for the next switch.
    for (size_t b = 0; b < n; ++b) {
        m_lastRotVel[b] = toRotationVector(pose[b].r * glm::inverse(m_last[b].r)) * inv;
        m_lastPosVel[b] = (pose[b].t - m_last[b].t) * inv;
    }
    std::copy(pose.begin(), pose.end(), m_last.begin());
}

} // namespace khy
