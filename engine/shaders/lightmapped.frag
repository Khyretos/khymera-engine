#version 450
#extension GL_GOOGLE_include_directive : require
// glow.frag's lighting for a still mesh with a baked lightmap (task 87, docs/LIGHTMAPS.md): the vertices' uv is their
// place in the mask (khy::writeLightmaskPng), bound as set 2 where a picture would be. Red: the share of the sun's
// disc the spot sees; green: the share of the sky. Used with cube.vert by khy::DynamicMeshRenderer::setLightmap. No
// glow and no picture (the uv is the lightmap's).
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D lightmask;

#include "pbr_common.glsl"
#include "camera_cutout.glsl"

void main() {
    // metallic over 1.5: a draw on a layer the see-through may hide (khy::Lighting::kSeeThroughMark); the mark comes off.
    // The uv is the lightmap's here, so no script body's fade share rides on it (vec2(0): the plain cover).
    bool mayHide = fragMetallicRoughness.x > 1.5;
    vec2 metallicRoughness = mayHide ? fragMetallicRoughness - vec2(2.0, 0.0) : fragMetallicRoughness;
    vec2 baked = texture(lightmask, fragUV).rg; // before the discard: implicit derivatives
    if (mayHide && cameraFadeCover(fragPosWorld, vec2(0.0)) < kCutoutOpaque) discard;
    bakedSun = baked.r;
    bakedSky = baked.g;
    vec3 lit = shadeSurface(srgbToLinear(fragColor), metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace);
    outColor = vec4(lit, reflectionMark(metallicRoughness.y));
}
