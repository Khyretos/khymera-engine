#ifndef KKE_EFFECT_TRAIL_GLSL
#define KKE_EFFECT_TRAIL_GLSL
// A trail's strip (ENG-F11, kke::ParticleEffects): one corner of a piece of a
// camera-facing ribbon between two points, each with its own direction (so
// neighbouring pieces meet without a gap), width, colour and opacity.
// Shared by effect_trail.vert (CPU particles: the pieces are built on the CPU)
// and effect_trail_gpu.vert (GPU particles: worked out from the motion).
// Needs lighting_ubo.glsl.

layout(location = 0) out vec3 fragColor;
layout(location = 1) out float fragAlpha;
layout(location = 2) out float fragAcross; // -1..1 over the width

// `end` 0: the corner is on point a, 1: on b; `side` -1 or 1.
void trailCorner(vec3 a, vec3 b, vec3 dirA, vec3 dirB, float widthA, float widthB, vec4 colorA, vec4 colorB, float end, float side) {
    vec3 p = end < 0.5 ? a : b;
    vec3 dir = end < 0.5 ? dirA : dirB;
    float width = end < 0.5 ? widthA : widthB;
    vec3 toCam = normalize(lighting.cameraPos.xyz - p);
    vec3 across = cross(dir, toCam);
    float l = length(across);
    across = l > 1e-5 ? across / l : normalize(cross(abs(toCam.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), toCam));
    gl_Position = lighting.viewProj * vec4(p + across * side * width, 1.0);
    vec4 c = end < 0.5 ? colorA : colorB;
    fragColor = c.rgb;
    fragAlpha = c.a;
    fragAcross = side;
}

// See-through trails (smoke, flakes) take their colour as sRGB albedo, lit
// simply: the fill light and a share of the sun.
vec3 trailLit(vec3 albedoSrgb) {
    vec3 albedo = pow(max(albedoSrgb, vec3(0.0)), vec3(2.2));
    vec3 sun = lighting.lights[0].colorIntensity.rgb * max(lighting.lights[0].colorIntensity.a, 0.0);
    return albedo * (lighting.ambient.rgb + 0.35 * sun);
}

#endif
