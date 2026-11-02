#version 450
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
layout(location = 6) in float fragTime;
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"

// Where the water isn't drawn (kke::OceanRenderer::setMasks, kke::WaterMask): the
// inside of hulls. Per mask: position + top, the inverse rotation, footprint
// centre xz + half beam + half length, roundness + keel + bow and stern taper.
layout(set = 1, binding = 0) uniform WaterMasks {
    vec4 info; // x = how many
    vec4 mask[16 * 4]; // kke::OceanRenderer::kMaxMasks
} masks;

vec3 rotateBy(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

bool insideHull(vec3 p) {
    int n = int(masks.info.x);
    for (int i = 0; i < n; ++i) {
        vec4 a = masks.mask[i * 4], q = masks.mask[i * 4 + 1], f = masks.mask[i * 4 + 2];
        vec3 local = rotateBy(q, p - a.xyz);
        vec4 e = masks.mask[i * 4 + 3];
        if (local.y > a.w || local.y < e.y) continue;
        float r = e.x;
        float s = (local.z - f.y) / f.w;
        float narrow = 1.0 - (s > 0.0 ? e.z : e.w) * min(abs(s), 1.0); // the bow and stern taper
        float x = abs(local.x - f.x) / max(f.z * narrow, 1e-3);
        if (pow(x, r) + pow(abs(s), r) < 1.0) return true;
    }
    return false;
}


// The scene's sky when it has one (kke::Sky); the sea's own blue otherwise.
vec3 skyColor(vec3 dir) {
    if (skyKind() != 0) return skyGradient(dir);
    float h = clamp(dir.y, 0.0, 1.0);
    return mix(vec3(0.62, 0.74, 0.86), vec3(0.18, 0.38, 0.72), pow(h, 0.5)); // linear
}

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
// The ripples' slope at p (metres): three octaves, 1.6 m down to 0.2 m.
vec2 ripples(vec2 p) {
    vec2 g = noiseD(p * 0.6).yz * 0.6;
    g += noiseD(p * 1.7 + 13.1).yz * 1.7 * 0.45;
    g += noiseD(p * 4.9 + 41.7).yz * 4.9 * 0.18;
    return g;
}

const float kRippleStrength = 0.06; // how much the small ripples tilt a flowing surface

// Foam's broken pattern: 0..1 value noise, two octaves.
float foamNoise(vec2 p) {
    return noiseD(p).x * 0.65 + noiseD(p * 2.7 + 7.3).x * 0.35;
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
    // Foam where the surface is highest and steepest.
    float foam = smoothstep(0.55, 0.9, fragCrest) * (1.0 - N.y) * 6.0;
    color = mix(color, vec3(0.85, 0.9, 0.92), clamp(foam, 0.0, 0.8));
    // Foam along the water's edge, lapping in and out, and where the water is fast or
    // turns (fragShore.z, from ScriptWater): it rides the flow like the ripples do.
    float foamAmount = fragShore.w * lighting.cloudGlow.y;
    if (foamAmount > 0.0) {
        vec2 at = mix(fragFlowUV.zw, fragFlowUV.xy, fragFlowMix.x);
        float n = foamNoise(at * 1.8);              // the line's ragged shape
        float fine = foamNoise(at * 5.0 + 3.1);     // bubbles and specks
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
