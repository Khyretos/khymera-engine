#version 450
// Credit: see src/LodChain.cpp.
// The depth prepass's fragment shader (task 148c, depth_prepass_instanced.vert):
// no colour, only the same two cuts as model_main.glsl, so the prepass never
// lays depth where the shaded pass leaves a hole: a cut-out texel (alpha under
// a half, unless the material is opaque) and the pixels a LOD cross-fade gives
// to the other level (the 4x4 Bayer pattern of kke::lodDitherThreshold).
layout(location = 5) in vec2 fragUV;
layout(location = 8) flat in vec2 fragKeep;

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
    if (pc.emissive.w < 0.5 && texture(albedoTexture, fragUV).a < 0.5) discard;
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    float keepTop = fragKeep.y > 3.0 ? fragKeep.y - 4.0 : fragKeep.y; // kke::lodKeepNoCutout's mark comes off
    if (lodDither < fragKeep.x || lodDither >= keepTop) discard;
}
