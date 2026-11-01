#version 450
#extension GL_GOOGLE_include_directive : require
// Textured terrain (ENG-F76, kke::TerrainLook), after Terrain3D (MIT):
// a control map holds each sample's four layer weights; every pixel
// looks up its weights there, samples each layer's texture where it
// shows, and blends them by height (the textures' alpha) so stones and
// tufts stand out of whatever surrounds them instead of fading into it.
// Steep ground is textured from the side as well (triplanar), so cliffs
// don't smear, and a second, larger and turned lookup faded in by slow
// noise hides the grid a repeating texture makes. Used with terrain.vert.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"

// Set 2: the control map (RGBA8 data: layer 0..3 weights per sample) and
// the four layers' colour textures (sRGB, alpha = height).
layout(set = 2, binding = 0) uniform sampler2D controlMap;
layout(set = 2, binding = 1) uniform sampler2D layer0;
layout(set = 2, binding = 2) uniform sampler2D layer1;
layout(set = 2, binding = 3) uniform sampler2D layer2;
layout(set = 2, binding = 4) uniform sampler2D layer3;

// Mirrors kke::TerrainLook's TerrainPush (112 bytes).
layout(push_constant) uniform TerrainPush {
    vec4 area;    // corner x, corner z, size in metres, samples per side
    vec4 scale;   // metres per repeat, per layer
    vec4 tint[4]; // rgb: multiplies the texture; w: roughness
    vec4 options; // x: height blend (0 = by weight only), y: triplanar on steep ground (1/0), z: detiling 0..1
} pc;

// Smooth value noise about 0..1, for the detiling and the large-scale tone.
float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float slowNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// Explicit gradients, so the lookups may sit in branches that differ per pixel.
vec4 tileSample(sampler2D t, vec2 uv, vec2 dx, vec2 dy, float detile) {
    vec4 a = textureGrad(t, uv, dx, dy);
    if (detile < 0.01) return a;
    const mat2 turn = mat2(0.8, -0.6, 0.6, 0.8);
    const float grow = 0.37;
    vec4 b = textureGrad(t, turn * uv * grow + vec2(0.31, 0.17), turn * dx * grow, turn * dy * grow);
    return mix(a, b, detile);
}

vec4 layerSample(sampler2D t, float scale, vec3 p, vec3 dpx, vec3 dpy, vec3 side, float detile) {
    float inv = 1.0 / max(scale, 0.01);
    vec3 q = p * inv, qx = dpx * inv, qy = dpy * inv;
    vec4 c = vec4(0.0);
    if (side.y > 0.0) c += tileSample(t, q.xz, qx.xz, qy.xz, detile) * side.y;
    if (side.x > 0.0) c += tileSample(t, q.zy, qx.zy, qy.zy, detile) * side.x;
    if (side.z > 0.0) c += tileSample(t, q.xy, qx.xy, qy.xy, detile) * side.z;
    return c;
}

void main() {
    vec3 p = fragPosWorld;
    vec3 n = normalize(fragNormalWorld);
    vec3 dpx = dFdx(p), dpy = dFdy(p);

    // The control map's texel centres sit on the samples.
    vec2 cuv = ((p.xz - pc.area.xy) / pc.area.z * (pc.area.w - 1.0) + 0.5) / pc.area.w;
    vec4 w = texture(controlMap, cuv);
    w /= max(dot(w, vec4(1.0)), 1e-4);

    // Which projections: from above only on gentle ground, the sides join in on steep ground.
    vec3 side = vec3(0.0, 1.0, 0.0);
    if (pc.options.y > 0.5) {
        side = pow(abs(n), vec3(6.0));
        side /= side.x + side.y + side.z;
        side = max(side - 0.02, 0.0);
        side /= side.x + side.y + side.z;
    }
    float detile = pc.options.z * smoothstep(0.25, 0.75, slowNoise(p.xz * 0.045));

    const float shown = 0.003;
    vec4 c0 = w.x > shown ? layerSample(layer0, pc.scale.x, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c1 = w.y > shown ? layerSample(layer1, pc.scale.y, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c2 = w.z > shown ? layerSample(layer2, pc.scale.z, p, dpx, dpy, side, detile) : vec4(0.0);
    vec4 c3 = w.w > shown ? layerSample(layer3, pc.scale.w, p, dpx, dpy, side, detile) : vec4(0.0);

    // Height blending: each layer's weight raised by its height; the
    // highest wins, the others show only within `depth` of it.
    vec4 b = w;
    if (pc.options.x > 0.0) {
        vec4 h = vec4(c0.a, c1.a, c2.a, c3.a);
        vec4 e = mix(vec4(-1.0), w + h * pc.options.x, greaterThan(w, vec4(shown)));
        const float depth = 0.2;
        float top = max(max(e.x, e.y), max(e.z, e.w)) - depth;
        b = max(e - top, 0.0);
    }
    b /= max(dot(b, vec4(1.0)), 1e-4);

    vec3 albedo = c0.rgb * pc.tint[0].rgb * b.x + c1.rgb * pc.tint[1].rgb * b.y + c2.rgb * pc.tint[2].rgb * b.z + c3.rgb * pc.tint[3].rgb * b.w;
    float roughness = dot(b, vec4(pc.tint[0].w, pc.tint[1].w, pc.tint[2].w, pc.tint[3].w));
    // A broad, slow change of tone, so a field reads as land and not as tiles.
    albedo *= mix(0.86, 1.1, slowNoise(p.xz * 0.012));

    vec3 lit = shadeSurface(albedo, vec2(0.0, roughness), n, p, fragPosLightSpace);
    outColor = vec4(lit, reflectionMark(roughness));
}
