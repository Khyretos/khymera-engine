#version 450
#extension GL_GOOGLE_include_directive : require
// A GPU particle's trail (ENG-F11, kke::ParticleEffects): where it was over
// the last `trail` seconds, from the same closed-form motion that places it
// now (engine/shaders/effect_gpu_motion.glsl) at earlier times, so it needs no
// history. A stepped particle only knows where it is now: its trail is a
// straight one back along its velocity. One instance per slot, kSegments
// pieces of six corners; point 0 is the particle, the last is the trail's end.
#include "lighting_ubo.glsl"
#include "effect_trail.glsl"

#define PARTICLE_SET 2
#define RECORD_BINDING 0
#define STATE_BINDING 1
#include "effect_gpu_motion.glsl"

layout(push_constant) uniform Frame {
    vec4 timeWind; // x = the sim's time (s), yzw = wind (m/s)
    vec4 kind;     // x = kke::ParticleSim::Kind of this ring
} frame;

const int kSegments = 8; // kke::ParticleEffects::kTrailSegments
const vec2 kCorners[6] = vec2[6](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));

struct TrailPoint {
    vec3 pos;
    float age;
};

TrailPoint pointAt(uint i, int kind, int k, ParticleNow now, float step) {
    TrailPoint tp;
    float back = min(float(k) * step, now.t); // not before it was born
    tp.age = now.t - back;
    if (now.stepped) {
        tp.pos = now.pos - now.v * back;
    } else {
        ParticleNow then = particleAt(i, kind, frame.timeWind.x - back, frame.timeWind.yzw);
        tp.pos = then.pos;
    }
    return tp;
}

void main() {
    int kind = int(frame.kind.x + 0.5);
    uint i = uint(gl_InstanceIndex);
    GpuParticle p = particles[i];
    ParticleNow now = particleAt(i, kind, frame.timeWind.x, frame.timeWind.yzw);
    if (!now.alive || p.trail.x <= 0.0 || now.t <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }
    int piece = gl_VertexIndex / 6;
    vec2 c = kCorners[gl_VertexIndex % 6];
    int k = piece + (c.y > 0.5 ? 1 : 0); // this corner's point
    float step = p.trail.x / float(kSegments);
    TrailPoint here = pointAt(i, kind, k, now, step);
    TrailPoint nearer = pointAt(i, kind, max(k - 1, 0), now, step);
    TrailPoint further = pointAt(i, kind, min(k + 1, kSegments), now, step);
    vec3 dir = nearer.pos - further.pos;
    if (dot(dir, dir) < 1e-12) dir = now.v;
    dir = length(dir) > 1e-6 ? normalize(dir) : vec3(0.0, 1.0, 0.0);
    // Thinner and fainter toward its end; coloured as the particle was then (a spark's trail is cooler behind it).
    float along = float(k) / float(kSegments);
    vec3 color;
    float fade, headFade;
    particleLook(p, kind, here.age, color, fade);
    vec3 headColor;
    particleLook(p, kind, now.t, headColor, headFade);
    float width = now.radius * p.trail.y * (1.0 - along);
    float alpha = p.colorOpacity.a * headFade * pow(1.0 - along, 1.5);
    if (kind == kSmoke || kind == kFlake) color = trailLit(color);
    // Both ends of the piece are this corner's point: trailCorner places it.
    trailCorner(here.pos, here.pos, dir, dir, width, width, vec4(color, alpha), vec4(color, alpha), 0.0, c.x);
}
