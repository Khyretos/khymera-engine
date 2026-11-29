// Credit: see khy/MpmWater.h.
// khy::MpmWater on the GPU: what one particle hands the grid, shared by
// mpm_p2g.comp (straight to the grid) and mpm_p2g_tiled.comp (through a
// tile in shared memory). Both add exactly these integers, so the two
// give the same grid to the last bit.
#ifndef KHY_MPM_P2G_COMMON_GLSL
#define KHY_MPM_P2G_COMMON_GLSL

struct P2gParticle {
    ivec3 base;   // first node
    vec3 fx;      // position in cells from it
    vec3 w[3];    // B-spline weights per axis
    vec3 v;
    mat3 A;       // MLS-MPM's affine matrix: stress (pressure or the solid's) and C
    float T;      // temperature (Params::thermal)
};

P2gParticle p2gParticle(uint p, bool thermalPass) {
    P2gParticle q;
    vec4 xJ = particles[p * 5u + 0u];
    q.v = particles[p * 5u + 1u].xyz;
    mat3 C = mat3(particles[p * 5u + 2u].xyz, particles[p * 5u + 3u].xyz, particles[p * 5u + 4u].xyz);
    float invDx = pc.wallLo.w, dt = pc.wallHi.w;
    vec3 local = cellsOf(xJ.xyz); // inside the grid even for a NaN (task 124)
    q.base = ivec3(floor(local - 0.5));
    q.fx = local - vec3(q.base);
    q.w = vec3[3](weightsOf(q.fx.x), weightsOf(q.fx.y), weightsOf(q.fx.z));
    float k = dt * 4.0 * invDx * invDx;
    q.T = 0.0;
    bool solid = false;
    if (thermalPass) {
        vec4 t = thermal[p * 4u];
        q.T = t.x;
        solid = t.z > 0.5;
    }
    if (solid) {
        // Fixed corotated elasticity (Kirchhoff stress over density), as on the CPU.
        mat3 F = mat3(thermal[p * 4u + 1u].xyz, thermal[p * 4u + 2u].xyz, thermal[p * 4u + 3u].xyz);
        float J = determinant(F);
        float mu = heat[1].y, lambda = heat[1].z;
        mat3 tau = 2.0 * mu * (F - rotationOf(F)) * transpose(F) + mat3(lambda * (J - 1.0) * J);
        q.A = -k * (tau + heat[1].w * (C + transpose(C))) + C;
    } else {
        float pressure = pc.gravity.w * max(1.0 - xJ.w, -pc.misc.y);
        q.A = k * (mat3(pressure) - pc.misc.x * (C + transpose(C))) + C;
    }
    // A broken particle (NaN or infinity in its velocity, C, volume, F or
    // temperature) hands the grid only its mass, at rest, so no garbage
    // spreads to its neighbours; G2P then sets it right. One test for all:
    // NaN and infinity carry through the sum.
    if (!finite3(q.v + q.A[0] + q.A[1] + q.A[2] + vec3(q.T))) {
        q.v = vec3(0.0);
        q.A = mat3(0.0);
        q.T = 0.0;
    }
    return q;
}

// Node (a, b, c) of the particle's 3 x 3 x 3: momentum and mass in fixed
// point (kGridScale), and mass x temperature (kHeatScale) in .heat.
ivec4 p2gShare(P2gParticle q, int a, int b, int c, out int heatShare) {
    float weight = q.w[0][a] * q.w[1][b] * q.w[2][c];
    vec3 dpos = (vec3(a, b, c) - q.fx) * pc.origin.w;
    vec3 mom = weight * (q.v + q.A * dpos);
    heatShare = toFixed(weight * q.T, kHeatScale);
    return ivec4(toFixed(mom.x, kGridScale), toFixed(mom.y, kGridScale), toFixed(mom.z, kGridScale), toFixed(weight, kGridScale));
}

#endif
