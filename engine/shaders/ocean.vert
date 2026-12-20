#version 450
// Gerstner ocean (khy::OceanWaves / khy::OceanRenderer). Same formulas as
// Ocean.cpp so floating objects ride exactly the waves drawn here. The
// grid is a flat patch in khy::Vertex position.xz; it follows the camera,
// snapped to whole grid cells so it doesn't swim. position.y lifts a vertex
// above the level: 0 on the sea and lakes, the water's height along a river
// (khy::ScriptWater, whose surface follows its bed downhill). uv is how
// fast the water flows there (m/s, x and z; 0 on the sea and lakes): the
// ripples drift downstream (ScriptWater::flowBlend, same on the CPU).
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;

layout(push_constant) uniform Waves {
    vec4 wave[4];   // dir.xy, k, amplitude
    vec4 q;         // Gerstner Q per wave
    vec4 omega;     // angular frequency per wave
    vec4 phase;     // phase per wave
    vec4 misc;      // x time, y origin.x, z origin.z, w sea level
} pc;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16]; // khy::Lighting::kMaxLights
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

layout(location = 0) out vec3 fragPos;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) out float fragCrest;
// Flowing water (a river): where its ripple detail is read in the two drift
// cycles (xy, zw), the first cycle's weight, and its ripples' strength (0: none).
layout(location = 3) out vec4 fragFlowUV;
layout(location = 4) out vec2 fragFlowMix;
// The water's edge (khy::ScriptWater rivers and lakes, colour.b >= 2): x how deep
// the water is over the ground here (m, negative under a bank), y the shallows'
// strength, z extra foam (a bend's outer bank, rapids), w the foam's strength.
// The sea has none: x very deep, the rest 0.
layout(location = 5) out vec4 fragShore;
layout(location = 6) out float fragTime;
layout(location = 7) out float fragWaveHeight; // the waves' summed height here (m): crest foam needs real waves (G477 fix 2)

// The waves at p: displacement (added to the flat point) and the normal's
// sums, and the crest. `at` is where the wave phase is read: p itself, or
// upstream of it on a river so the ripples drift down.
void gerstner(vec2 p, vec2 at, out vec3 disp, out vec3 n, out float crest, out float ampSum) {
    disp = vec3(0.0);
    n = vec3(0.0, 1.0, 0.0);
    crest = 0.0;
    ampSum = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 d = pc.wave[i].xy;
        float k = pc.wave[i].z, a = pc.wave[i].w;
        // A wave shorter than ~4 cells of this vertex's grid can't be drawn
        // there (it would alias and flicker): fade it out, gone at 2 cells
        // (inColor.r = the cell size; khy::OceanRenderer's far rings have
        // big cells, the near grid keeps every wave the CPU floats on).
        float cells = (6.2831853 / max(k, 1e-4)) / max(inColor.r, 1e-3);
        a *= clamp((cells - 2.0) * 0.5, 0.0, 1.0);
        float theta = k * dot(d, at) - pc.omega[i] * pc.misc.x + pc.phase[i];
        float c = cos(theta), s = sin(theta);
        disp.x += pc.q[i] * a * d.x * c;
        disp.z += pc.q[i] * a * d.y * c;
        disp.y += a * s;
        // Analytic Gerstner normal (GPU Gems 1, ch. 1).
        float wa = k * a;
        n.x -= d.x * wa * c;
        n.z -= d.y * wa * c;
        n.y -= pc.q[i] * wa * s;
        crest += a * s;
        ampSum += a;
    }
}

const float kFlowPeriod = 3.0; // ScriptWater::kFlowPeriod

void main() {
    vec2 p = inPosition.xz + pc.misc.yz;
    vec3 pos = vec3(p.x, pc.misc.w + inPosition.y, p.y);
    vec3 disp, n;
    float crest, ampSum;
    if (dot(inUV, inUV) > 0.0) {
        // Flowing water: read the waves upstream, by how far the water came
        // in this cycle. Two cycles half a period apart, each faded out as
        // it restarts, so the drift never stretches the ripples at a bend.
        float fa = fract(pc.misc.x / kFlowPeriod), fb = fract(pc.misc.x / kFlowPeriod + 0.5);
        float wa = 1.0 - abs(2.0 * fa - 1.0);
        vec3 da, na, db, nb;
        float ca, cb, sa, sb;
        gerstner(p, p - inUV * (fa * kFlowPeriod), da, na, ca, sa);
        gerstner(p, p - inUV * (fb * kFlowPeriod), db, nb, cb, sb);
        disp = mix(db, da, wa);
        n = mix(nb, na, wa);
        crest = mix(cb, ca, wa);
        ampSum = sa;
        // Each new cycle reads the ripples somewhere else (a jump while its weight is 0),
        // so the pattern doesn't come back every period and read as a loop.
        float cycleA = floor(pc.misc.x / kFlowPeriod), cycleB = floor(pc.misc.x / kFlowPeriod + 0.5);
        vec2 jumpA = fract(cycleA * vec2(0.618034, 0.414214)) * 37.0, jumpB = fract(cycleB * vec2(0.618034, 0.414214)) * 37.0 + 11.0;
        fragFlowUV = vec4(p - inUV * (fa * kFlowPeriod) + jumpA, p - inUV * (fb * kFlowPeriod) + jumpB);
        fragFlowMix = vec2(wa, inColor.g); // g: the river's ripple strength (water.river ripples)
    } else {
        gerstner(p, p, disp, n, crest, ampSum);
        fragFlowUV = vec4(p, p);
        fragFlowMix = vec2(1.0, 0.0);
        if (inColor.g >= 10.0) {
            // A lake (khy::ScriptWater marks its vertices g = 10 + its ripples): small ripples per pixel in two patterns
            // drifting slowly different ways, so the few waves its grid can draw never read as even bands (G945, G477).
            // G477 fix 3 (phone c4c650beb: an even grid of round dark bumps): the second pattern was the first one's square
            // grid scaled, on the same axes, so the two lined up into a lattice. It is turned about 34 degrees as well.
            fragFlowUV = vec4(p + pc.misc.x * vec2(0.13, 0.05), mat2(0.83, 0.56, -0.56, 0.83) * p * 1.31 + pc.misc.x * vec2(-0.07, 0.11) + 17.0);
            fragFlowMix = vec2(0.5, inColor.g - 10.0);
        }
    }
    pos += disp;
    fragShore = inColor.b >= 1.5 ? vec4(inNormal.x, inNormal.y, inNormal.z, inColor.b - 2.0) : vec4(1000.0, 0.0, 0.0, 0.0);
    if (inColor.b < -0.5) {
        // A breaking wave's sheet (khy::buildSurfBreakers): it rides the sea's small waves, its normal is the
        // sheet's own tilted by their ripples, and its foam (inColor.g) is whitewater on the open sea.
        n = normalize(inNormal) * max(n.y, 0.2) + vec3(n.x, 0.0, n.z);
        fragShore = vec4(1000.0, 0.0, inColor.g, inColor.g > 0.0 ? 1.0 : 0.0);
    }
    fragTime = pc.misc.x;
    fragPos = pos;
    fragNormal = normalize(n);
    fragCrest = ampSum > 0.0 ? crest / ampSum : 0.0;
    fragWaveHeight = ampSum;
    gl_Position = lighting.viewProj * vec4(pos, 1.0);
}
