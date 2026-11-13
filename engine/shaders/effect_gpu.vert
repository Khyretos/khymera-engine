#version 450
#extension GL_GOOGLE_include_directive : require
// Particle effects the GPU moves (kke::ParticleEffects, ENG-G18 part 4):
// each particle was written once, when it was born, into a ring of these
// records; this works out where it is now in closed form, from its birth
// and the time, with no state kept between frames. The same formulas run
// on the CPU in engine/src/ParticleMotion.cpp (tested against the stepped
// simulation): change both together. One instance per ring slot; a slot
// whose particle is not alive draws nothing. A particle stepped on the GPU
// (ENG-F11: attract, turbulence, collide) takes where it is and how fast it
// goes from its state (engine/shaders/effect_step.glsl) instead.

#include "lighting_ubo.glsl"
#include "effect_quad.glsl"

#define PARTICLE_SET 2
#define RECORD_BINDING 0
#define STATE_BINDING 1
#include "effect_gpu_motion.glsl"
// See-through kinds drawn back to front (ENG-F11): slot of the n-th to draw, from effect_sort.comp.
layout(std430, set = 2, binding = 2) readonly buffer Order { uvec2 order[]; };

layout(push_constant) uniform Frame {
    vec4 timeWind; // x = the sim's time (s), yzw = wind (m/s)
    vec4 kind;     // x = kke::ParticleSim::Kind of this ring, y = 1: draw in the order of `order`
} frame;

void main() {
    int kind = int(frame.kind.x + 0.5);
    uint index = frame.kind.y > 0.5 ? order[gl_InstanceIndex].y : uint(gl_InstanceIndex);
    GpuParticle p = particles[index];
    ParticleNow n = particleAt(index, kind, frame.timeWind.x, frame.timeWind.yzw);
    if (!n.alive) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // outside the view: nothing drawn
        return;
    }
    float t = n.t;
    vec3 pos = n.pos, v = n.v;
    float radius = n.radius, angle = n.angle, flipAngle = n.flipAngle;
    if (n.landed) flipAngle = 0.0; // landed: lies flat, face-on

    // How it looks at this point of its life: the CPU's ParticleEffects::build().
    vec3 color;
    float fade;
    particleLook(p, kind, t, color, fade);
    vec2 extra = vec2(0.0);
    if (kind == kFlake) extra = vec2(max(0.08, abs(cos(flipAngle))), p.colorEnd.a);
    else if (kind == kRing) extra = vec2(p.colorEnd.a > 0.5 ? -1.0 : -2.0, p.shape.y);
    vec3 streak = kind == kSpark ? v * p.shape.y + vec3(0.0, 1e-3, 0.0) : vec3(0.0);
    effectQuad(pos, color, vec4(radius, p.colorOpacity.a * fade, angle, p.turn.w), streak, extra, kCorners[gl_VertexIndex]);
}
