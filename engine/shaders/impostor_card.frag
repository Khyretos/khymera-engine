#version 450
// Credit: see src/LodChain.cpp.
#extension GL_GOOGLE_include_directive : require
// Impostors (ENG-F62): the baked view's colour and coverage (set 2 binding 0)
// and model-space normal (binding 1), lit with the same PBR as model.frag.

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragPosWorld;
layout(location = 2) in vec4 fragPosLightSpace;
layout(location = 3) in vec2 fragUV;
layout(location = 4) flat in vec2 fragKeep;
layout(location = 5) flat in vec3 fragAxisX;
layout(location = 6) flat in vec3 fragAxisY;
layout(location = 7) flat in vec3 fragAxisZ;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D albedoTexture;
layout(set = 2, binding = 1) uniform sampler2D normalTexture;

layout(push_constant) uniform PushConstants {
    mat4 card;
    vec4 material;
    vec4 tint;
    vec4 keep;
} pc;

#include "pbr_common.glsl"

// The cross-fade's pattern, as model.frag (kke::lodDitherThreshold).
float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

void main() {
    vec4 texel = texture(albedoTexture, fragUV);
    vec3 n = texture(normalTexture, fragUV).xyz * 2.0 - 1.0;
    if (texel.a < 0.5) discard; // outside the model's outline in this view
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    if (lodDither < fragKeep.x || lodDither >= fragKeep.y) discard;
    vec3 N = normalize(fragAxisX * n.x + fragAxisY * n.y + fragAxisZ * n.z);
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    outColor = vec4(shadeSurface(albedo, pc.material.xy, N, fragPosWorld, fragPosLightSpace), reflectionMark(pc.material.y));
}
