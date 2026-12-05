#version 450
#extension GL_GOOGLE_include_directive : require
// Grass blades (khy::GrassField, grass.vert): lit like the ground they stand on (the terrain's toon bands), the
// blade's own round normal near, the ground's further off (Ghost of Tsushima blends toward the clump's normal far
// away so a field doesn't sparkle), darker at the root, and the sun through it from behind.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec3 fragGroundNormal;
layout(location = 5) in vec2 fragAlong;
layout(location = 0) out vec4 outColor;

#define KHY_TOON_KIND 1
#include "pbr_common.glsl"

layout(push_constant) uniform GrassPush {
    vec4 shape;
    vec4 motion;  // tilt, wind amount, translucency, roughness
    vec4 wind;
    vec4 root;
    vec4 tip;
    vec4 dry;
    vec4 push[2];
} pc;

void main() {
    vec3 n = normalize(fragNormalWorld);
    if (!gl_FrontFacing) n = -n;
    vec3 g = normalize(fragGroundNormal);
    // Toward the ground's normal with distance, and always a little: blades in a field light together.
    float far = clamp(fragAlong.y / 25.0, 0.0, 1.0);
    vec3 N = normalize(mix(n, g, mix(0.35, 0.85, far)));
    vec3 albedo = srgbToLinear(fragColor);
    float t = fragAlong.x;
    albedo *= mix(0.5, 1.0, smoothstep(0.0, 0.6, t)); // light reaches the roots through the other blades
    vec3 lit = shadeSurface(albedo, vec2(0.0, pc.motion.w), N, fragPosWorld, fragPosLightSpace);
    // The sun through the blade, seen against it.
    if (lighting.lights[0].colorIntensity.a > 0.0 && lighting.lights[0].directionOrPosition.w < 0.5) {
        vec3 L = normalize(-lighting.lights[0].directionOrPosition.xyz);
        vec3 V = normalize(lighting.cameraPos.xyz - fragPosWorld);
        float back = pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * smoothstep(0.1, 1.0, t);
        float shadow = lighting.ambient.a > 0.5 ? computeShadow(fragPosLightSpace) : 1.0;
        lit += albedo * lighting.lights[0].colorIntensity.rgb * lighting.lights[0].colorIntensity.a * back * shadow * pc.motion.z * 0.25;
    }
    outColor = vec4(lit, reflectionMark(pc.motion.w));
}
