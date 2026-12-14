#version 450

// The intro's and load screen's backdrop, from the brand kit's loading screen
// (04_Splash, docs/BRANDING.md): Black Quimera with two Carbon stripes slanting
// down the right side, sliding in as params.z goes 0..1. mode.x = 1 draws the
// fade-from-black overlay instead (alpha = params.z); mode.x = 2 the load
// screen's progress bar, filled to mode.y.

layout(location = 0) in vec2 inUV;

layout(push_constant) uniform BackdropPush {
    vec4 params; // x time, y aspect, z stripes in (or fade alpha, or bar alpha)
    vec4 mode;
} pc;

layout(location = 0) out vec4 outColor;

// The target is UNORM (a 10-bit swapchain, Renderer::outputEncodesSrgb() false): write sRGB-encoded colour, as the
// tone map, RmlUi and ImGui do. Without it the brand colours went out linear and read darker (Kees 14 Dec:
// "a darker tint of the Kreative Kompas logo"; #F39420 showed as #E54C04, #5C398E as about #1B0A45).
layout(constant_id = 0) const bool kTargetEncoded = false;

vec3 linearToSrgb(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 srgbToLinear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}

// 1 where d lies in [from, to], antialiased.
float band(float d, float from, float to) {
    float edge = fwidth(d) + 1e-5;
    return smoothstep(from - edge, from + edge, d) - smoothstep(to - edge, to + edge, d);
}

void main() {
    float aspect = pc.params.y;
    if (pc.mode.x > 1.5) {
        // The load screen's bar (task 217), where the kit's loading screen has it: a thin rounded Steel track, filled to
        // mode.y in Ignition Orange, with a soft light running along the fill so it visibly lives while the game loads.
        vec2 p = (inUV - vec2(0.5, 0.8417)) * vec2(aspect, 1.0); // in screen heights, centred on the bar
        float halfW = min(0.2778, 0.42 * aspect), halfH = 0.0037;
        vec2 q = abs(p) - vec2(halfW - halfH, 0.0);
        float d = length(max(q, 0.0)) - halfH; // a capsule
        float edge = fwidth(d) + 1e-4;
        float inside = 1.0 - smoothstep(-edge, edge, d);
        if (inside <= 0.0) discard;
        float u = (p.x + halfW) / (2.0 * halfW);
        vec3 track = srgbToLinear(vec3(42.0, 42.0, 48.0) / 255.0);   // Steel #2A2A30
        vec3 fill = srgbToLinear(vec3(245.0, 110.0, 10.0) / 255.0);  // Ignition Orange #F56E0A
        float run = fract(pc.params.x * 0.6);
        fill += vec3(0.22) * exp(-pow((u - run * pc.mode.y) * 18.0, 2.0)) * step(u, pc.mode.y);
        vec3 c = u <= pc.mode.y ? fill : track;
        outColor = vec4(kTargetEncoded ? linearToSrgb(c) : c, inside * pc.params.z);
        return;
    }
    if (pc.mode.x > 0.5) {
        outColor = vec4(0.0, 0.0, 0.0, pc.params.z);
        return;
    }
    // Distance from the right edge in screen heights, sheared so the stripes slant; narrow screens get thinner ones.
    float scale = min(1.0, aspect / 1.2);
    float d = (1.0 - inUV.x) * aspect / max(scale, 1e-3) - 0.3241 * inUV.y + (1.0 - pc.params.z) * 0.9;
    float stripes = band(d, 0.2963, 0.3889) + band(d, 0.1852, 0.2407);
    vec3 black = srgbToLinear(vec3(10.0) / 255.0);                 // Black Quimera #0A0A0A
    vec3 carbon = srgbToLinear(vec3(23.0, 23.0, 26.0) / 255.0);    // Carbon #17171A
    vec3 color = mix(black, carbon, clamp(stripes, 0.0, 1.0));
    // A touch of noise against banding on dark colours.
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    color += (noise - 0.5) / 4096.0;
    outColor = vec4(kTargetEncoded ? linearToSrgb(color) : color, 1.0);
}
