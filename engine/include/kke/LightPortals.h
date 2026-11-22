#pragma once

#include <glm/glm.hpp>

#include <vector>

namespace kke {

struct SkySH;

// Light portals (ENG-F17, docs/RENDERING_PRINCIPLES.md "Light portals"):
// windows and doorways that let the sky into a room. Inside a portal's room
// box the sky's ambient is replaced by what comes in through the room's
// portals (plus a little left over, `leak`), so a room is dim except where
// its windows face, and that light follows the sky live: the time of day,
// a mood change, nothing to bake (light probes, ENG-F15, bake the same idea
// but not as it changes). Each portal is a rectangle of the sky's radiance
// seen through it; a surface gets its exact diffuse share (the rectangle's
// form factor), so walls beside a window stay darker than the floor in
// front of it. No shadows inside the room: a portal lights all of its box.
struct LightPortal {
    glm::vec3 center{0.0f};
    glm::vec3 halfU{0.5f, 0.0f, 0.0f}; // half the rectangle along its width (world)
    glm::vec3 halfV{0.0f, 0.5f, 0.0f}; // half along its height
    glm::vec3 normal{0.0f, 0.0f, 1.0f}; // into the room
    glm::vec3 roomMin{-1.0f}, roomMax{1.0f};
    glm::vec3 tint{1.0f};
    float intensity = 1.0f;
    int id = 0; // who placed it (Lua portal.add)
};

// Windows and doorways that let light in, up to a limit.
struct LightPortals {
    static constexpr int kMax = 8;
    std::vector<LightPortal> portals;
    float leak = 0.15f; // the share of the open sky's ambient left inside a portal room (light bounced about it)
};

// The diffuse light (over pi, as SkySH::irradiance) the portal sends to a
// surface at p facing n: its form factor times the sky's radiance along the
// way out through it. 0 behind the portal or facing away from it.
glm::vec3 portalIrradiance(const LightPortal& portal, const glm::vec3& p, const glm::vec3& n, const SkySH& sky);
// The rectangle's form factor seen from p facing n (0..1): the share of a
// surface's light it fills.
float portalFormFactor(const LightPortal& portal, const glm::vec3& p, const glm::vec3& n);
// The ambient at p facing n with these portals: inside any portal's room,
// leak * the sky's plus every portal of that point; elsewhere the sky's.
glm::vec3 ambientWithPortals(const LightPortals& set, const glm::vec3& p, const glm::vec3& n, const SkySH& sky);

} // namespace kke
