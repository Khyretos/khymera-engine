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

// The target is UNORM (a 10-bit swapchain, Renderer::outputEncodesSrgb() false): write sRGB-encoded colour, as the
// tone map, RmlUi and ImGui do. Without it the logo's linear colours went out as they are and read darker (Kees 14 Dec:
// "a darker tint of the Kreative Kompas logo"; #F39420 showed as #E54C04, #5C398E as about #1B0A45).
layout(constant_id = 0) const bool kTargetEncoded = false;

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}

void main() {
    vec4 t = texture(art, inUV); // premultiplied by its alpha (LogoIntro::makeArt), so the filter adds no fringe
    vec4 o = vec4(t.rgb * srgbToLinear(pc.tint.rgb), t.a) * pc.tint.a; // premultiplied
    if (kTargetEncoded && o.a > 0.0) o.rgb = linearToSrgb(o.rgb / o.a) * o.a; // encode the colour, keep it premultiplied
    outColor = o;
}
