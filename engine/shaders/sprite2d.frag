#version 450
// Per-pixel 2D lighting (ENG-F19): ambient plus every 2D light, falling off
// smoothly to nothing at its radius; with a normal map, bumps facing a light
// are brighter and those facing away darker (a flat normal lights as a
// sprite without one). The CPU mirror is khy::Light2D::lightAt.
layout(location = 0) in vec2 fragUv;
layout(location = 1) in vec4 fragColor;
layout(location = 2) in vec2 fragWorld;
layout(location = 3) in vec4 fragAxes;
layout(location = 4) flat in int fragMode;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D atlas;
layout(set = 0, binding = 1) uniform sampler2D normals; // tangent space, +y up the image (OpenGL style)
const int kMaxLights = 64;
layout(set = 1, binding = 0) uniform Lights {
    vec4 ambient;                // rgb; w: how many lights
    vec4 lights[kMaxLights * 3]; // [3i]: position xy, radius, height; [3i+1]: colour x intensity; [3i+2]: shadow map + 1 (0: none), shadow depth
} L;
// Shadows (khy::ShadowMap2D): per shadowed light, the distance to the first
// occluder in each of kBins directions around it.
const int kBins = 512;
#ifdef KHY_GL_TIER
// GLES 3.0 has no storage buffers: the same floats in an RGBA16F image,
// kBins / 4 texels a row, one row per shadowed light.
layout(set = 1, binding = 1) uniform sampler2D shadowImage;
float shadowAt(int map, int bin) {
    return texelFetch(shadowImage, ivec2(bin / 4, map), 0)[bin % 4];
}
#else
layout(std430, set = 1, binding = 1) readonly buffer Shadows { float shadowDistance[]; };
float shadowAt(int map, int bin) {
    return shadowDistance[map * kBins + bin];
}
#endif

float visibility(int map, vec2 d, float dist, float depth) {
    float ang = atan(d.y, d.x);
    if (ang < 0.0) ang += 6.28318530718;
    const float f = ang / 6.28318530718 * float(kBins) - 0.5;
    const float fl = floor(f);
    const int i0 = (int(fl) % kBins + kBins) % kBins, i1 = (i0 + 1) % kBins;
    const float v0 = dist <= shadowAt(map, i0) + depth ? 1.0 : 0.0;
    const float v1 = dist <= shadowAt(map, i1) + depth ? 1.0 : 0.0;
    return mix(v0, v1, f - fl);
}
// As the UI's (khy::RmlVulkanRenderInterface): a UNORM target is written sRGB-encoded.
layout(constant_id = 0) const bool kTargetEncoded = false;

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    vec4 c = texture(atlas, fragUv) * fragColor; // the atlas is sRGB: sampled linear
    if (c.a < 0.004) discard;
    if (fragMode > 0) {
        vec3 n = vec3(0.0, 0.0, 1.0);
        if (fragMode == 2) {
            vec3 t = texture(normals, fragUv).xyz * 2.0 - 1.0;
            n = normalize(vec3(t.x * fragAxes.xy + t.y * fragAxes.zw, max(t.z, 0.0)) + vec3(0.0, 0.0, 1e-4));
        }
        vec3 light = L.ambient.rgb;
        const int count = min(int(L.ambient.w + 0.5), kMaxLights);
        for (int i = 0; i < count; ++i) {
            const vec4 p = L.lights[3 * i];
            const vec2 d = p.xy - fragWorld;
            const float t = length(d) / max(p.z, 1e-3);
            float w = clamp(1.0 - t * t, 0.0, 1.0);
            w *= w;
            if (fragMode == 2) {
                const vec3 dir = normalize(vec3(d, max(p.w, 1e-3)));
                w *= max(dot(n, dir), 0.0) / max(dir.z, 0.25);
            }
            const vec4 shadow = L.lights[3 * i + 2];
            const int map = int(shadow.x + 0.5) - 1;
            if (map >= 0 && w > 0.0) w *= visibility(map, -d, length(d), shadow.y);
            light += L.lights[3 * i + 1].rgb * w;
        }
        c.rgb *= light;
    }
    outColor = kTargetEncoded ? vec4(linearToSrgb(max(c.rgb, vec3(0.0))), c.a) : c;
}
