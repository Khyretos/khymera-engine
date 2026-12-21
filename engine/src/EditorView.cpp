#include "khy/EditorView.h"
#include "khy/EditorShell.h"

#include "khy/Mood.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy::editor {

namespace {

constexpr float kMaxPitch = glm::radians(89.0f);

} // namespace

FlyCamera FlyCamera::from(const Camera& c) {
    FlyCamera f;
    f.position = c.position;
    glm::vec3 d = c.target - c.position;
    const float len = glm::length(d);
    if (len > 1e-6f) {
        d /= len;
        f.focus = std::clamp(len, 0.5f, 500.0f);
    } else {
        d = glm::vec3(0.0f, 0.0f, -1.0f);
    }
    f.yaw = std::atan2(d.x, -d.z);
    f.pitch = std::clamp(std::asin(std::clamp(d.y, -1.0f, 1.0f)), -kMaxPitch, kMaxPitch);
    return f;
}

glm::vec3 FlyCamera::forward() const {
    const float cp = std::cos(pitch);
    return { std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp };
}

glm::vec3 FlyCamera::right() const { return { std::cos(yaw), 0.0f, std::sin(yaw) }; }

void FlyCamera::look(float dx, float dy, float radiansPerPixel) {
    const float turn = radiansPerPixel * std::clamp(lookScale, 0.05f, 10.0f);
    yaw += dx * turn;
    yaw = std::remainder(yaw, glm::two_pi<float>());
    pitch = std::clamp(pitch - dy * turn, -kMaxPitch, kMaxPitch);
}

void FlyCamera::move(const glm::vec3& input, float dt, float boost) {
    if (!(dt > 0.0f)) return;
    const glm::vec3 in = glm::clamp(input, glm::vec3(-1.0f), glm::vec3(1.0f));
    const glm::vec3 step = right() * in.x + glm::vec3(0.0f, 1.0f, 0.0f) * in.y + forward() * in.z;
    const float t = std::min(dt, 0.25f); // a long hitch doesn't throw the camera away
    const glm::vec3 wanted = step * (speed * std::max(boost, 0.0f));
    if (glide > 0.0f) velocity += (wanted - velocity) * (1.0f - std::exp(-t / glide)); // eases towards the keys' speed
    else velocity = wanted;
    position += velocity * t;
}

void FlyCamera::coast(float dt) {
    if (!(dt > 0.0f)) return;
    if (glide <= 0.0f || glm::dot(velocity, velocity) < 1e-6f) {
        velocity = glm::vec3(0.0f);
        return;
    }
    const float t = std::min(dt, 0.25f);
    velocity *= std::exp(-t / glide);
    position += velocity * t;
}

void FlyCamera::dolly(float notches) {
    const float step = std::max(focus * std::clamp(zoomStep, 0.01f, 0.9f), 0.1f) * notches;
    if (glide > 0.0f) {
        zoomLeft += step;
        return;
    }
    position += forward() * step;
    focus = std::clamp(focus - step, 0.5f, kMaxFocus);
}

void FlyCamera::finishZoom(float dt) {
    if (zoomLeft == 0.0f) return;
    float step = zoomLeft;
    if (glide > 0.0f && dt > 0.0f && std::abs(zoomLeft) > 0.001f) step = zoomLeft * (1.0f - std::exp(-std::min(dt, 0.25f) / glide));
    // Never through what it looks at: the target stays at least half a metre ahead.
    if (step > focus - 0.5f) { step = std::max(focus - 0.5f, 0.0f); zoomLeft = step; }
    position += forward() * step;
    focus = std::clamp(focus - step, 0.5f, kMaxFocus);
    zoomLeft -= step;
    if (std::abs(zoomLeft) < 0.001f) zoomLeft = 0.0f;
}

void FlyCamera::stop() {
    velocity = glm::vec3(0.0f);
    zoomLeft = 0.0f;
}

float FlyCamera::farPlane(float viewDistance) const {
    const float wanted = std::clamp(viewDistance, kMinViewDistance, kMaxViewDistance);
    return std::min(std::max(wanted, focus * 1.5f), kMaxViewDistance);
}

void FlyCamera::pan(float rightMetres, float upMetres) {
    const glm::vec3 up = glm::normalize(glm::cross(right(), forward()));
    position += right() * rightMetres + up * upMetres;
}

void FlyCamera::changeSpeed(float notches) { speed = std::clamp(speed * std::pow(1.2f, notches), kMinSpeed, kMaxSpeed); }

void FlyCamera::frame(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect) {
    stop(); // a jump: no glide or smooth zoom carries on from where it was
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.1f);
    // The narrower of the two angles decides; the box's sphere fills most of it.
    float half = glm::radians(std::clamp(fovDegrees, 5.0f, 170.0f)) * 0.5f;
    if (aspect > 0.0f && aspect < 1.0f) half = std::atan(std::tan(half) * aspect);
    const float distance = radius / std::sin(half) * 1.15f;
    position = centre - forward() * distance;
    focus = std::clamp(distance, 0.5f, kMaxFocus);
}

void FlyCamera::frameTight(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect, float fill) {
    stop(); // a jump: no glide or smooth zoom carries on from where it was
    const glm::vec3 centre = (lo + hi) * 0.5f, fwd = forward();
    const float a = aspect > 0.0f ? aspect : 16.0f / 9.0f, limit = std::clamp(fill, 0.1f, 1.0f);
    const float tanV = std::tan(glm::radians(std::clamp(fovDegrees, 5.0f, 170.0f)) * 0.5f), tanH = tanV * a;
    const glm::vec3 r = right(), u = glm::cross(r, fwd);
    // Fits at distance d when every corner, in the camera's own axes, is inside the view's angles times `fill`.
    auto fits = [&](float d) {
        const glm::vec3 eye = centre - fwd * d;
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c = glm::vec3((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z) - eye;
            const float z = glm::dot(c, fwd);
            if (z < 0.05f || std::fabs(glm::dot(c, r)) > z * tanH * limit || std::fabs(glm::dot(c, u)) > z * tanV * limit) return false;
        }
        return true;
    };
    float nearD = 0.05f, farD = std::max(glm::length(hi - lo), 0.2f) * 4.0f;
    while (!fits(farD) && farD < kMaxFocus) farD *= 2.0f;
    for (int i = 0; i < 40; ++i) {
        const float mid = (nearD + farD) * 0.5f;
        (fits(mid) ? farD : nearD) = mid;
    }
    position = centre - fwd * farD;
    focus = std::clamp(farD, 0.5f, kMaxFocus);
}

void FlyCamera::lookDown(const glm::vec3& lo, const glm::vec3& hi, float fovDegrees, float aspect) {
    stop(); // a jump: no glide or smooth zoom carries on from where it was
    yaw = 0.0f;
    pitch = -kMaxPitch;
    const glm::vec3 size = glm::max(hi - lo, glm::vec3(0.1f));
    // The height (z on the ground) fits the vertical angle, the width (x) the horizontal one.
    const float halfV = glm::radians(std::clamp(fovDegrees, 5.0f, 170.0f)) * 0.5f;
    const float halfH = std::atan(std::tan(halfV) * (aspect > 0.0f ? aspect : 1.0f));
    const float above = std::max(size.z * 0.5f / std::tan(halfV), size.x * 0.5f / std::tan(halfH)) * 1.1f;
    const glm::vec3 centre = (lo + hi) * 0.5f;
    // Over the box's top; the ground plan (its bottom) is `above` away plus the box's height.
    focus = std::clamp(above + size.y, 0.5f, kMaxFocus);
    position = glm::vec3(centre.x, lo.y, centre.z) - forward() * focus;
}

void FlyCamera::lookAlong(const glm::vec3& dir) {
    stop(); // a jump: no glide or smooth zoom carries on from where it was
    const float len = glm::length(dir);
    if (!(len > 1e-6f)) return;
    const glm::vec3 d = dir / len;
    const glm::vec3 target = position + forward() * focus;
    if (std::fabs(d.y) < 0.999f) yaw = std::atan2(d.x, -d.z);
    else yaw = 0.0f; // top or bottom: north at the top of the picture
    pitch = std::clamp(std::asin(std::clamp(d.y, -1.0f, 1.0f)), -kMaxPitch, kMaxPitch);
    position = target - forward() * focus;
}

void FlyCamera::lookFrom(const glm::vec3& from, const glm::vec3& at) {
    stop(); // a jump: no glide or smooth zoom carries on from where it was
    const glm::vec3 d = at - from;
    const float len = glm::length(d);
    if (!(len > 1e-5f)) return;
    position = from;
    focus = std::clamp(len, 0.1f, kMaxFocus);
    const glm::vec3 n = d / len;
    if (std::fabs(n.y) < 0.999f) yaw = std::atan2(n.x, -n.z);
    else yaw = 0.0f; // straight down or up: north at the top of the picture
    pitch = std::clamp(std::asin(std::clamp(n.y, -1.0f, 1.0f)), -kMaxPitch, kMaxPitch);
}

float FlyCamera::flatBack(float focus, float fovDegrees, float flatDegrees) {
    const float wide = glm::radians(std::clamp(fovDegrees, 1.0f, 170.0f)) * 0.5f;
    const float flat = glm::radians(std::clamp(flatDegrees, 1.0f, 170.0f)) * 0.5f;
    return std::max(0.0f, focus * (std::tan(wide) / std::tan(flat) - 1.0f));
}

void FlyCamera::applyTo(Camera& c) const {
    c.position = position;
    c.target = position + forward() * focus;
    c.up = glm::vec3(0.0f, 1.0f, 0.0f);
}

int pickNearest(const Ray& ray, const std::vector<std::pair<glm::vec3, glm::vec3>>& boxes) {
    int best = -1, inside = -1;
    float bestT = std::numeric_limits<float>::max(), insideVolume = std::numeric_limits<float>::max();
    for (size_t i = 0; i < boxes.size(); ++i) {
        const auto& [lo, hi] = boxes[i];
        const float t = rayAabb(ray, lo, hi);
        if (t < 0.0f) continue;
        if (t > 0.0f) {
            if (t < bestT) {
                bestT = t;
                best = int(i);
            }
        } else {
            const glm::vec3 s = glm::max(hi - lo, glm::vec3(0.0f));
            const float volume = s.x * s.y * s.z;
            if (volume < insideVolume) {
                insideVolume = volume;
                inside = int(i);
            }
        }
    }
    return best >= 0 ? best : inside;
}

glm::mat4 directionFrame(const glm::vec3& travels, const glm::vec3& at) {
    const glm::vec3 f = glm::length(travels) > 1e-6f ? glm::normalize(travels) : glm::vec3(0.0f, -1.0f, 0.0f);
    const glm::vec3 back = -f;
    const glm::vec3 helper = std::abs(back.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(helper, back));
    const glm::vec3 y = glm::cross(back, x);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(y, 0.0f);
    m[2] = glm::vec4(back, 0.0f);
    m[3] = glm::vec4(at, 1.0f);
    return m;
}

glm::vec2 sunAnglesOf(const glm::mat4& frame) {
    glm::vec3 towards(frame[2]); // the frame's +z points back at the sun
    const float len = glm::length(towards);
    towards = len > 1e-6f ? towards / len : glm::vec3(0.0f, 1.0f, 0.0f);
    return { azimuthOf(towards), glm::degrees(std::asin(std::clamp(towards.y, -1.0f, 1.0f))) };
}

glm::vec3 sunTravelsFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, float reach) {
    const glm::vec3 oc = rayOrigin - at;
    const float b = glm::dot(oc, rayDir), c = glm::dot(oc, oc) - reach * reach, disc = b * b - c;
    glm::vec3 end;
    if (disc >= 0.0f) {
        float t = -b - std::sqrt(disc);
        if (t < 0.0f) t = -b + std::sqrt(disc); // the camera is inside the sphere: the far side
        end = t >= 0.0f ? rayOrigin + rayDir * t : at - rayDir * reach;
    } else {
        const glm::vec3 closest = rayOrigin + rayDir * std::max(-b, 0.0f), off = closest - at;
        const float len = glm::length(off);
        end = len > 1e-6f ? at + off * (reach / len) : at - rayDir * reach;
    }
    const glm::vec3 travels = at - end; // from the sun's end through `at`
    const float len = glm::length(travels);
    return len > 1e-6f ? travels / len : rayDir;
}

float spotHandleLength(float range) { return range > 0.0f ? std::clamp(range, 1.0f, 8.0f) : 3.0f; }

glm::vec3 spotAimFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, float length) {
    return -sunTravelsFromGrab(rayOrigin, rayDir, at, length); // the sun's knob is where the light comes from; a spot's, where it goes
}

float spotOuterFromGrab(const glm::vec3& rayOrigin, const glm::vec3& rayDir, const glm::vec3& at, const glm::vec3& axis, float length) {
    const float along = glm::dot(rayDir, axis);
    glm::vec3 p(0.0f);
    bool hit = false;
    if (std::abs(along) < 0.7071f) { // from the side: the plane through the axis that faces the camera
        const glm::vec3 n = glm::normalize(rayDir - axis * along);
        const float t = glm::dot(at - rayOrigin, n) / glm::dot(rayDir, n);
        if (t > 0.0f) {
            p = rayOrigin + rayDir * t;
            hit = true;
        }
    } else { // along the axis: the plane across it, at the rim
        const glm::vec3 tip = at + axis * length;
        const float t = glm::dot(tip - rayOrigin, axis) / along;
        if (t > 0.0f) {
            p = rayOrigin + rayDir * t;
            hit = true;
        }
    }
    if (!hit) { // the plane is behind the camera: the ray's nearest point to the rim's middle
        const glm::vec3 tip = at + axis * length;
        p = rayOrigin + rayDir * std::max(glm::dot(tip - rayOrigin, rayDir), 0.0f);
    }
    const glm::vec3 off = p - at;
    const float down = glm::dot(off, axis), across = glm::length(off - axis * down);
    const float degrees = glm::degrees(std::atan2(across, down)); // behind the lamp: 90 or more, the widest a spot goes
    return std::clamp(degrees, 0.5f, kSpotMaxDegrees);
}

std::vector<glm::vec3> spotRim(const glm::vec3& at, const glm::vec3& axis, float length, float degrees, int steps) {
    steps = std::max(steps, 3);
    const glm::vec3 helper = std::abs(axis.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 u = glm::normalize(glm::cross(axis, helper)), v = glm::cross(axis, u);
    const glm::vec3 middle = at + axis * length;
    const float radius = length * std::tan(glm::radians(std::clamp(degrees, 0.0f, kSpotMaxDegrees)));
    std::vector<glm::vec3> out;
    out.reserve(size_t(steps) + 1);
    for (int s = 0; s <= steps; ++s) {
        const float a = glm::two_pi<float>() * float(s % steps) / float(steps);
        out.push_back(middle + (u * std::cos(a) + v * std::sin(a)) * radius);
    }
    return out;
}

bool projectSegment(const glm::mat4& viewProj, const glm::vec4& rect, const glm::vec3& a, const glm::vec3& b, glm::vec2& outA, glm::vec2& outB) {
    glm::vec4 ca = viewProj * glm::vec4(a, 1.0f), cb = viewProj * glm::vec4(b, 1.0f);
    // Clip at w = near-ish (in front of the eye): a line half behind the camera keeps its visible half.
    constexpr float kW = 1e-3f;
    if (ca.w < kW && cb.w < kW) return false;
    if (ca.w < kW) ca = glm::mix(ca, cb, (kW - ca.w) / (cb.w - ca.w));
    else if (cb.w < kW) cb = glm::mix(cb, ca, (kW - cb.w) / (ca.w - cb.w));
    auto toPixels = [&](const glm::vec4& c) {
        const glm::vec2 ndc = glm::vec2(c) / c.w; // Vulkan: y down already
        return glm::vec2(rect.x + (ndc.x * 0.5f + 0.5f) * rect.z, rect.y + (ndc.y * 0.5f + 0.5f) * rect.w);
    };
    outA = toPixels(ca);
    outB = toPixels(cb);
    return true;
}

bool projectPoint(const glm::mat4& viewProj, const glm::vec4& rect, const glm::vec3& p, glm::vec2& out) {
    const glm::vec4 c = viewProj * glm::vec4(p, 1.0f);
    if (c.w < 1e-3f) return false;
    const glm::vec2 ndc = glm::vec2(c) / c.w;
    out = glm::vec2(rect.x + (ndc.x * 0.5f + 0.5f) * rect.z, rect.y + (ndc.y * 0.5f + 0.5f) * rect.w);
    return true;
}

const int (&boxEdges())[12][2] {
    static const int edges[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 },
                                      { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    return edges;
}

glm::vec3 boxCorner(const glm::vec3& lo, const glm::vec3& hi, int index) {
    return { (index & 1) ? hi.x : lo.x, (index & 2) ? hi.y : lo.y, (index & 4) ? hi.z : lo.z };
}

float gridStep(float heightAbove) {
    const float h = std::abs(heightAbove);
    if (!std::isfinite(h)) return 1.0f;
    float step = 1.0f;
    while (h >= step * 50.0f && step < 1e5f) step *= 10.0f;
    return step;
}

glm::vec4 viewCubeBox(const glm::vec4& rect, const glm::vec2& size, float margin, int corner) {
    const float leftX = rect.x + margin, rightX = rect.x + rect.z - margin - size.x, midX = rect.x + (rect.z - size.x) * 0.5f;
    const float topY = rect.y + margin, bottomY = rect.y + rect.w - margin - size.y, midY = rect.y + (rect.w - size.y) * 0.5f;
    switch (corner) {
    case 1: return { leftX, topY, size.x, size.y };
    case 2: return { rightX, bottomY, size.x, size.y };
    case 3: return { leftX, bottomY, size.x, size.y };
    case 4: return { leftX, midY, size.x, size.y };   // the left edge's middle
    case 5: return { midX, bottomY, size.x, size.y }; // the bottom edge's middle
    case 6: return { rightX, midY, size.x, size.y };  // the right edge's middle
    case 7: return { midX, topY, size.x, size.y };    // the top edge's middle
    default: return { rightX, topY, size.x, size.y };
    }
}

int viewCubeCorner(const glm::vec4& rect, const glm::vec2& size, float margin, const std::vector<glm::vec4>& hud, int keep) {
    auto clear = [&](int corner) {
        const glm::vec4 b = viewCubeBox(rect, size, margin, corner);
        for (const glm::vec4& h : hud)
            if (h.x < b.x + b.z && b.x < h.x + h.z && h.y < b.y + b.w && b.y < h.y + h.w) return false;
        return true;
    };
    if (keep >= 0 && keep < kViewCubePlaces && clear(keep)) return keep;
    for (int corner = 0; corner < kViewCubePlaces; ++corner)
        if (corner != keep && clear(corner)) return corner;
    return -1;
}

glm::mat4 squareScreenTurn(const glm::mat4& before, const glm::mat4& after, float degrees) {
    auto turnOf = [](const glm::mat4& m, glm::vec3& scale) {
        glm::mat3 r(m);
        for (int i = 0; i < 3; ++i) {
            scale[i] = glm::length(r[i]);
            if (scale[i] > 1e-8f) r[i] /= scale[i];
        }
        return glm::normalize(glm::quat_cast(r));
    };
    glm::vec3 scale0, scale;
    const glm::quat r0 = turnOf(before, scale0), r1 = turnOf(after, scale);
    glm::quat d = r1 * glm::inverse(r0);
    if (d.w < 0.0f) d = -d;
    const glm::vec3 v(d.x, d.y, d.z);
    const float sinHalf = glm::length(v);
    if (sinHalf < 1e-6f) return after;
    const glm::vec3 axis = v / sinHalf;
    const glm::mat3 own = glm::mat3_cast(r0);
    for (int i = 0; i < 3; ++i)
        if (std::abs(glm::dot(axis, own[i])) > 0.99999f) return after; // one of its own rings
    const float within = std::cos(glm::radians(degrees));
    for (int i = 0; i < 3; ++i) {
        if (std::abs(axis[i]) < within) continue;
        glm::vec3 square(0.0f);
        square[i] = axis[i] > 0.0f ? 1.0f : -1.0f;
        const glm::quat r = glm::angleAxis(2.0f * std::atan2(sinHalf, d.w), square) * r0;
        glm::mat4 out = glm::mat4_cast(r);
        for (int c = 0; c < 3; ++c) out[c] *= scale[c];
        out[3] = after[3];
        return out;
    }
    return after;
}

} // namespace khy::editor
