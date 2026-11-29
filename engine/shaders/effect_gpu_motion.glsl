#ifndef KHY_EFFECT_GPU_MOTION_GLSL
#define KHY_EFFECT_GPU_MOTION_GLSL
// Where a GPU particle is at a time (khy::ParticleEffects, ENG-G18 part 4 and
// ENG-F11), shared by effect_gpu.vert (the particle), effect_trail_gpu.vert
// (its trail: the same formula at earlier times) and effect_sort.comp (its
// distance, for drawing see-through ones back to front). The CPU copy is
// engine/src/ParticleMotion.cpp: change both together.
//
// Before including, define PARTICLE_SET, and RECORD_BINDING and STATE_BINDING
// for the records and the stepped state.

struct GpuParticle {
    vec4 posBirth;     // xyz = where it was born, w = birth time (s)
    vec4 velLife;      // xyz = velocity at birth, w = life (s)
    vec4 colorOpacity; // rgb = colour, a = opacity
    vec4 colorEnd;     // rgb = colour it fades to (x < 0: none), a = flake shape / ring flat (1)
    vec4 motion;       // drag, rise, growth, spin
    vec4 shape;        // radius, stretch (spark) or thickness (ring), flutter, floor
    vec4 turn;         // angle, flip angle, flip, seed
    vec4 swirl;        // xyz = origin, w = vortex
    vec4 step;         // attract, turbulence, turbulence size, flags (1 = stepped, 2 = collides, 4 = trail)
    vec4 trail;        // x = seconds of trail behind it (0: none), y = its width as a fraction of the radius
};
layout(std430, set = PARTICLE_SET, binding = RECORD_BINDING) readonly buffer Particles { GpuParticle particles[]; };
struct Stepped {
    vec4 posBirth; // xyz = where it is now, w = the birth time this state belongs to
    vec4 velRest;  // xyz = velocity, w = 1 when it came to rest on something
};
layout(std430, set = PARTICLE_SET, binding = STATE_BINDING) readonly buffer States { Stepped states[]; };

const int kSmoke = 0;
const int kSpark = 1;
const int kGlow = 2;
const int kFlake = 3;
const int kRing = 4;

// v' = a - k v from v0: offset after t, and velocity.
void dragged(float k, vec3 a, vec3 v0, float t, out vec3 x, out vec3 v) {
    if (k < 1e-4) {
        v = v0 + a * t;
        x = v0 * t + 0.5 * a * t * t;
        return;
    }
    float e = exp(-k * t);
    vec3 terminal = a / k;
    v = terminal + (v0 - terminal) * e;
    x = terminal * t + (v0 - terminal) * ((1.0 - e) / k);
}

struct ParticleNow {
    vec3 pos, v;
    float t;          // its age (s)
    float radius, angle, flipAngle;
    bool alive;       // false: not born yet, dead, not stepped yet, or a spark that reached its floor
    bool stepped;
    bool landed;      // a stepped particle that came to rest
};

bool particleStepped(GpuParticle p) { return (int(p.step.w + 0.5) & 1) != 0; }

// Particle `i` of a ring of kind `kind` at `time` (the sim's clock), in `wind`.
// A stepped particle only knows where it is now: at any time its state's.
ParticleNow particleAt(uint i, int kind, float time, vec3 wind) {
    GpuParticle p = particles[i];
    ParticleNow n;
    n.t = time - p.posBirth.w;
    n.alive = n.t >= 0.0 && n.t < p.velLife.w;
    n.stepped = particleStepped(p);
    n.landed = false;
    float t = max(n.t, 0.0);
    float drag = p.motion.x, rise = p.motion.y, growth = p.motion.z, spin = p.motion.w;
    n.radius = p.shape.x;
    n.angle = p.turn.x;
    n.flipAngle = p.turn.y;
    vec3 x = vec3(0.0), v = p.velLife.xyz;
    if (kind == kSmoke || kind == kGlow) {
        dragged(drag, drag * wind + vec3(0.0, rise, 0.0), p.velLife.xyz, t, x, v);
        n.radius += growth * (1.0 - exp(-0.6 * t)) / 0.6;
        n.angle += spin * t;
    } else if (kind == kSpark) {
        dragged(drag, vec3(0.0, rise, 0.0), p.velLife.xyz, t, x, v);
    } else if (kind == kFlake) {
        vec3 xa, va, xb, vb;
        dragged(drag, drag * vec3(wind.x, 0.0, wind.z), vec3(p.velLife.x, 0.0, p.velLife.z), t, xa, va);
        dragged(0.5 * drag, vec3(0.0, rise, 0.0), vec3(0.0, p.velLife.y, 0.0), t, xb, vb);
        x = xa + xb;
        v = va + vb;
        float px = p.turn.w * 6.2831853, pz = p.turn.w * 9.1;
        x.x += p.shape.z * (cos(px) - cos(2.3 * t + px)) / 2.3;
        x.z += p.shape.z * (sin(1.7 * t + pz) - sin(pz)) / 1.7;
        n.angle += spin * t;
        n.flipAngle += p.turn.z * t;
    } else {
        x = p.velLife.xyz * t;
        n.radius += growth * t;
    }
    vec3 pos = p.posBirth.xyz + x;
    if (n.stepped) {
        Stepped s = states[i];
        if (s.posBirth.w != p.posBirth.w) n.alive = false; // not stepped yet
        pos = s.posBirth.xyz;
        v = s.velRest.xyz;
        n.landed = s.velRest.w > 0.5 || (kind == kFlake && v == vec3(0.0));
    } else if (p.swirl.w != 0.0) {
        vec2 r = pos.xz - p.swirl.xz;
        float a = p.swirl.w * t / max(length(r), 0.05);
        float c = cos(a), s = sin(a);
        pos.xz = p.swirl.xz + vec2(r.x * c - r.y * s, r.x * s + r.y * c);
        v.xz = vec2(v.x * c - v.z * s, v.x * s + v.z * c);
    }
    if (!n.stepped && kind == kSpark && pos.y <= p.shape.w + 0.02) n.alive = false; // landed: rain hitting the ground is gone
    if (!n.stepped && kind == kFlake) pos.y = max(pos.y, p.shape.w + 1e-3);
    n.pos = pos;
    n.v = v;
    return n;
}

// Its colour and fade at age t (the CPU's ParticleEffects::build()).
void particleLook(GpuParticle p, int kind, float t, out vec3 color, out float fade) {
    float u = clamp(t / p.velLife.w, 0.0, 1.0);
    fade = 1.0;
    color = p.colorOpacity.rgb;
    if (kind == kSmoke) {
        fade = min(1.0, u * 8.0) * (1.0 - u) * (1.0 - u);
    } else if (kind == kSpark) {
        fade = 1.0 - u * u;
        color *= 1.0 - 0.7 * u;
    } else if (kind == kGlow) {
        fade = min(1.0, u * 12.0) * (1.0 - u);
    } else if (kind == kFlake) {
        fade = 1.0 - max(0.0, u - 0.75) * 4.0;
    } else {
        fade = (1.0 - u) * (1.0 - u);
    }
    if (p.colorEnd.x >= 0.0) color = mix(color, p.colorEnd.rgb, u) * (kind == kSpark ? 1.0 - 0.7 * u : 1.0); // as the CPU: a spark cools twice
}

#endif
