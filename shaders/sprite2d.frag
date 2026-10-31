#version 450
layout(location = 0) in vec2 fragUv;
layout(location = 1) in vec4 fragColor;
layout(location = 0) out vec4 outColor;
layout(set = 0, binding = 0) uniform sampler2D atlas;
// As the UI's (kke::RmlVulkanRenderInterface): a UNORM target is written sRGB-encoded.
layout(constant_id = 0) const bool kTargetEncoded = false;

vec3 linearToSrgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main() {
    vec4 c = texture(atlas, fragUv) * fragColor; // the atlas is sRGB: sampled linear
    if (c.a < 0.004) discard;
    outColor = kTargetEncoded ? vec4(linearToSrgb(max(c.rgb, vec3(0.0))), c.a) : c;
}
