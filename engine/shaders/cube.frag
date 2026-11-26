#version 450

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#extension GL_GOOGLE_include_directive : require

// Set 2: the material's own albedo texture -- see kke::Texture and
// kke::Application's own default 1x1 white texture (bound here for
// any object that doesn't have a real one of its own), multiplied
// into the vertex color: white * color = color.
layout(set = 2, binding = 0) uniform sampler2D albedoTexture;

#include "pbr_common.glsl"
#include "camera_cutout.glsl"

#ifndef KKE_GL_TIER
layout(constant_id = 255) const int kSamples = 1; // the pipeline's sample count (VulkanGpuDevice::createGraphicsPipeline)
#endif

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
    // Albedo textures are VK_FORMAT_R8G8B8A8_SRGB, so sampling already
    // returns linear values; vertex colors need converting here.
    vec3 albedo = srgbToLinear(fragColor) * texture(albedoTexture, fragUV).rgb;
    outColor = vec4(shadeSurface(albedo, metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace), reflectionMark(metallicRoughness.y));
}
