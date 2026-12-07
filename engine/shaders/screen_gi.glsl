// Credit: see khy/ScreenGi.h. AO-A speed-ups follow CORTAO (MIT, Daniel Isheden, 2026) and the visibility bitmask paper (Therrien et al. 2023).
// Screen-space global illumination with a visibility bitmask (ENG-F01):
// one invocation per pixel of the half-resolution GI image. The GPU copy of
// khy::screenGi (engine/src/ScreenGi.cpp, tested there): change both
// together. Fixed slice directions and sample distances, the same for every
// pixel and frame: no noise, nothing to blend over frames
// (docs/RENDERING_PRINCIPLES.md). screen_gi.comp and screen_gi_ms.comp
// include it, the latter reading sample 0 of a multisampled depth.

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 0) uniform sampler2D sceneLight; // this frame's scene light (single sample)
#ifdef DEPTH_MS
layout(set = 0, binding = 1) uniform sampler2DMS sceneDepth;
float depthAt(ivec2 p) { return texelFetch(sceneDepth, p, 0).r; }
#else
layout(set = 0, binding = 1) uniform sampler2D sceneDepth;
float depthAt(ivec2 p) { return texelFetch(sceneDepth, p, 0).r; }
#endif
layout(set = 0, binding = 2, rgba16f) uniform writeonly image2D giOut;   // rgb = bounce, a = visibility
layout(set = 0, binding = 3, r32f) uniform writeonly image2D giDepthOut; // view depth (m), 0 = sky

layout(push_constant) uniform Push {
    mat4 invProj;   // the frame's projection (Vulkan's flipped Y), inverted
    vec4 sizeRadius; // xy = full-resolution size, z = radius (m), w = thickness (m)
    vec4 counts;     // x = slices, y = steps, z = focal length in pixels (full resolution)
} pc;

const float PI = 3.14159265;

#ifdef NOISY
// AO-C (only with TAA or FSR 2 on, never the default): the slice directions and step distances get a per-pixel,
// per-frame random offset, a few samples each frame, and the temporal filter averages the grain away.
// pc.counts.w = the frame seed. Without a temporal filter this mode is not offered (ApplicationVulkan.cpp).
float hash12(vec2 p, float seed) {
    vec3 q = fract(vec3(p.xyx) * 0.1031 + seed * 0.0617);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
#endif

#ifdef SHADE_ONLY
// AO-B: 16 rays over the cosine-weighted hemisphere (equal share of the light each), golden-angle spiral, tangent space.
const vec3 kRay[16] = vec3[16](
    vec3(0.17678, 0.00000, 0.98425),
    vec3(-0.22577, 0.20683, 0.95197),
    vec3(0.03456, -0.39377, 0.91856),
    vec3(0.28457, 0.37117, 0.88388),
    vec3(-0.52222, -0.09237, 0.84779),
    vec3(0.49470, -0.31468, 0.81009),
    vec3(-0.16547, 0.61553, 0.77055),
    vec3(-0.31556, -0.60759, 0.72887),
    vec3(0.68464, 0.25003, 0.68465),
    vec3(-0.71226, 0.29401, 0.63738),
    vec3(0.34335, -0.73373, 0.58630),
    vec3(0.25373, 0.80893, 0.53033),
    vec3(-0.76475, -0.44319, 0.46771),
    vec3(0.89713, -0.19723, 0.39528),
    vec3(-0.54751, 0.77877, 0.30619),
    vec3(-0.12649, -0.97609, 0.17678));
#endif


// View-space position of full-resolution pixel p (its centre), or w = 0 for the sky.
// AO-A (after CORTAO, MIT, Isheden 2026): a perspective projection has no mixing of x and y into z or w, so the inverse
// is two multiply-adds per axis and one for w instead of the 4x4 product each of the 64 samples used to do.
vec4 viewPos(ivec2 p) {
    float d = depthAt(p);
    if (d >= 1.0) return vec4(0.0);
    vec2 ndc = (vec2(p) + 0.5) / pc.sizeRadius.xy * 2.0 - 1.0;
    float w = pc.invProj[2][3] * d + pc.invProj[3][3];
    vec3 v = vec3(pc.invProj[0][0] * ndc.x + pc.invProj[3][0], pc.invProj[1][1] * ndc.y + pc.invProj[3][1], pc.invProj[2][2] * d + pc.invProj[3][2]);
    return vec4(v / w, 1.0);
}

// atan(y, x) from a polynomial (max error 2e-4 rad (checked on 2M angles), far below one of the 32 sectors):
// the two library atan calls per sample were the costliest instructions of the loop.
float fastAtan2(float y, float x) {
    float ax = abs(x), ay = abs(y);
    float mx = max(ax, ay), mn = min(ax, ay);
    float a = mn / max(mx, 1e-30);
    float s = a * a;
    float r = ((-0.0464964749 * s + 0.15931422) * s - 0.327622764) * s * a + a;
    if (ay > ax) r = 1.57079637 - r;
    if (x < 0.0) r = 3.14159274 - r;
    return y < 0.0 ? -r : r;
}

uint sectors(float t0, float t1) {
    if (t1 <= t0) return 0u;
    int i0 = clamp(int(floor(t0 * 32.0)), 0, 32);
    int i1 = clamp(int(ceil(t1 * 32.0)), 0, 32);
    if (i1 <= i0) return 0u;
    uint run = i1 - i0 == 32 ? 0xffffffffu : (1u << uint(i1 - i0)) - 1u;
    return run << uint(i0);
}

float sectorOf(float a, float n) { return 0.5 + 0.5 * sin(clamp(a - n, -0.5 * PI, 0.5 * PI)); }

void main() {
    ivec2 half_ = ivec2(gl_GlobalInvocationID.xy);
    ivec2 outSize = imageSize(giOut);
    if (half_.x >= outSize.x || half_.y >= outSize.y) return;
    ivec2 full = ivec2(pc.sizeRadius.xy);
    ivec2 p = min(half_ * 2, full - 1);
    vec4 c = viewPos(p);
    if (c.w == 0.0) {
        imageStore(giOut, half_, vec4(0.0, 0.0, 0.0, 1.0));
        imageStore(giDepthOut, half_, vec4(0.0));
        return;
    }
    // The normal from the depth around it: on each axis the side nearer in depth (no smearing across edges).
    vec4 r = viewPos(min(p + ivec2(1, 0), full - 1)), l = viewPos(max(p - ivec2(1, 0), ivec2(0)));
    vec4 u = viewPos(max(p - ivec2(0, 1), ivec2(0))), dn = viewPos(min(p + ivec2(0, 1), full - 1));
    vec3 dx = (r.w == 0.0 || (l.w != 0.0 && abs(l.z - c.z) < abs(r.z - c.z))) ? c.xyz - l.xyz : r.xyz - c.xyz;
    vec3 dy = (dn.w == 0.0 || (u.w != 0.0 && abs(u.z - c.z) < abs(dn.z - c.z))) ? c.xyz - u.xyz : dn.xyz - c.xyz;
    vec3 normal = normalize(cross(dy, dx));
    if (dot(normal, -c.xyz) < 0.0) normal = -normal;

#ifdef SHADE_ONLY
    // AO-B "shade only (fast)", after CORTAO (MIT, Daniel Isheden, 2026): each depth sample is a small disc (a ball with the
    // pixel's footprint as radius) that blocks the rays of the 16 it covers; the blocked bits are OR-ed, shade = bits / 16.
    // Fixed spiral, same for every pixel and frame: no noise. No bounce light (no scene-light read), bounce = 0.
    {
        float depthS = -c.z;
        vec3 Ps = c.xyz + normal * (0.002 * depthS);
        float radiusS = pc.sizeRadius.z;
        int samples = int(pc.counts.x) * int(pc.counts.y) * 2; // as many as the bounce pass takes: a sparse fixed spiral misses walls (tests/test_screen_gi.cpp)
        float radiusPx = radiusS * pc.counts.z / depthS;
        vec3 up = abs(normal.z) < 0.9 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
        vec3 tx = normalize(cross(up, normal)), ty = cross(normal, tx);
        vec3 rays[16]; // the 16 rays in view space, once per pixel
        for (int i = 0; i < 16; ++i) rays[i] = kRay[i].x * tx + kRay[i].y * ty + kRay[i].z * normal;
        uint blocked = 0u;
        for (int k = 0; k < samples; ++k) {
            float f = (float(k) + 0.5) / float(samples);
            float dist = max(1.5, radiusPx * f * f);
            float ang = float(k) * 2.39996323;
            ivec2 q = ivec2(floor(vec2(p) + vec2(cos(ang), -sin(ang)) * dist + 0.5));
            if (q.x < 0 || q.y < 0 || q.x >= full.x || q.y >= full.y) continue;
            vec4 sp = viewPos(q);
            if (sp.w == 0.0) continue;
            float rs = 0.5 * dist * depthS / pc.counts.z + 0.01; // the ball: half the world size of the step, a hair more
            vec3 centre = sp.xyz + normalize(sp.xyz) * rs - Ps;
            float len = length(centre);
            if (len > radiusS || len < 1e-4) continue;
            vec3 dir = centre / len;
            float cosA = sqrt(max(0.0, 1.0 - min(1.0, (rs * rs) / (len * len))));
            for (int i = 0; i < 16; ++i) {
                if (dot(rays[i], dir) > cosA) blocked |= 1u << uint(i);
            }
        }
        imageStore(giOut, half_, vec4(0.0, 0.0, 0.0, 1.0 - float(bitCount(blocked)) / 16.0));
        imageStore(giDepthOut, half_, vec4(depthS));
        return;
    }
#endif
    float depth = -c.z;
    vec3 P = c.xyz + normal * (0.002 * depth);
    vec3 V = normalize(-P);
    float radius = pc.sizeRadius.z, thickness = pc.sizeRadius.w;
    int slices = int(pc.counts.x), steps = int(pc.counts.y);
    float radiusPx = radius * pc.counts.z / depth;
    vec3 bounce = vec3(0.0);
    float visible = 0.0, weight = 0.0;
    for (int i = 0; i < slices; ++i) {
#ifdef NOISY
        float phi = (float(i) + hash12(vec2(p), pc.counts.w)) * PI / float(slices);
#else
        float phi = (float(i) + 0.5) * PI / float(slices);
#endif
        // View space has y up; the image has y down (the flipped projection).
        vec3 dir = vec3(cos(phi), sin(phi), 0.0);
        vec3 side = dir - V * dot(dir, V);
        if (length(side) < 1e-5) continue;
        vec3 T = normalize(side);
        vec3 axis = cross(V, T);
        vec3 np = normal - axis * dot(normal, axis);
        float len = length(np);
        if (len < 1e-4) continue;
        float n = fastAtan2(dot(np, T), dot(np, V));
        uint occluded = 0u;
        vec3 light = vec3(0.0);
        for (int s = 0; s < 2; ++s) {
            float sgn = s == 0 ? 1.0 : -1.0;
            for (int k = 0; k < steps; ++k) {
#ifdef NOISY
                float jit = hash12(vec2(p) + vec2(17.0 * float(i) + 3.0 * float(s), 5.0 * float(k)), pc.counts.w + 1.0);
                float f = (float(k) + 0.25 + 0.75 * jit) / float(steps);
                float dist = max(float(k) + 1.0, radiusPx * f * f);
#else
                float f = float(k + 1) / float(steps);
                float dist = max(float(k + 1), radiusPx * f * f);
#endif
                ivec2 q = ivec2(floor(vec2(p) + vec2(sgn * dir.x, -sgn * dir.y) * dist + 0.5));
                if (q.x < 0 || q.y < 0 || q.x >= full.x || q.y >= full.y) break;
                vec4 sp = viewPos(q);
                if (sp.w == 0.0) continue;
                vec3 front = sp.xyz - P;
                if (length(front) > radius) continue;
                float tf = sectorOf(fastAtan2(dot(front, T), dot(front, V)), n);
                vec3 back = sp.xyz + normalize(sp.xyz) * thickness - P;
                float tb = sectorOf(fastAtan2(dot(back, T), dot(back, V)), n);
                uint bits = sectors(min(tf, tb), max(tf, tb));
                uint fresh = bits & ~occluded;
                if (fresh != 0u) light += texelFetch(sceneLight, q, 0).rgb * (float(bitCount(fresh)) / 32.0);
                occluded |= bits;
            }
        }
        bounce += light * len;
        visible += (1.0 - float(bitCount(occluded)) / 32.0) * len;
        weight += len;
    }
    vec4 gi = weight > 0.0 ? vec4(bounce / weight, visible / weight) : vec4(0.0, 0.0, 0.0, 1.0);
    imageStore(giOut, half_, gi);
    imageStore(giDepthOut, half_, vec4(depth));
}
