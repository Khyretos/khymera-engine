#version 450
// Credit: see src/LodChain.cpp.
// The depth prepass's fragment shader (task 148c, depth_prepass_instanced.vert):
// no colour, only the same two cuts as model_main.glsl, so the prepass never
// lays depth where the shaded pass leaves a hole: a cut-out texel (alpha under
// a half, unless the material is opaque) and the pixels a LOD cross-fade gives
// to the other level (the 4x4 Bayer pattern of khy::lodDitherThreshold). A cut-out card covers a share of each pixel's
// samples (alpha to coverage, the same arithmetic as model_main.glsl), so depth lands only on the samples the shaded pass draws.
layout(location = 2) in vec3 fragPosWorld;
layout(location = 5) in vec2 fragUV;
layout(location = 8) flat in vec2 fragKeep;

#extension GL_GOOGLE_include_directive : require
#include "lighting_ubo.glsl"
#include "camera_cutout.glsl"

layout(constant_id = 254) const int kDebug = 0; // as model_main.glsl: bit 8 = hashed alpha (PF10)
layout(constant_id = 255) const int kSamples = 1; // the pipeline's sample count (VulkanGpuDevice::createGraphicsPipeline)
layout(set = 2, binding = 0) uniform sampler2D albedoTexture;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 material;
    vec4 tint;
    vec4 keep;
    vec4 emissive; // w = 1: opaque (nothing cut by alpha)
} pc;

float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

void main() {
    int sampleKeep = gl_SampleMaskIn[0];
    // The camera's see-through, as model_main.glsl: without it here the prepass laid the hidden wall's depth and the
    // shaded pass left the sky where it was (Kees 2026-11-26 13:01: a parachute behind it cut off "as if the sky is
    // cutting it off"). A copy on a see-through layer has keep.y under 3 (khy::lodKeepNoCutout adds 4 to the rest).
    if (fragKeep.y < 3.0 && !cameraFadeOn()) { // the camera fade never cuts a copy (camera_cutout.glsl)
        sampleKeep = cameraCutoutSamples(cameraCutoutCover(fragPosWorld), kSamples, sampleKeep);
        if (sampleKeep == 0) discard;
    }
    if (pc.emissive.w < 0.5 && (kDebug & 8) != 0 && kSamples == 1) {
        // PF10 hashed alpha: the same threshold as model_main.glsl, so both passes keep the same pixels.
        float thr = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        if (texture(albedoTexture, fragUV).a <= thr) discard;
    } else if (pc.emissive.w < 0.5) {
        float alpha = texture(albedoTexture, fragUV).a;
        float a = clamp((alpha - 0.5) / max(fwidth(alpha), 1e-3) + 0.5, 0.0, 1.0);
        int samples = clamp(kSamples, 1, 16);
        int covered = int(floor(a * float(samples) + 0.5));
        if (covered == 0) discard;
        uint fullMask = (1u << uint(samples)) - 1u;
        uint mask = (1u << uint(covered)) - 1u;
        uint turn = uint((int(gl_FragCoord.x) ^ (int(gl_FragCoord.y) * 3)) & (samples - 1));
        mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
        sampleKeep &= int(mask);
        if (sampleKeep == 0) discard;
    }
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    float keepTop = fragKeep.y > 3.0 ? fragKeep.y - 4.0 : fragKeep.y; // khy::lodKeepNoCutout's mark comes off
    if (fragKeep.y > 7.0) { // a see-through copy: the same samples as model_main.glsl
        float fade = fragKeep.y - 8.0;
        int samples = clamp(kSamples, 1, 16);
        keepTop = samples == 1 ? fade : 2.0;
        if (samples > 1 && fade < 1.0) {
            int covered = fade <= 0.0 ? 0 : clamp(int(floor(fade * float(samples) + 0.5)), 1, samples - 1);
            if (covered <= 0) discard;
            uint fullMask = (1u << uint(samples)) - 1u;
            uint mask = (1u << uint(covered)) - 1u;
            uint turn = uint((int(gl_FragCoord.x) ^ (int(gl_FragCoord.y) * 3)) & (samples - 1));
            mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
            sampleKeep &= int(mask);
            if (sampleKeep == 0) discard;
        }
    }
    if (lodDither < fragKeep.x || lodDither >= keepTop) discard;
    gl_SampleMask[0] = sampleKeep & gl_SampleMaskIn[0];
}
