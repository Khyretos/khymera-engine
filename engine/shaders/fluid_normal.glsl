// Screen-space fluid: the surface normal from the blurred linear depth
// (fluid_water.frag, fluid_composite.frag). Include after declaring
// `sampler2D fluidDepth` and `pc.invProj`.
//
// For each screen axis it takes the one-sided difference toward the
// neighbour on the same surface (the nearer in depth), as in van der Laan,
// Green & Sainz, "Screen Space Fluid Rendering with Curvature Flow"
// (I3D 2009). A neighbour counts only if it holds water and its depth
// jumps less than kFluidMaxSlope pixel widths (else it is another blob or
// the far side of a silhouette). With no neighbour on either side (a speck
// of water one or two pixels wide: a lone drop, the thin film on the
// floor) that axis is taken as facing the camera. Before (task 147b),
// both differences became P itself there: with both axes so, cross(P, P)
// = 0 and the normalised zero was NaN, a black dot per speck (the row along
// the tank's front lip); with one axis so, the normal lay across the view
// ray and the speck flashed sky-bright or dark.

// A neighbour this many pixel widths further in depth is another surface
// (about 83 degrees of slope: steeper is a silhouette, not water).
const float kFluidMaxSlope = 8.0;

vec3 fluidViewPosAt(vec2 uv, float z) {
    vec4 v = pc.invProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec3 dir = v.xyz / v.w;
    return dir / -dir.z * z; // the point at linear depth z along the pixel's ray
}

// The one-sided difference along one axis at one distance (stepUv), or
// false when neither neighbour is on the same surface.
bool fluidAxisDeltaAt(vec2 uv, vec3 P, float z, vec2 stepUv, out vec3 d) {
    vec3 facing = fluidViewPosAt(uv + stepUv, z) - P;
    float limit = kFluidMaxSlope * length(facing);
    float zf = texture(fluidDepth, uv + stepUv).r;
    float zb = texture(fluidDepth, uv - stepUv).r;
    bool okF = zf > 0.0 && abs(zf - z) < limit;
    bool okB = zb > 0.0 && abs(zb - z) < limit;
    vec3 dF = fluidViewPosAt(uv + stepUv, zf) - P;
    vec3 dB = P - fluidViewPosAt(uv - stepUv, zb);
    d = facing;
    if (okF && okB) d = abs(zb - z) < abs(zf - z) ? dB : dF;
    else if (okF) d = dF;
    else if (okB) d = dB;
    return okF || okB;
}

// The difference along one axis: over wideSteps steps where the surface
// reaches that far (the bumps the blur leaves average out, so the glint
// and the sky reflection don't flicker from pixel to pixel), else over one
// step (edges stay sharp), else facing the camera. wideSteps 1: one step.
vec3 fluidAxisDelta(vec2 uv, vec3 P, float z, vec2 stepUv, float wideSteps) {
    vec3 d;
    if (wideSteps > 1.0 && fluidAxisDeltaAt(uv, P, z, stepUv * wideSteps, d)) return d / wideSteps;
    fluidAxisDeltaAt(uv, P, z, stepUv, d);
    return d;
}

// View-space normal, facing the camera (view space looks down -z).
vec3 fluidViewNormal(vec2 uv, vec3 P, float z, vec2 stepUv, float wideSteps) {
    vec3 n = cross(fluidAxisDelta(uv, P, z, vec2(stepUv.x, 0.0), wideSteps), fluidAxisDelta(uv, P, z, vec2(0.0, stepUv.y), wideSteps));
    float len2 = dot(n, n);
    if (!(len2 > 1e-30)) return vec3(0.0, 0.0, 1.0); // also catches NaN
    n *= inversesqrt(len2);
    return n.z < 0.0 ? -n : n;
}
