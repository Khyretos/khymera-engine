#version 450
#extension GL_GOOGLE_include_directive : require
// cube.frag's lighting plus incandescence: uv.x = glow 0..1 (e.g. how
// close a melting solid is to its melting point). Used with cube.vert by
// kke::DynamicMeshRenderer.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"
#include "camera_cutout.glsl"

#ifndef KKE_GL_TIER
layout(constant_id = 255) const int kSamples = 1; // the pipeline's sample count (VulkanGpuDevice::createGraphicsPipeline)
#endif
#include "glow.glsl"

void main() {
    // metallic over 1.5: a draw on a layer the see-through may hide (kke::Lighting::kSeeThroughMark); the mark comes off
    bool mayHide = fragMetallicRoughness.x > 1.5;
    vec2 metallicRoughness = mayHide ? fragMetallicRoughness - vec2(2.0, 0.0) : fragMetallicRoughness;
    // the camera's see-through (camera_cutout.glsl): a share of the samples, smooth (the screen-door pattern without MSAA)
#ifndef KKE_GL_TIER
    int sampleKeep = gl_SampleMaskIn[0];
    if (mayHide) {
        sampleKeep = cameraCutoutSamples(cameraCutoutCover(fragPosWorld), kSamples, sampleKeep);
        if (sampleKeep == 0) discard;
    }
    gl_SampleMask[0] = sampleKeep;
#else
    if (mayHide && cameraCutout(fragPosWorld)) discard;
#endif
    vec3 lit = shadeSurface(srgbToLinear(fragColor), metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace);
    outColor = vec4(lit + glowColor(fragUV.x), reflectionMark(metallicRoughness.y));
}
