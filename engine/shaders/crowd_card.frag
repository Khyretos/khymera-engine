#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (khy::BigCrowdModule): a far person's card. Its pixels hold the
// body's surface UV and normal (khy::bakeCrowdBody), so the colour comes from
// the person's own variant layer and the light from the same PBR as the mesh.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragPosWorld;
layout(location = 2) in vec4 fragPosLightSpace;
layout(location = 3) in vec2 fragUV;
layout(location = 4) flat in vec2 fragLayers;
layout(location = 5) flat in vec3 fragAxisX;
layout(location = 6) flat in vec3 fragAxisZ;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2DArray albedoLayers;
layout(set = 2, binding = 5) uniform sampler2DArray cardNormals;
layout(set = 2, binding = 6) uniform sampler2DArray cardUvs;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 material;
    vec4 tint;
    vec4 keep;
    vec4 emissive;
} pc;

#define WEATHER_SNOW_SCALE 0.0 // no snow on people
#include "pbr_common.glsl"

void main() {
    // Packed values: read whole texels, never filtered.
    ivec2 size = textureSize(cardNormals, 0).xy;
    ivec3 t = ivec3(clamp(ivec2(fragUV * vec2(size)), ivec2(0), size - 1), int(fragLayers.x + 0.5));
    vec4 n = texelFetch(cardNormals, t, 0);
    if (n.a < 0.5) discard; // outside the body's outline in this view
    vec4 u = texelFetch(cardUvs, t, 0) * 255.0;
    vec2 uv = vec2(u.r * 256.0 + u.g, u.b * 256.0 + u.a) / 65535.0;
    vec3 texel = textureLod(albedoLayers, vec3(uv, fragLayers.y), 1.0).rgb;
    vec3 m = n.xyz * 2.0 - 1.0;
    vec3 N = normalize(fragAxisX * m.x + vec3(0.0, 1.0, 0.0) * m.y + fragAxisZ * m.z);
    vec3 albedo = srgbToLinear(fragColor) * texel;
    outColor = vec4(shadeSurface(albedo, pc.material.xy, N, fragPosWorld, fragPosLightSpace), reflectionMark(pc.material.y));
}
