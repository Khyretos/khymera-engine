// Credit: see kke/MpmWater.h.
// kke::MpmWater on the GPU (kke::MpmWaterGpu, engine/src/MpmWaterGpu.cpp):
// what the four passes share. The CPU's copy is engine/src/MpmWater.cpp;
// keep the two the same.
#ifndef KKE_MPM_COMMON_GLSL
#define KKE_MPM_COMMON_GLSL

// Per particle, 5 vec4: position + volume J, velocity, then the velocity
// gradient C by columns.
layout(std430, set = 0, binding = 0) buffer Particles { vec4 particles[]; };
// Per node, 4 ints: momentum (then velocity, as float bits) and mass,
// in fixed point (kGridScale) while particles write them.
layout(std430, set = 0, binding = 1) buffer Grid { int grid[]; };
// Per body, 8 vec4 (MpmWaterGpu's packBody): position + shape (1 = sphere),
// rotation (x, y, z, w), half extents + 1 / mass, velocity + friction,
// angular velocity, 1 / inertia (body axes), and the step's velocity
// changes so far (linear, angular).
layout(std430, set = 0, binding = 2) buffer Bodies { vec4 bodies[]; };
// Per body, 8 ints: this substep's impulse and angular impulse (kImpulseScale).
layout(std430, set = 0, binding = 3) buffer Impulses { int impulses[]; };
// The step's result for the CPU: the fastest particle's speed (float
// bits), then per particle position + J and velocity.
// With melting and freezing (Params::thermal; misc2.w = 1), 3 vec4 a
// particle: and temperature, melt progress, solid (1) or liquid (0).
layout(std430, set = 0, binding = 4) buffer Out { uint maxSpeedBits; uint pad0, pad1, pad2; vec4 outParticles[]; };
// Params::thermal, per particle 4 vec4: temperature, melt progress, solid
// (1) or liquid (0), unused; then the solid's deformation gradient F by
// columns. A placeholder when the water has no temperature.
layout(std430, set = 0, binding = 5) buffer Thermal { vec4 thermal[]; };
// Params::thermal, per node: mass x temperature in fixed point
// (kHeatScale) while particles write it, then the node's temperature (float bits).
layout(std430, set = 0, binding = 6) buffer GridHeat { int gridHeat[]; };
// Params::thermal, the step's heat settings (MpmWaterGpu's packHeat):
// heat[0] = melt point, latent heat, diffusion share, air temperature;
// heat[1] = air share, mu, lambda, the solid's damping (all a substep's);
// heat[2] = heat zones (count), unused x3; heat[3 + 2 z] = zone z's low
// corner + temperature, heat[4 + 2 z] its high corner + rate (1/s);
// heat[kBodyHeatAt + b] = body b's temperature, heat rate (1/s).
layout(std430, set = 0, binding = 7) readonly buffer Heat { vec4 heat[]; };
// The particles sorted by grid block (kBlock cells a side), once a step
// (mpm_sort_count, mpm_sort_scan, mpm_sort_scatter): particle indices,
// block by block. P2G and G2P walk the particles in this order, so the
// threads of a workgroup work on neighbouring nodes (pc.sort.x = 1).
layout(std430, set = 0, binding = 8) buffer Order { uint order[]; };
// Per block: its particle count, then (after the scan) where its
// particles start in Order, then (after the scatter) where they end.
layout(std430, set = 0, binding = 9) buffer BlockCount { uint blockCount[]; };

layout(push_constant) uniform Push {
    vec4 origin;   // xyz = grid node (0, 0, 0), w = cell size
    vec4 wallLo;   // xyz = the tank's low corner, w = 1 / cell size
    vec4 wallHi;   // xyz = its high corner, w = substep (s)
    vec4 gravity;  // xyz, w = sound speed squared
    ivec4 dims;    // xyz = nodes per axis, w = particles
    vec4 misc;     // x = viscosity, y = tension (the most pull, as 1 - J), z = 1 - wall friction, w = speed cap
    vec4 misc2;    // x = particle mass (kg), y = bodies, z = 1: write Out (the step's last substep)
    ivec4 sort;    // x = 1: P2G and G2P walk Order (else particle by particle); yzw = blocks per axis
} pc;

const float kGridScale = 524288.0;   // MpmWaterGpu::kGridScale (2^19)
const float kImpulseScale = 16384.0; // MpmWaterGpu::kImpulseScale (2^14)
const float kBodyBand = 0.5;         // engine/src/MpmWater.cpp's
const float kHeatScale = 4096.0;     // MpmWaterGpu::kHeatScale (2^12): mass x degrees, 8 particles at 1000 C fit
const int kMaxHeatZones = 32;        // MpmWaterGpu::kMaxHeatZones
const int kBodyHeatAt = 3 + 2 * kMaxHeatZones;

bool thermalOn() { return pc.misc2.w > 0.5; }

// The rotation in F's polar decomposition (F = R S): Higham's iteration,
// as MpmWater.cpp's rotationOf.
mat3 rotationOf(mat3 F) {
    mat3 R = F;
    for (int i = 0; i < 8; ++i) {
        if (abs(determinant(R)) < 1e-8) return mat3(1.0);
        R = 0.5 * (R + transpose(inverse(R)));
    }
    return R;
}

// The invocation's index over a 2D dispatch of 64-wide groups (65,535
// groups along x at most; the CPU spreads bigger counts over y).
uint flatIndex() { return (gl_WorkGroupID.y * gl_NumWorkGroups.x + gl_WorkGroupID.x) * 64u + gl_LocalInvocationID.x; }

int toFixed(float v, float scale) { return int(floor(v * scale + 0.5)); }

int nodeIndex(ivec3 c) { return (c.z * pc.dims.y + c.y) * pc.dims.x + c.x; }

// Task 124, shader safety: a broken number never becomes a grid index.
// Robust buffer access is off on our device, so an index outside the grid
// is a write anywhere in GPU memory, the kind of bug that froze a new AMD
// driver (an index clamped at the top but not the bottom). A NaN position
// passes every wall test (NaN < x is false) and int(floor(NaN)) is
// undefined in SPIR-V, so the checks look at the bits, which no float
// optimisation can fold away.
bvec3 isNan3(vec3 v) { return greaterThan(floatBitsToUint(v) & uvec3(0x7fffffffu), uvec3(0x7f800000u)); }
// Not NaN and not infinite: the exponent bits are not all set.
bool finite3(vec3 v) { return all(lessThan(floatBitsToUint(v) & uvec3(0x7fffffffu), uvec3(0x7f800000u))); }

// A particle's spot in cells from node (0, 0, 0), always where its
// 3 x 3 x 3 fits in the grid: NaN counts as at the low wall, anything else
// outside is pulled in. Particles are kept inside the walls, two cells
// from the grid's edge (MpmWater's origin and dims), so for every sane
// particle this changes nothing, to the last bit.
vec3 cellsOf(vec3 x) {
    vec3 local = (x - pc.origin.xyz) * pc.wallLo.w;
    local = mix(local, (pc.wallLo.xyz - pc.origin.xyz) * pc.wallLo.w, isNan3(local));
    // floor(local - 0.5) <= dims - 3: the last node, base + 2, is inside.
    return clamp(local, vec3(0.5), vec3(pc.dims.xyz) - 1.5625);
}

// A particle's first node (the low corner of its 3 x 3 x 3).
ivec3 baseOf(vec3 x) { return ivec3(floor(cellsOf(x) - 0.5)); }

// Sorting: blocks of kBlock x kBlock x kBlock cells, x fastest (so a run
// of particles that spills over into the next block stays close by).
const int kBlock = 4;
uint blockIndexOf(vec3 x) {
    ivec3 b = clamp(baseOf(x), ivec3(0), pc.dims.xyz - 1) / kBlock;
    return uint((b.z * pc.sort.z + b.y) * pc.sort.y + b.x);
}

// The particle the index'th thread works on: in block order when sorted.
uint particleAt(uint index) { return pc.sort.x != 0 ? order[index] : index; }

vec3 weightsOf(float fx) {
    float a = 1.5 - fx, b = fx - 1.0, c = fx - 0.5;
    return vec3(0.5 * a * a, 0.75 - b * b, 0.5 * c * c);
}

vec3 quatRotate(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
vec4 quatConj(vec4 q) { return vec4(-q.xyz, q.w); }
mat3 quatMatrix(vec4 q) {
    return mat3(quatRotate(q, vec3(1, 0, 0)), quatRotate(q, vec3(0, 1, 0)), quatRotate(q, vec3(0, 0, 1)));
}

// Signed distance to body b (negative inside) and the outward normal.
float bodyDistance(int b, vec3 p, out vec3 normal) {
    vec4 posShape = bodies[b * 8 + 0];
    vec4 q = bodies[b * 8 + 1];
    vec3 halfSize = bodies[b * 8 + 2].xyz;
    vec3 r = p - posShape.xyz;
    if (posShape.w > 0.5) {
        float len = length(r);
        normal = len > 1e-6 ? r / len : vec3(0.0, 1.0, 0.0);
        return len - halfSize.x;
    }
    vec3 local = quatRotate(quatConj(q), r);
    vec3 d = abs(local) - halfSize;
    vec3 o = max(d, vec3(0.0));
    float outside = length(o);
    vec3 n;
    if (outside > 0.0) {
        n = o / outside * sign(local);
    } else {
        int axis = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
        n = vec3(0.0);
        n[axis] = local[axis] < 0.0 ? -1.0 : 1.0;
    }
    normal = quatRotate(q, n);
    return outside + min(max(d.x, max(d.y, d.z)), 0.0);
}

#endif
