#include "kke/GunAim.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

glm::vec3 barrelDirection(const glm::mat4& gun, const glm::vec3& forwardLocal) {
    const glm::vec3 d = glm::mat3(gun) * forwardLocal;
    const float len = glm::length(d);
    return len > 1e-9f ? d / len : glm::vec3(0.0f, 0.0f, -1.0f);
}

float barrelOffTarget(const glm::mat4& gun, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal, const glm::vec3& target) {
    const glm::vec3 muzzle = glm::vec3(gun * glm::vec4(muzzleLocal, 1.0f));
    const glm::vec3 to = target - muzzle;
    const float len = glm::length(to);
    if (len < 1e-4f) return 0.0f;
    const float c = std::clamp(glm::dot(barrelDirection(gun, forwardLocal), to / len), -1.0f, 1.0f);
    return glm::degrees(std::acos(c));
}

glm::mat4 pointGunAt(const glm::mat4& gun, const glm::vec3& pivotLocal, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal,
                     const glm::vec3& target, float weight, float maxTurnDegrees) {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    if (w <= 0.0f) return gun;
    const glm::vec3 pivot = glm::vec3(gun * glm::vec4(pivotLocal, 1.0f));
    if (glm::length(target - pivot) < 0.05f) return gun;
    // The barrel sits off the grip (above it, a few cm): turning about the
    // grip moves the muzzle too, so turn the barrel onto the muzzle-to-target
    // line a few times over. Each pass leaves about (muzzle off the grip /
    // distance) of the error: 0.3 for a rifle at 2 m, so ten passes are well
    // under 0.01 degree; far targets settle in two or three.
    glm::quat total(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 muzzle0 = glm::vec3(gun * glm::vec4(muzzleLocal, 1.0f)) - pivot;
    const glm::vec3 barrel0 = barrelDirection(gun, forwardLocal);
    for (int pass = 0; pass < 10; ++pass) {
        const glm::vec3 muzzle = pivot + total * muzzle0;
        const glm::vec3 barrel = total * barrel0;
        const glm::vec3 to = target - muzzle;
        const float len = glm::length(to);
        if (len < 1e-4f) break;
        const glm::vec3 want = to / len;
        const float c = std::clamp(glm::dot(barrel, want), -1.0f, 1.0f);
        if (c > 0.99999999f) break;
        glm::vec3 axis = glm::cross(barrel, want);
        if (glm::length(axis) < 1e-7f) break; // straight behind: no shortest turn
        total = glm::angleAxis(std::acos(c), glm::normalize(axis)) * total;
    }
    float angle = glm::angle(total);
    if (angle < 1e-6f) return gun;
    const glm::vec3 axis = glm::axis(total);
    angle = std::min(angle, glm::radians(std::max(0.0f, maxTurnDegrees))) * w;
    const glm::mat4 turn = glm::translate(glm::mat4(1.0f), pivot) * glm::mat4_cast(glm::angleAxis(angle, axis)) * glm::translate(glm::mat4(1.0f), -pivot);
    return turn * gun;
}

} // namespace kke
