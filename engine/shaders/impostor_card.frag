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
layout(location = 8) in vec2 fragLocal0;
layout(location = 9) in vec2 fragLocal1;
layout(location = 10) in vec2 fragLocal2;
layout(location = 11) flat in vec3 fragWeights;
layout(location = 12) flat in ivec4 fragFrames01;
layout(location = 13) flat in ivec2 fragFrame2;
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

// The cross-fade's pattern, as model.frag (khy::lodDitherThreshold).
float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

// G894: one frame's picture at a point on it (-1..1); nothing outside its square (the atlas' next frame is there).
void readFrame(ivec2 f, vec2 local, float frames, float weight, inout vec4 colour, inout vec3 normal, inout float cover) {
    if (weight <= 0.0 || abs(local.x) > 1.0 || abs(local.y) > 1.0) return;
    vec2 uv = (vec2(f) + vec2(local.x * 0.5 + 0.5, 0.5 - local.y * 0.5)) / frames;
    vec4 a = texture(albedoTexture, uv);
    float wa = weight * a.a;
    colour.rgb += a.rgb * wa;
    normal += (texture(normalTexture, uv).xyz * 2.0 - 1.0) * wa;
    cover += wa;
}

void main() {
    vec4 texel;
    vec3 n;
    if (pc.card[1].y > 0.5) {
        // Three frames, each where this point falls on it, weighted by how near its view is (G894).
        float frames = pc.card[1].x;
        vec4 colour = vec4(0.0);
        vec3 normal = vec3(0.0);
        float cover = 0.0;
        readFrame(fragFrames01.xy, fragLocal0, frames, fragWeights.x, colour, normal, cover);
        readFrame(fragFrames01.zw, fragLocal1, frames, fragWeights.y, colour, normal, cover);
        readFrame(fragFrame2, fragLocal2, frames, fragWeights.z, colour, normal, cover);
        if (cover < 0.5 * (fragWeights.x + fragWeights.y + fragWeights.z)) discard; // outside the blended outline
        texel = vec4(colour.rgb / cover, 1.0);
        n = normal / cover;
    } else {
        texel = texture(albedoTexture, fragUV);
        n = texture(normalTexture, fragUV).xyz * 2.0 - 1.0;
        if (texel.a < 0.5) discard; // outside the model's outline in this view
    }
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    if (lodDither < fragKeep.x || lodDither >= fragKeep.y) discard;
    vec3 N = normalize(fragAxisX * n.x + fragAxisY * n.y + fragAxisZ * n.z);
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    outColor = vec4(shadeSurface(albedo, pc.material.xy, N, fragPosWorld, fragPosLightSpace), reflectionMark(pc.material.y));
}
