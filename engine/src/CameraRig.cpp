// Learned from (textbook formula): Rodrigues 1840, "Des lois geometriques qui regissent les deplacements d'un systeme solide
// dans l'espace" (J. Math. Pures Appl. 5): turning a vector about a unit axis. Idea only, no code taken;
// https://en.wikipedia.org/wiki/Rodrigues%27_rotation_formula
#include "khy/CameraRig.h"

#include <algorithm>
#include <cmath>

namespace khy {

void CameraRig::addLook(float yawDegrees, float pitchDegrees) {
    yaw += yawDegrees;
    yaw = std::fmod(yaw, 360.0f);
    pitch = std::clamp(pitch + pitchDegrees, settings.pitchMin, settings.pitchMax);
}

glm::vec3 CameraRig::viewDirection() const {
    const float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::vec3(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
}

glm::vec3 CameraRig::forward() const {
    const float y = glm::radians(yaw);
    return glm::vec3(std::sin(y), 0.0f, -std::cos(y));
}

glm::vec3 CameraRig::right() const {
    const float y = glm::radians(yaw);
    return glm::vec3(std::cos(y), 0.0f, std::sin(y));
}

void CameraRig::setCinematic(std::vector<Keyframe> keys, bool loop) {
    std::sort(keys.begin(), keys.end(), [](const Keyframe& a, const Keyframe& b) { return a.time < b.time; });
    m_keys = std::move(keys);
    m_loop = loop;
    m_cinematicTime = 0.0f;
}

namespace {
glm::vec3 catmullRom(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t) {
    const float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}
} // namespace

float CameraRig::clearArm(const glm::vec3& pivot, const glm::vec3& back, float length, float radius, int rays, const RayFn& ray) {
    if (!ray || length <= 0.0f) return std::max(0.0f, length);
    const float reach = length + radius;
    float wanted = std::min(length, ray(pivot, back, reach) - radius);
    // A fan of rays round the arm, opening to `radius` at its end: a lone ray slips past a thin
    // pole or through a crack between a wall's loose pieces, and the camera's near plane then
    // shows the inside of them (Chaos Buddies batch 29 and 33: the chase camera in a cracked
    // panel). Each counts how far it gets along the arm. From the pivot, never from beside it:
    // a ray starting inside a wall the character leans on would pull the arm in for nothing.
    if (radius > 0.0f && rays > 0) {
        const glm::vec3 side = glm::normalize(glm::cross(back, std::abs(back.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
        const glm::vec3 up = glm::cross(side, back);
        for (int i = 0; i < rays; ++i) {
            const float a = 6.2831853f * (float(i) + 0.5f) / float(rays);
            const glm::vec3 off = (side * std::cos(a) + up * std::sin(a)) * radius;
            const glm::vec3 d = glm::normalize(back * length + off);
            const float along = ray(pivot, d, reach) * glm::dot(d, back);
            wanted = std::min(wanted, along - 0.5f * radius);
        }
    }
    return std::max(std::min(0.1f, length), wanted);
}

void CameraRig::update(float dt, const glm::vec3& focus, const RayFn& ray, Camera& out) {
    m_aim += std::clamp((aiming ? 1.0f : 0.0f) - m_aim, -settings.aimRate * dt, settings.aimRate * dt);
    const float armLength = glm::mix(settings.armLength, std::min(settings.armLength, settings.aimArmLength), m_aim);
    out.fovDegrees = settings.fovDegrees - settings.aimFovLess * m_aim;
    if (mode == Mode::FirstPerson && settings.lookDownFov > 0.0f && pitch < settings.lookDownFovFrom) {
        const float span = std::max(1.0f, settings.lookDownFovFrom - settings.pitchMin);
        const float k = std::clamp((settings.lookDownFovFrom - pitch) / span, 0.0f, 1.0f);
        out.fovDegrees += settings.lookDownFov * k * k * (3.0f - 2.0f * k);
    }
    // Lagged focus: the camera trails the character slightly (1st-order
    // exponential smoothing, frame-rate independent).
    if (!m_hasLagged || settings.positionLag <= 0.0f) {
        m_lagged = focus;
        m_hasLagged = true;
        m_heightSpeed = 0.0f;
    } else {
        const float y = m_lagged.y;
        m_lagged += (focus - m_lagged) * (1.0f - std::exp(-settings.positionLag * dt));
        if (settings.verticalSmoothing > 0.0f) {
            // Critically damped spring on the height (the closed form of Game Programming Gems 4,
            // 1.10 "Critically Damped Ease-In/Ease-Out Smoothing", the same as Unity's SmoothDamp):
            // frame-rate independent, it settles in about verticalSmoothing without overshooting.
            const float omega = 2.0f / settings.verticalSmoothing;
            const float x = omega * dt;
            const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
            const float change = y - focus.y;
            const float temp = (m_heightSpeed + omega * change) * dt;
            m_heightSpeed = (m_heightSpeed - omega * temp) * decay;
            float trail = (change + temp) * decay;
            const float most = std::max(0.0f, settings.verticalMaxTrail);
            if (std::abs(trail) > most) {
                trail = std::copysign(most, trail);
                m_heightSpeed = dt > 0.0f ? (focus.y + trail - y) / dt : 0.0f;
            }
            m_lagged.y = focus.y + trail;
        }
    }
    const glm::vec3 dir = viewDirection();
    if (m_normalNear >= 0.0f && (mode != Mode::FirstPerson || !eyePoint)) {
        out.nearPlane = m_normalNear;
        m_normalNear = -1.0f;
    }
    m_cutout = {};
    switch (mode) {
    case Mode::FirstPerson: {
        // No lag in first person: the view is the body.
        glm::vec3 eye = eyePoint ? *eyePoint : focus + glm::vec3(0.0f, settings.eyeHeight, 0.0f);
        out.position = eye;
        if (eyePoint) {
            if (m_normalNear < 0.0f) m_normalNear = out.nearPlane; // given back when the view leaves the eyes
            out.nearPlane = firstPersonNear;
        }
        out.target = eye + dir;
        break;
    }
    case Mode::ThirdPerson: {
        glm::vec3 pivot = m_lagged + glm::vec3(0.0f, settings.pivotHeight, 0.0f) + right() * settings.shoulderOffset;
        // The pivot is off the head (to the shoulder, and behind it while the camera lags a
        // fast throw): a wall between the head and it would put the whole arm, and the
        // camera, inside that wall (PC b39, a C4 blast throwing the player against a wall).
        // The pivot stops short of anything between them (avoidWalls only: Kees, the camera never moves on its own).
        if (ray && settings.avoidWalls) {
            const glm::vec3 head = focus + glm::vec3(0.0f, settings.pivotHeight, 0.0f);
            glm::vec3 toPivot = pivot - head;
            const float len = glm::length(toPivot);
            if (len > 1e-4f) {
                toPivot /= len;
                const float reach = len + settings.probeRadius;
                const float hit = ray(head, toPivot, reach);
                if (hit < reach) pivot = head + toPivot * std::max(0.0f, hit - settings.probeRadius);
            }
        }
        // Boxed in from behind: the arm swings up over what is at your back (Settings::liftBelow),
        // the first 10 degree step that gives it liftBelow of its length; back down once it is clear.
        const glm::vec3 straight = -dir;
        const glm::vec3 upAxis = right(); // turning `straight` about the right axis (back x right = up) lifts it
        auto lifted = [&](float degrees) {
            const float a = glm::radians(degrees);
            // Rodrigues about the unit right axis (straight is at right angles to it)
            return glm::normalize(straight * std::cos(a) + glm::cross(straight, upAxis) * std::sin(a));
        };
        // Round you about the vertical by `degrees` (+ to the right of the view).
        auto swung = [&](const glm::vec3& v, float degrees) {
            const float a = glm::radians(degrees);
            const glm::vec3 up(0.0f, 1.0f, 0.0f);
            return glm::normalize(v * std::cos(a) + glm::cross(up, v) * std::sin(a) + up * glm::dot(up, v) * (1.0f - std::cos(a)));
        };
        float liftTo = 0.0f, swingTo = 0.0f;
        if (ray && settings.avoidWalls && settings.liftMaxDegrees > 0.0f) {
            const float enough = armLength * settings.liftBelow;
            const float flat = clearArm(pivot, straight, armLength, settings.probeRadius, settings.probeRays, ray);
            if (flat < enough) {
                // Up first (the view stays your view, looking down), then round you to the side with room: the
                // nearest of those that gives `enough`. A wall too tall to clear (CB PC MVP45: an outer wall
                // 0.9 m behind you, the camera at your shoulder for five minutes) with rubble beside you (the
                // MVP41 match at 6 and 10 minutes): none does, so the arm takes the one with the most room, once
                // that is clearly more than flat.
                float best = flat * 1.25f, bestCost = 1e9f;
                bool found = false;
                const float swingMax = std::max(0.0f, settings.swingMaxDegrees);
                for (int swStep = 0; float(swStep) * 35.0f <= swingMax + 1e-3f && !found; ++swStep) {
                    const float sw = float(swStep) * 35.0f;
                    for (float side : { 1.0f, -1.0f }) {
                        if (sw == 0.0f && side < 0.0f) continue;
                        for (int dStep = 0; (sw == 0.0f ? 10.0f : 0.0f) + float(dStep) * 10.0f <= settings.liftMaxDegrees + 1e-3f; ++dStep) {
                            const float d = (sw == 0.0f ? 10.0f : 0.0f) + float(dStep) * 10.0f;
                            const float len = clearArm(pivot, swung(lifted(d), sw * side), armLength, settings.probeRadius, settings.probeRays, ray);
                            const float cost = d + sw * 1.2f; // swinging round turns the view more than lifting
                            if (len >= enough) {
                                if (cost < bestCost) { bestCost = cost; liftTo = d; swingTo = sw * side; found = true; }
                                break;
                            }
                            if (!found && len > best) { best = len; liftTo = d; swingTo = sw * side; }
                        }
                    }
                }
            }
        }
        const float step = settings.liftSpeed * dt;
        m_lift = liftTo > m_lift ? std::min(liftTo, m_lift + step) : std::max(liftTo, m_lift - step);
        m_swing = swingTo > m_swing ? std::min(swingTo, m_swing + step) : std::max(swingTo, m_swing - step);
        glm::vec3 back = m_lift > 0.0f ? lifted(m_lift) : straight;
        if (m_swing != 0.0f) back = swung(back, m_swing);
        float wanted = armLength;
        if (ray && settings.avoidWalls) wanted = clearArm(pivot, back, armLength, settings.probeRadius, settings.probeRays, ray);
        // In instantly, out gently (UE SpringArm's behaviour).
        if (m_arm < 0.0f || wanted < m_arm) m_arm = wanted;
        else m_arm = std::min(wanted, m_arm + settings.armReturnSpeed * dt);
        out.position = pivot + back * m_arm;
        out.target = pivot + dir;
        if (settings.seeThrough)
            m_cutout = { m_lagged + glm::vec3(0.0f, settings.pivotHeight * 0.62f, 0.0f), settings.cutoutRadius, std::clamp(settings.cutoutScreenShare, 0.0f, 1.0f),
                         std::clamp(settings.cutoutOutside, 0.0f, 1.0f) };
        if (settings.seeThrough) {
            m_cutout.inner = std::clamp(settings.cutoutInner, 0.0f, 1.0f);
            m_cutout.edge = settings.cutoutEdge < 0.0f ? -1.0f : std::clamp(settings.cutoutEdge, 0.0f, 1.0f);
        }
        // Only the ground stops it (groundOnly): looking up from low down, the camera rides over the ground, not under it.
        if (ray && settings.groundOnly && !settings.avoidWalls) {
            const float top = std::max(out.position.y + 0.05f, focus.y + 0.5f);
            const glm::vec3 from(out.position.x, top, out.position.z);
            const float reach = top - out.position.y + 2.0f;
            const float d = ray(from, glm::vec3(0.0f, -1.0f, 0.0f), reach);
            const float least = top - d + settings.groundClearance;
            if (d < reach && out.position.y < least) {
                const glm::vec3 look = out.target - out.position;
                out.position.y = least;
                out.target = out.position + look;
            }
        }
        // Swung up or round (PC MVP47: from 70 degrees up it looked almost straight down and the player was cut off
        // at the bottom edge): the view turns to keep you in the middle, the whole body in view, more the further
        // the arm is swung.
        if (m_lift > 0.0f || m_swing != 0.0f) {
            const float w = std::clamp(std::max(m_lift / 45.0f, std::abs(m_swing) / 45.0f), 0.0f, 1.0f);
            const glm::vec3 body = pivot + glm::vec3(0.0f, -0.55f, 0.0f) + dir * 0.3f; // about your middle, a little ahead
            const glm::vec3 look = glm::normalize(glm::mix(glm::normalize(out.target - out.position), glm::normalize(body - out.position), w * w * (3.0f - 2.0f * w)));
            out.target = out.position + look;
        }
        break;
    }
    case Mode::Orbit:
        out.position = focus - dir * settings.orbitDistance;
        out.target = focus;
        break;
    case Mode::Cinematic: {
        if (m_keys.size() < 2) {
            if (!m_keys.empty()) { out.position = m_keys[0].position; out.target = m_keys[0].target; }
            break;
        }
        m_cinematicTime += dt;
        const float end = m_keys.back().time, start = m_keys.front().time;
        float t = m_cinematicTime + start;
        if (m_loop && end > start) t = start + std::fmod(t - start, end - start);
        t = std::clamp(t, start, end);
        size_t i = 0;
        while (i + 2 < m_keys.size() && m_keys[i + 1].time < t) ++i;
        const Keyframe& k1 = m_keys[i];
        const Keyframe& k2 = m_keys[i + 1];
        const Keyframe& k0 = i > 0 ? m_keys[i - 1] : k1;
        const Keyframe& k3 = i + 2 < m_keys.size() ? m_keys[i + 2] : k2;
        const float u = (t - k1.time) / std::max(1e-6f, k2.time - k1.time);
        out.position = catmullRom(k0.position, k1.position, k2.position, k3.position, u);
        out.target = catmullRom(k0.target, k1.target, k2.target, k3.target, u);
        break;
    }
    }
    out.up = glm::vec3(0.0f, 1.0f, 0.0f);
}

} // namespace khy
