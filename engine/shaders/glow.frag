#version 450
#extension GL_GOOGLE_include_directive : require
// cube.frag's lighting plus incandescence: uv.x = glow 0..1 (e.g. how
// close a melting solid is to its melting point). Used with cube.vert by
// khy::DynamicMeshRenderer.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"
#include "camera_cutout.glsl"
#include "glow.glsl"

void main() {
    // metallic over 1.5: a draw on a layer the see-through may hide (khy::Lighting::kSeeThroughMark); the mark comes off
    bool mayHide = fragMetallicRoughness.x > 1.5;
    vec2 metallicRoughness = mayHide ? fragMetallicRoughness - vec2(2.0, 0.0) : fragMetallicRoughness;
    // the camera's see-through (camera_cutout.glsl): anything not all there is blended in after (see_through_fade.frag)
    // A script body eases in and out of it (cameraFadeShare: its uv.y; uv.x stays the glow).
    if (mayHide && mix(1.0, cameraCutoutCover(fragPosWorld), cameraFadeShare(fragUV)) < kCutoutOpaque) discard;
    vec3 lit = shadeSurface(srgbToLinear(fragColor), metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace);
    outColor = vec4(lit + glowColor(fragUV.x), reflectionMark(metallicRoughness.y));
}
