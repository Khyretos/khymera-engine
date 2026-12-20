#version 450
// Learned from, written anew (nothing copied): Quilez, "More Noise" value noise with derivatives (https://iquilezles.org/articles/morenoise/, MIT as the author states).
#extension GL_GOOGLE_include_directive : require
// Stylised-but-physical sea: Fresnel mix of a sky reflection and the
// water's own deep colour, sun glint, and foam on the highest crests.
// Opaque on purpose (no refraction pass): cheap on every GPU, and what
// many shipped games do for open ocean.
layout(location = 0) in vec3 fragPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in float fragCrest;
layout(location = 3) in vec4 fragFlowUV;  // ocean.vert: the ripple detail's place in two drift cycles
layout(location = 4) in vec2 fragFlowMix; // x the first cycle's weight, y the ripples' strength (0 off flowing water)
layout(location = 5) in vec4 fragShore;  // ocean.vert: depth over the ground, shallows, extra foam, foam strength
layout(location = 7) in float fragWaveHeight; // ocean.vert: the waves' summed height here (m)
layout(location = 6) in float fragTime;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"

// Where the water isn't drawn (khy::OceanRenderer::setMasks, khy::WaterMask): the
// inside of hulls. Per mask kMaskVec4s vec4s: 0 position + shaped (1) or not, 1 the
// inverse rotation; shaped (khy::HullShape): 2 z0 z1 y0 y1, then the keel per slice and
// the half-widths [slice * levels + level]; otherwise a rounded box: 2 footprint centre
// xz + half beam + half length, 3 roundness + keel + bow and stern taper, 4 top.
const int kSlices = 32, kLevels = 6;               // khy::HullShape
const int kKeelAt = 5, kWidthAt = kKeelAt + kSlices / 4;
const int kMaskVec4s = kWidthAt + kSlices * kLevels / 4; // 61, OceanRenderer.cpp
layout(set = 1, binding = 0) uniform WaterMasks {
    vec4 info; // x = how many
    vec4 mask[16 * kMaskVec4s]; // khy::OceanRenderer::kMaxMasks
} masks;

vec3 rotateBy(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

float maskFloat(int base, int i) { return masks.mask[base + i / 4][i % 4]; }

// khy::HullShape's sliceWidth: the half-width at height y at slice j, -1 outside.
float sliceWidth(int base, vec4 h, int j, float y) {
    float keel = maskFloat(base + kKeelAt, j);
    if (y < keel || keel >= h.w) return -1.0;
    float dy = (h.w - h.z) / float(kLevels - 1);
    int l = clamp(int(floor((y - h.z) / dy)), 0, kLevels - 2);
    float ya = h.z + dy * float(l), wa = maskFloat(base + kWidthAt, j * kLevels + l);
    float yb = ya + dy, wb = maskFloat(base + kWidthAt, j * kLevels + l + 1);
    if (wb <= 0.0) return -1.0;
    if (ya < keel || wa <= 0.0) { ya = keel; wa = 0.0; }
    return wa + (wb - wa) * clamp((y - ya) / max(yb - ya, 1e-4), 0.0, 1.0);
}

bool insideShape(int base, vec3 local) {
    vec4 h = masks.mask[base + 2]; // z0 z1 y0 y1
    if (local.y > h.w || local.y < h.z) return false;
    float u = (local.z - h.x) / (h.y - h.x) * float(kSlices - 1);
    if (u < 0.0 || u > float(kSlices - 1)) return false;
    int j = min(int(u), kSlices - 2);
    float a = sliceWidth(base, h, j, local.y), b = sliceWidth(base, h, j + 1, local.y);
    if (a < 0.0 || b < 0.0) return false;
    return abs(local.x) < mix(a, b, u - float(j));
}

bool insideHull(vec3 p) {
    int n = int(masks.info.x);
    for (int i = 0; i < n; ++i) {
        int base = i * kMaskVec4s;
        vec4 a = masks.mask[base], q = masks.mask[base + 1];
        vec3 local = rotateBy(q, p - a.xyz);
        if (a.w > 0.5) {
            if (insideShape(base, local)) return true;
            continue;
        }
        vec4 f = masks.mask[base + 2], e = masks.mask[base + 3];
        if (local.y > masks.mask[base + 4].x || local.y < e.y) continue;
        float r = e.x;
        float s = (local.z - f.y) / f.w;
        float narrow = 1.0 - (s > 0.0 ? e.z : e.w) * min(abs(s), 1.0); // the bow and stern taper
        float x = abs(local.x - f.x) / max(f.z * narrow, 1e-3);
        if (pow(x, r) + pow(abs(s), r) < 1.0) return true;
    }
    return false;
}

// The scene's sky when it has one (khy::Sky); the sea's own blue otherwise.
vec3 skyColor(vec3 dir) {
    if (skyKind() != 0) return skyGradient(dir);
    float h = clamp(dir.y, 0.0, 1.0);
    return mix(vec3(0.62, 0.74, 0.86), vec3(0.18, 0.38, 0.72), pow(h, 0.5)); // linear
}

// Lean water (graphics.leanShading, kLite bit 4096, G533): one octave of ripples and of foam noise instead of three and two.
const bool kLeanWater = (kLite & 4096) != 0;

// Value noise and its slope (Inigo Quilez's, MIT): the small ripples a
// river's mesh is too coarse for, drawn per pixel.
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
vec3 noiseD(vec2 x) {
    vec2 i = floor(x), f = fract(x);
    vec2 u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
    float a = hash21(i), b = hash21(i + vec2(1, 0)), c = hash21(i + vec2(0, 1)), d = hash21(i + vec2(1, 1));
    return vec3(a + (b - a) * u.x + (c - a) * u.y + (a - b - c + d) * u.x * u.y,
                du * (vec2(b - a, c - a) + (a - b - c + d) * u.yx));
}
// G477 fix 4 (phone c4c650beb: the alpine lake an even grid of round bumps, with lean water on or off): the ripples
// tilted the normal by value noise's slope, and value noise's slope is zero at every corner of its square grid, whatever
// the values there (the smoothstep's own slope is zero at 0 and 1). Every 1/0.6 = 1.7 m the water was flat, in rows:
// at a low angle those flat spots mirror the sky differently, a lattice of round dots. Gradient noise (Perlin's: a
// random slope at each corner) has no such points. Its slope (Quilez, "Gradient noise derivatives", MIT as the
// author states), written anew.
vec2 gradAt(vec2 i) { return vec2(hash21(i), hash21(i + vec2(17.31, 9.17))) * 2.0 - 1.0; }
vec2 gradientSlope(vec2 x) {
    vec2 i = floor(x), f = fract(x);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    vec2 ga = gradAt(i), gb = gradAt(i + vec2(1, 0)), gc = gradAt(i + vec2(0, 1)), gd = gradAt(i + vec2(1, 1));
    float va = dot(ga, f), vb = dot(gb, f - vec2(1, 0)), vc = dot(gc, f - vec2(0, 1)), vd = dot(gd, f - vec2(1, 1));
    return ga + u.x * (gb - ga) + u.y * (gc - ga) + u.x * u.y * (ga - gb - gc + gd) + du * (u.yx * (va - vb - vc + vd) + vec2(vb, vc) - va);
}
// The ripples' slope at p (metres): three octaves, 1.6 m down to 0.2 m (fix 3's bend and turned octaves kept; lean
// water back to its one octave: gradient noise has no grid to hide).
vec2 ripples(vec2 p) {
    p += 0.45 * vec2(sin(p.y * 0.73 + 2.3), sin(p.x * 0.61 + 0.7));
    vec2 g = gradientSlope(p * 0.6) * 0.6;
    if (kLeanWater) return g * 1.4; // (the big octave a little stronger, as the two it leaves out were most of the tilt)
    g += gradientSlope(mat2(0.80, 0.60, -0.60, 0.80) * p * 1.7 + 13.1) * 1.7 * 0.45;
    g += gradientSlope(mat2(0.39, -0.92, 0.92, 0.39) * p * 4.9 + 41.7) * 4.9 * 0.18;
    return g;
}

const float kRippleStrength = 0.06; // how much the small ripples tilt a flowing surface

// Foam's broken pattern: 0..1 value noise, two octaves. G477 fix 2 (phone dbd4c24c8: square foam flecks on the surf): value
// noise is built on a square grid, and a threshold on it shows the squares, the more so with lean water's one octave. The
// lookup is turned off the world's axes and bent a little, and the second octave turned again.
const mat2 kFoamTurn = mat2(0.80, 0.60, -0.60, 0.80);   // about 37 degrees
const mat2 kFoamTurn2 = mat2(0.39, -0.92, 0.92, 0.39);  // about 67 degrees the other way
float foamNoise(vec2 p) {
    p = kFoamTurn * p;
    p += 0.35 * vec2(sin(p.y * 1.3 + 1.7), sin(p.x * 1.1 + 4.1)); // a gentle bend: the grid's straight lines curve
    if (kLeanWater) return noiseD(p).x;
    return noiseD(p).x * 0.65 + noiseD(kFoamTurn2 * p * 2.7 + 7.3).x * 0.35;
}

void main() {
    if (masks.info.x > 0.0 && insideHull(fragPos)) discard; // inside a boat: its deck and bottom stay dry
    vec3 N = normalize(fragNormal);
    if (fragFlowMix.y > 0.0) {
        // Read where the water came from in both drift cycles (as the waves are), so the
        // ripples ride downstream; faded with distance, where they would only shimmer.
        vec2 g = mix(ripples(fragFlowUV.zw), ripples(fragFlowUV.xy), fragFlowMix.x);
        float fade = 1.0 - smoothstep(25.0, 70.0, length(lighting.cameraPos.xyz - fragPos));
        N = normalize(N + vec3(-g.x, 0.0, -g.y) * (kRippleStrength * fragFlowMix.y * fade));
    }
    vec3 V = normalize(lighting.cameraPos.xyz - fragPos);
    vec3 L = normalize(-lighting.lights[0].directionOrPosition.xyz);
    vec3 sunColor = lighting.lights[0].colorIntensity.rgb * lighting.lights[0].colorIntensity.a;
    float cosTheta = max(dot(N, V), 0.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - cosTheta, 5.0);
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 deep = vec3(0.004, 0.035, 0.07);
    vec3 scatter = vec3(0.02, 0.16, 0.18) * max(0.0, fragCrest + 0.3) * max(dot(L, vec3(0, 1, 0)), 0.0); // light through wave tops
    vec3 water = deep + scatter;
    float daylight = clamp(max(L.y, 0.0) * 2.0 + 0.12, 0.12, 1.0); // foam and the bed don't glow at night
    // Shallows (rivers and lakes): the bed shows through near the bank, the water clearer
    // and lighter there, and it reflects less (looking down into it).
    float depth = fragShore.x;
    float shallow = (1.0 - smoothstep(0.05, 1.1, depth)) * fragShore.y * lighting.cloudGlow.z;
    if (shallow > 0.0) {
        vec3 bed = vec3(0.075, 0.07, 0.045) * (0.35 + 0.65 * daylight) + vec3(0.0, 0.012, 0.01);
        water = mix(water, bed, shallow * 0.85);
        fresnel *= 1.0 - 0.45 * shallow;
    }
    vec3 color = mix(water, skyColor(R), fresnel);
    // Sun glint (Blinn-Phong, very tight).
    vec3 H = normalize(L + V);
    color += sunColor * pow(max(dot(N, H), 0.0), 600.0) * 1.5;
    // Foam where the surface is highest and steepest. G477 fix 2 (phone dbd4c24c8): fragCrest is the crest's share of the
    // waves' height, so a lake a few centimetres high grew a white ring on every bump where its waves met in step (a
    // polka-dot lake), and the sea's crests where its four waves meet a regular grid of caps. Whitecaps need waves of
    // a real height (none under about 25 cm summed, whole from 60 cm), and break up in the foam noise.
    float foam = smoothstep(0.55, 0.9, fragCrest) * (1.0 - N.y) * 6.0;
    foam *= smoothstep(0.25, 0.6, fragWaveHeight) * smoothstep(0.25, 0.7, foamNoise(fragPos.xz * 0.45));
    color = mix(color, vec3(0.85, 0.9, 0.92), clamp(foam, 0.0, 0.8));
    // Foam along the water's edge, lapping in and out, and where the water is fast or
    // turns (fragShore.z, from ScriptWater): it rides the flow like the ripples do.
    float foamAmount = fragShore.w * lighting.cloudGlow.y;
    if (foamAmount > 0.0) {
        // Each drift cycle's pattern read on its own and the two blended (as the ripples are):
        // blending the two places instead swept the pattern across the jump between cycles,
        // tens of metres a second, which read as water racing by (Kees, 2026-11-08).
        float w = fragFlowMix.x;
        float n = mix(foamNoise(fragFlowUV.zw * 1.8), foamNoise(fragFlowUV.xy * 1.8), w);                // the line's ragged shape
        float fine = mix(foamNoise(fragFlowUV.zw * 5.0 + 3.1), foamNoise(fragFlowUV.xy * 5.0 + 3.1), w); // bubbles and specks
        float lap = 0.5 + 0.5 * sin(fragTime * 1.6 + n * 5.0 + dot(fragPos.xz, vec2(0.37, 0.23)));
        // How far to the shore: the depth over how fast it changes per metre (a gentle bank
        // would otherwise grow a wide band, a steep one none).
        float perPixel = max(length(dFdx(fragPos.xz)) + length(dFdy(fragPos.xz)), 1e-4);
        float perMetre = (abs(dFdx(depth)) + abs(dFdy(depth))) / perPixel;
        float toShore = depth / max(perMetre, 0.15);
        float reach = 0.25 + 0.2 * lap;              // metres: a thin line lapping in and out
        float d = toShore / reach;
        float line = 1.0 - smoothstep(0.6, 1.1, d - (n - 0.5) * 0.9);
        float fringe = (1.0 - smoothstep(1.0, 3.0, d)) * smoothstep(0.6, 0.72, fine); // specks a little further out
        line *= 1.0 - smoothstep(0.2, 0.45, depth);
        // Bends and rapids (fragShore.z): streaks and patches, never a sheet.
        float fast = clamp(fragShore.z, 0.0, 1.0) * smoothstep(0.58, 0.78, fine * 0.6 + n * 0.4);
        float f = max(line * (0.55 + 0.45 * fine), max(fringe * 0.6, fast * 0.7)) * foamAmount;
        // Fade far away, where the pattern would only shimmer.
        f *= 1.0 - smoothstep(60.0, 120.0, length(lighting.cameraPos.xyz - fragPos));
        color = mix(color, vec3(0.86, 0.9, 0.92) * daylight, clamp(f, 0.0, 0.8));
    }
    // Distance haze: the scene's fog when it has one, else a fade into
    // the horizon colour.
    if (lighting.fogColor.a > 0.0) {
        color = applyFog(color, fragPos);
    } else {
        float dist = length(lighting.cameraPos.xyz - fragPos);
        color = mix(color, skyColor(vec3(0.0, 0.02, 0.0)), smoothstep(40.0, 140.0, dist));
    }
    outColor = vec4(color, 1.0);
}
