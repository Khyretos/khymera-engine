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
layout(location = 0) out vec4 outColor;

#include "lighting_ubo.glsl"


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

void main() {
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
    vec3 color = mix(water, skyColor(R), fresnel);
    // Sun glint (Blinn-Phong, very tight).
    vec3 H = normalize(L + V);
    color += sunColor * pow(max(dot(N, H), 0.0), 600.0) * 1.5;
    // Foam where the surface is highest and steepest.
    float foam = smoothstep(0.55, 0.9, fragCrest) * (1.0 - N.y) * 6.0;
    color = mix(color, vec3(0.85, 0.9, 0.92), clamp(foam, 0.0, 0.8));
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
