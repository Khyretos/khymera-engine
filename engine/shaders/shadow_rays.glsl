// Ray-traced sun shadows (ENG-F07, khy::ShadowRayPass; khy/ShadowRays.h):
// after the frame, a ray towards the sun from each surface the setting
// traces, through the frame's khy::RayScene. Writes how lit it is and its
// view depth, for the next frame's lit shaders (lighting_ubo.glsl
// shadowRayAt). #include after #version, DEPTH_MS, SOFTWARE_RAYS (no ray
// query: the compute BVH tracer of ENG-F86) and the extensions.
layout(local_size_x = 8, local_size_y = 8) in;

#ifdef DEPTH_MS
layout(set = 0, binding = 0) uniform sampler2DMS sceneDepth;
float depthAt(ivec2 p) { return texelFetch(sceneDepth, p, 0).r; }
#else
layout(set = 0, binding = 0) uniform sampler2D sceneDepth;
float depthAt(ivec2 p) { return texelFetch(sceneDepth, p, 0).r; }
#endif
// r = lit by the sun 0..1, g = view depth (m), 0 = nothing traced, b = lit by the ray-shadowed point light 0..1
// (khy::Light::rayShadows; -1 = no ray to it), a = 1 when the sun's ray was cast.
layout(set = 0, binding = 1, rgba16f) uniform writeonly image2D shadowOut;

#ifdef SOFTWARE_RAYS
// No ray query (ENG-F86): the same rays through RayScene's software buffers (engine/shaders/sw_rays.glsl).
layout(set = 0, binding = 2) uniform Rays {
    mat4 viewToWorld;  // inverse view
    vec4 sunDirection; // xyz = towards the sun
    vec4 sunColor;
    vec4 ambient;      // w = 1: classic ray tracing
} rays;
#define SW_SET 0
#define SW_NODES 3
#define SW_TRIS 4
#define SW_DYN_NODES 5
#define SW_DYN_PRIMS 6
#define SW_INSTANCES 7
#define SW_GRID 8
#include "sw_rays.glsl"
// As ray_trace.glsl's: from just off the surface (0.02 m) to 200 m.
bool sunBlocked(vec3 p) {
    vec3 d = gridS.xyz;
    return swOccluded(p + d * 0.02, d, 200.0);
}
#else
#define RAY_SET 0
#define RAY_TLAS 2
#define RAY_MATERIALS 3
#define RAY_PARAMS 4
#include "ray_trace.glsl"
#endif

layout(push_constant) uniform Push {
    mat4 invProj; // inverse of the frame's projection (Vulkan's flipped Y)
    vec4 limits;  // xy = size in pixels, z = KHY's nearest traced distance, w = the farthest (m)
    vec4 point;   // the ray-shadowed point light (task 133c): xyz where it is, w its range (0 = none)
    vec4 pointOpts; // x = how far short of it the rays stop (its lamp's body), metres
} pc;

#ifndef SOFTWARE_RAYS
// Whether anything is between p and the point `to`, stopping `near` short of it (the lamp's own body).
bool pointBlocked(vec3 p, vec3 to, float near) {
    vec3 d = to - p;
    float len = length(d);
    if (len <= near + 0.03) return false;
    return rayBlocked(p, d / len, 0.02, len - near);
}
#endif

vec4 viewPos(ivec2 p) {
    float d = depthAt(p);
    if (d >= 1.0) return vec4(0.0);
    vec2 ndc = (vec2(p) + 0.5) / pc.limits.xy * 2.0 - 1.0;
    vec4 v = pc.invProj * vec4(ndc, d, 1.0);
    return vec4(v.xyz / v.w, 1.0);
}

void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    ivec2 full = ivec2(pc.limits.xy);
    if (p.x >= full.x || p.y >= full.y) return;
    vec4 c = viewPos(p);
    float dist = length(c.xyz);
    // khy::shadowRayTraced: classic traces everything in reach, KHY only past the shadow map.
    bool classic = rays.ambient.w > 0.5;
    bool sunTraced = c.w != 0.0 && dist <= pc.limits.w && (classic || dist >= pc.limits.z);
    // The ray-shadowed point light: every pixel in its reach, near or far (hardware rays only).
    bool pointTraced = false;
#ifndef SOFTWARE_RAYS
    vec3 pointPos = pc.point.xyz;
    if (c.w != 0.0 && pc.point.w > 0.0) {
        vec3 wp = (rays.viewToWorld * vec4(c.xyz, 1.0)).xyz;
        pointTraced = distance(wp, pointPos) < pc.point.w;
    }
#endif
    if (!sunTraced && !pointTraced) {
        imageStore(shadowOut, p, vec4(0.0, 0.0, -1.0, 0.0));
        return;
    }
    // The normal from the depth around it (as reflect.glsl does), to start the ray just off the surface.
    vec4 r = viewPos(min(p + ivec2(1, 0), full - 1)), l = viewPos(max(p - ivec2(1, 0), ivec2(0)));
    vec4 u = viewPos(max(p - ivec2(0, 1), ivec2(0))), dn = viewPos(min(p + ivec2(0, 1), full - 1));
    vec3 dx = (r.w == 0.0 || (l.w != 0.0 && abs(l.z - c.z) < abs(r.z - c.z))) ? c.xyz - l.xyz : r.xyz - c.xyz;
    vec3 dy = (dn.w == 0.0 || (u.w != 0.0 && abs(u.z - c.z) < abs(dn.z - c.z))) ? c.xyz - u.xyz : dn.xyz - c.xyz;
    vec3 N = normalize(cross(dy, dx));
    if (dot(N, -c.xyz) < 0.0) N = -N;
    vec3 worldPos = (rays.viewToWorld * vec4(c.xyz, 1.0)).xyz;
    vec3 worldN = normalize(mat3(rays.viewToWorld) * N);
    vec3 start = worldPos + worldN * (0.02 + 0.002 * dist);
    float lit = 0.0;
    if (sunTraced) {
        vec3 sun = normalize(rays.sunDirection.xyz);
        // Facing away from the sun: in its own shadow, no ray needed.
        lit = dot(worldN, sun) <= 0.0 ? 0.0 : (sunBlocked(start) ? 0.0 : 1.0);
    }
    float pointLit = -1.0;
#ifndef SOFTWARE_RAYS
    if (pointTraced) {
        // Facing away from the light: in its own shadow (the lit shader's N.L is 0 there anyway).
        if (dot(worldN, pointPos - worldPos) <= 0.0) {
            pointLit = 0.0;
        } else if (pc.pointOpts.y <= 0.0) {
            pointLit = pointBlocked(start, pointPos, pc.pointOpts.x) ? 0.0 : 1.0;
        } else {
            // G861 r2: a soft edge, not a black cut-out, at the price of two rays almost everywhere. Two probes at opposite
            // rim points of a disc of the lamp's radius (facing the surface): both see the lamp = lit, neither = shadow; only
            // where they disagree (the penumbra) are 8 more rays spread over the disc. The disc turns by interleaved gradient
            // noise (finer than white noise, so the edge grain is small).
            vec3 toL = normalize(pointPos - worldPos);
            vec3 ax = normalize(cross(toL, abs(toL.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
            vec3 ay = cross(toL, ax);
            float turn = fract(52.9829189 * fract(dot(vec2(p), vec2(0.06711056, 0.00583715)))) * 6.2831853;
            vec3 rim = (ax * cos(turn) + ay * sin(turn)) * pc.pointOpts.y;
            float a0 = pointBlocked(start, pointPos + rim, pc.pointOpts.x) ? 0.0 : 1.0;
            float a1 = pointBlocked(start, pointPos - rim, pc.pointOpts.x) ? 0.0 : 1.0;
            if (a0 == a1) {
                pointLit = a0;
            } else {
                float litSum = 0.0;
                for (int k = 0; k < 8; ++k) {
                    float a = turn + float(k) * 2.3999632; // golden angle
                    float rr = sqrt((float(k) + 0.5) / 8.0) * pc.pointOpts.y;
                    vec3 target = pointPos + (ax * cos(a) + ay * sin(a)) * rr;
                    litSum += pointBlocked(start, target, pc.pointOpts.x) ? 0.0 : 1.0;
                }
                pointLit = litSum / 8.0;
            }
        }
    }
#endif
    imageStore(shadowOut, p, vec4(lit, -c.z, pointLit, sunTraced ? 1.0 : 0.0));
}
