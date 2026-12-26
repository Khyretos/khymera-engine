# khy/SpotLight.h

Spot lights (G837): a lamp that shines in a cone round the way it points (a street lamp's pool, a headlamp, a stage light). The cone's soft edge in the one form the CPU (khy::Light::falloffAt, the light probes) and every lit shader (lighting_ubo.glsl spotShare, the many lights) share.

- `inline glm::vec4 spotCone(const glm::vec3& axis, float innerDegrees, float outerDegrees)`: A cone as the shaders take it: xyz = the axis (unit, the way the light points) times 1 / (cos inner - cos outer), w = -cos outer times the same. Full light within `innerDegrees` of the axis, none past `outerDegrees` (both from the axis). outerDegrees <= 0: no cone, (0, 0, 0, 1), which lets everything through. An inner past the outer is taken as a hard edge just inside it; a zero axis points down.
- `inline float spotShare(const glm::vec4& cone, const glm::vec3& towards)`: The share of a spot's light that goes along `towards` (unit, from the light to the lit point): 1 inside the inner cone, 0 past the outer one, smooth between (the clamped scale and offset, squared). 1 for (0, 0, 0, 1). The shaders compute the same (lighting_ubo.glsl spotShare, pbr_common.glsl's many lights).
