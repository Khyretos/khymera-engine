#version 450

// The intro's pictures (khy::LogoIntro): the logo as drawn, or white text
// coverage, premultiplied by alpha, times a tint. The tint is sRGB; the picture arrives linear (an
// sRGB texture) or white. Never recolours the logo (its tint is white).

layout(location = 0) in vec2 inUV;

layout(set = 0, binding = 0) uniform sampler2D art;

layout(push_constant) uniform ArtPush {
    vec4 rect;
    vec4 tint; // sRGB colour and alpha
} pc;

layout(location = 0) out vec4 outColor;

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}

void main() {
    vec4 t = texture(art, inUV); // premultiplied by its alpha (LogoIntro::makeArt), so the filter adds no fringe
    outColor = vec4(t.rgb * srgbToLinear(pc.tint.rgb), t.a) * pc.tint.a; // premultiplied
}
