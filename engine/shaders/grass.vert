#version 450
#extension GL_GOOGLE_include_directive : require
// Grass blades (khy::GrassField). Learned from, written anew (nothing copied): Eric Wohllaib, "Procedural Grass in
// Ghost of Tsushima" (GDC 2021): a blade is a cubic Bezier from its root, its tip tilted and its middle bent; the
// clump's facing and height come with it; the wind bends it as it passes; far away fewer, wider blades.
//
// Every vertex of a blade carries the same root and data; the shader makes the shape:
//   inPosition  the root (world)
//   inColor     x facing (turns, 0..1), y the blade's hash (kept while hash < the share kept at its distance),
//               z its clump's hash
//   inNormal    up (the ground's, half way to straight up) times the blade's height scale
//   inUV        x how far along the blade (0 root .. 1 tip), y which side (-1, +1; 0 the tip)
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragNormalWorld;
layout(location = 2) out vec3 fragPosWorld;
layout(location = 3) out vec4 fragPosLightSpace;
layout(location = 4) out vec3 fragGroundNormal;
layout(location = 5) out vec2 fragAlong; // x along the blade, y the distance to the camera

#include "lighting_ubo.glsl"

// Mirrors khy::GrassField's GrassPush (128 bytes).
layout(push_constant) uniform GrassPush {
    vec4 shape;   // time, height, width, bend
    vec4 motion;  // tilt, wind amount, translucency, roughness
    vec4 wind;    // direction x z, speed m/s, keep-all distance
    vec4 root;    // rgb, dry share
    vec4 tip;     // rgb, radius
    vec4 dry;     // rgb
    vec4 push[2]; // world centre, radius
} pc;

vec3 bezier(vec3 a, vec3 b, vec3 c, vec3 d, float t) {
    float s = 1.0 - t;
    return s * s * s * a + 3.0 * s * s * t * b + 3.0 * s * t * t * c + t * t * t * d;
}
vec3 bezierSlope(vec3 a, vec3 b, vec3 c, vec3 d, float t) {
    float s = 1.0 - t;
    return 3.0 * s * s * (b - a) + 6.0 * s * t * (c - b) + 3.0 * t * t * (d - c);
}
// Smooth value noise in 2D (the wind's gusts drifting over the field).
float hash21(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), u.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), u.x), u.y);
}

void main() {
    vec3 root = inPosition;
    float scale = length(inNormal);
    vec3 up = inNormal / max(scale, 1e-4);
    float time = pc.shape.x;
    float dist = length(lighting.cameraPos.xz - root.xz);
    float radius = pc.tip.w, near = pc.wind.w;
    // The share kept here (khy::GrassField::keepAt): 1 near, down to 1/16 at the radius.
    float keep = dist <= near ? 1.0 : exp2(-4.0 * clamp((dist - near) / max(1.0, radius - near), 0.0, 1.0));
    if (inColor.y >= keep || dist > radius) {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0); // outside the clip volume: the blade is not drawn
        fragColor = vec3(0.0); fragNormalWorld = up; fragPosWorld = root; fragPosLightSpace = vec4(0.0);
        fragGroundNormal = up; fragAlong = vec2(0.0);
        return;
    }
    // Fewer blades stand in for more: wider; and they sink into the ground near the radius instead of popping.
    float wide = clamp(inversesqrt(keep), 1.0, 3.0);
    float h = pc.shape.y * scale * smoothstep(radius, radius * 0.85, dist);

    float a = inColor.x * 6.2831853;
    vec3 facing = vec3(cos(a), 0.0, sin(a));
    facing = normalize(facing - up * dot(facing, up));
    vec3 side = normalize(cross(up, facing));

    // The tip: leaning along its facing by `tilt`.
    float tilt = pc.motion.x * (0.6 + 0.8 * fract(inColor.y * 17.0));
    vec3 tipDir = normalize(up + facing * tilt);
    // The wind: a steady lean with gusts drifting over the field downwind, and each blade's own flutter.
    vec2 wdir = pc.wind.xy;
    float wspeed = pc.wind.z * pc.motion.y;
    float gust = noise(root.xz * 0.15 - wdir * time * (0.6 + wspeed * 0.25));
    float flutter = sin(time * (3.0 + 2.0 * inColor.y) + inColor.y * 40.0) * 0.08;
    float bendBy = clamp(wspeed / 8.0, 0.0, 1.2) * (0.35 + 0.65 * gust) + flutter * min(wspeed, 1.0);
    tipDir = normalize(tipDir + vec3(wdir.x, 0.0, wdir.y) * bendBy);
    // Pressed down by what walks through it (khy::GrassField::setPushers).
    for (int i = 0; i < 2; ++i) {
        float r = pc.push[i].w;
        if (r <= 0.0) continue;
        vec3 d = root - pc.push[i].xyz;
        float dh = length(d.xz);
        if (dh >= r || abs(d.y) > r + h) continue;
        float k = 1.0 - dh / r;
        vec3 away = dh > 1e-3 ? vec3(d.x, 0.0, d.z) / dh : facing;
        tipDir = normalize(mix(tipDir, normalize(away + up * 0.15), k * 0.9));
    }
    vec3 p0 = root;
    vec3 p3 = root + tipDir * h;
    // The middle: up first, then over toward the tip, more with `bend` (and the more the tip lies down).
    float over = pc.shape.w * (1.0 + (1.0 - dot(tipDir, up)));
    vec3 p1 = root + up * h * 0.38;
    vec3 p2 = mix(p1, p3, 0.55) + up * h * 0.18 * over;

    float t = inUV.x;
    vec3 c = bezier(p0, p1, p2, p3, t);
    vec3 slope = bezierSlope(p0, p1, p2, p3, t);
    float width = pc.shape.z * wide * pow(1.0 - t, 0.85) * (0.8 + 0.4 * fract(inColor.y * 31.0));
    vec3 pos = c + side * (inUV.y * width * 0.5);

    // The blade's normal: across it, turned a little to each side so it shades round, not flat.
    vec3 n = normalize(cross(slope, side));
    n = normalize(n + side * inUV.y * 0.45);

    // Colour: dark at the root, the tip's colour at the top; dry clumps lean straw; every clump a shade apart.
    float clump = inColor.z;
    vec3 col = mix(pc.root.rgb, pc.tip.rgb, smoothstep(0.0, 1.0, pow(t, 0.8)));
    if (fract(clump * 7.31) < pc.root.w) col = mix(col, pc.dry.rgb, 0.55 * smoothstep(0.2, 1.0, t));
    col *= 0.85 + 0.3 * fract(clump * 3.17);

    fragColor = col;
    fragNormalWorld = n;
    fragPosWorld = pos;
    fragPosLightSpace = lighting.lightViewProj * vec4(pos, 1.0);
    fragGroundNormal = up;
    fragAlong = vec2(t, dist);
    gl_Position = lighting.viewProj * vec4(pos, 1.0);
}
