#pragma once
// Spot lights (G837): a lamp that shines in a cone round the way it points (a street lamp's pool, a
// headlamp, a stage light). The cone's soft edge in the one form the CPU (khy::Light::falloffAt, the
// light probes) and every lit shader (lighting_ubo.glsl spotShare, the many lights) share.
//
// Credit: Lagarde and de Rousiers 2014, "Moving Frostbite to Physically Based Rendering 3.0" (SIGGRAPH
// course notes), section 4.7.1: a spot's angle fade as one scale and one offset on the cosine, squared.

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

// The widest a spot's cone may be, in degrees from its axis (half the full angle): wider is a point light's job.
inline constexpr float kSpotMaxDegrees = 89.0f;

// A cone as the shaders take it: xyz = the axis (unit, the way the light points) times 1 / (cos inner - cos outer),
// w = -cos outer times the same. Full light within `innerDegrees` of the axis, none past `outerDegrees` (both from
// the axis). outerDegrees <= 0: no cone, (0, 0, 0, 1), which lets everything through. An inner past the outer is
// taken as a hard edge just inside it; a zero axis points down.
inline glm::vec4 spotCone(const glm::vec3& axis, float innerDegrees, float outerDegrees) {
    if (!(outerDegrees > 0.0f)) return glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const float outer = std::clamp(outerDegrees, 0.5f, kSpotMaxDegrees);
    const float inner = std::clamp(innerDegrees, 0.0f, outer - 0.25f);
    const float cosOuter = std::cos(glm::radians(outer)), cosInner = std::cos(glm::radians(inner));
    const float scale = 1.0f / std::max(cosInner - cosOuter, 1e-4f);
    const float len = glm::length(axis);
    const glm::vec3 dir = len > 1e-6f ? axis / len : glm::vec3(0.0f, -1.0f, 0.0f);
    return glm::vec4(dir * scale, -cosOuter * scale);
}

// The share of a spot's light that goes along `towards` (unit, from the light to the lit point): 1 inside the
// inner cone, 0 past the outer one, smooth between (the clamped scale and offset, squared). 1 for (0, 0, 0, 1).
// The shaders compute the same (lighting_ubo.glsl spotShare, pbr_common.glsl's many lights).
inline float spotShare(const glm::vec4& cone, const glm::vec3& towards) {
    const float t = std::clamp(glm::dot(towards, glm::vec3(cone)) + cone.w, 0.0f, 1.0f);
    return t * t;
}

} // namespace khy
