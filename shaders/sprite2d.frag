#version 450
// Per-pixel 2D lighting (ENG-F19): ambient plus every 2D light, falling off
// smoothly to nothing at its radius; with a normal map, bumps facing a light
// are brighter and those facing away darker (a flat normal lights as a
// sprite without one). The CPU mirror is kke::Light2D::lightAt.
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
    vec4 lights[kMaxLights * 2]; // [2i]: position xy, radius, height; [2i+1]: colour x intensity
} L;
// As the UI's (kke::RmlVulkanRenderInterface): a UNORM target is written sRGB-encoded.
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
            const vec4 p = L.lights[2 * i];
            const vec2 d = p.xy - fragWorld;
            const float t = length(d) / max(p.z, 1e-3);
            float w = clamp(1.0 - t * t, 0.0, 1.0);
            w *= w;
            if (fragMode == 2) {
                const vec3 dir = normalize(vec3(d, max(p.w, 1e-3)));
                w *= max(dot(n, dir), 0.0) / max(dir.z, 0.25);
            }
            light += L.lights[2 * i + 1].rgb * w;
        }
        c.rgb *= light;
    }
    outColor = kTargetEncoded ? vec4(linearToSrgb(max(c.rgb, vec3(0.0))), c.a) : c;
}
