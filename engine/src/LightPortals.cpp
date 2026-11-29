#include "khy/LightPortals.h"

#include "khy/Sky.h"

#include <algorithm>
#include <cmath>

namespace khy {

float portalFormFactor(const LightPortal& portal, const glm::vec3& p, const glm::vec3& n) {
    // Only the room's side sees it.
    if (glm::dot(p - portal.center, portal.normal) <= 1e-4f) return 0.0f;
    const glm::vec3 corners[4] = { portal.center - portal.halfU - portal.halfV, portal.center + portal.halfU - portal.halfV,
                                   portal.center + portal.halfU + portal.halfV, portal.center - portal.halfU + portal.halfV };
    // Lambert's polygon formula: the edges' angles about p, each along the
    // normal of the plane through p and that edge (the vector form factor).
    glm::vec3 r[4];
    for (int i = 0; i < 4; ++i) r[i] = glm::normalize(corners[i] - p);
    glm::vec3 phi(0.0f);
    for (int i = 0; i < 4; ++i) {
        const glm::vec3& a = r[i];
        const glm::vec3& b = r[(i + 1) % 4];
        const glm::vec3 c = glm::cross(a, b);
        const float len = glm::length(c);
        if (len < 1e-7f) continue;
        phi += (c / len) * std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f));
    }
    phi /= 2.0f * 3.14159265358979f;
    if (glm::dot(phi, portal.center - p) < 0.0f) phi = -phi; // the winding as seen from p
    return std::clamp(glm::dot(phi, n), 0.0f, 1.0f);
}

glm::vec3 portalIrradiance(const LightPortal& portal, const glm::vec3& p, const glm::vec3& n, const SkySH& sky) {
    const float f = portalFormFactor(portal, p, n);
    if (f <= 0.0f) return glm::vec3(0.0f);
    const glm::vec3 out = glm::normalize(portal.center - p); // looking out through it
    return sky.irradiance(out) * portal.tint * (portal.intensity * f);
}

glm::vec3 ambientWithPortals(const LightPortals& set, const glm::vec3& p, const glm::vec3& n, const SkySH& sky) {
    glm::vec3 light(0.0f);
    bool inside = false;
    for (const LightPortal& portal : set.portals) {
        // A little past the box, as the shader: the room's own walls lie on its faces.
        if (glm::any(glm::lessThan(p, portal.roomMin - 0.1f)) || glm::any(glm::greaterThan(p, portal.roomMax + 0.1f))) continue;
        inside = true;
        light += portalIrradiance(portal, p, n, sky);
    }
    return inside ? sky.irradiance(n) * set.leak + light : sky.irradiance(n);
}

} // namespace khy
