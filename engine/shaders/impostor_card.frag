#version 450
// Credit: see src/LodChain.cpp.
#extension GL_GOOGLE_include_directive : require
// Impostors (ENG-F62): the baked view's colour and coverage (set 2 binding 0)
// and model-space normal (binding 1), lit with the same PBR as model.frag.

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragPosWorld;
layout(location = 2) in vec4 fragPosLightSpace;
layout(location = 3) in vec2 fragUV;
layout(location = 4) flat in vec2 fragKeep;
layout(location = 5) flat in vec3 fragAxisX;
layout(location = 6) flat in vec3 fragAxisY;
layout(location = 7) flat in vec3 fragAxisZ;
layout(location = 8) in vec3 fragOffset;   // the card's point, model space, from the centre (G894)
layout(location = 9) flat in vec3 fragTowards; // model space, unit: the card's facing, towards the camera
layout(location = 10) flat in vec3 fragWeights;
layout(location = 11) flat in ivec4 fragFrames01;
layout(location = 12) flat in ivec2 fragFrame2;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D albedoTexture;
layout(set = 2, binding = 1) uniform sampler2D normalTexture;

layout(push_constant) uniform PushConstants {
    mat4 card;
    vec4 material;
    vec4 tint;
    vec4 keep;
} pc;

#include "pbr_common.glsl"

// The cross-fade's pattern, as model.frag (khy::lodDitherThreshold).
float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

// As impostor_card.vert (khy::impostorFrameDirection / impostorFrameBasis).
vec3 frameDirection(ivec2 f, float frames) {
    vec2 q = vec2(f) / (frames - 1.0) * 2.0 - 1.0;
    vec2 p = vec2(q.x + q.y, q.x - q.y) * 0.5;
    return normalize(vec3(p.x, max(0.0, 1.0 - abs(p.x) - abs(p.y)), p.y));
}

// The atlas place of a point -1..1 on frame f.
vec2 frameUv(ivec2 f, vec2 local, float frames) { return (vec2(f) + vec2(local.x * 0.5 + 0.5, 0.5 - local.y * 0.5)) / frames; }

// G894: one frame's picture where the card's point falls on it; nothing outside its square (the atlas' next frame
// is there). With depth (normal.a, 1..255 = -radius..radius towards that frame's camera), the point is first moved
// along the card's view line to the surface that frame saw there (one step of parallax).
void readFrame(ivec2 f, float frames, float radius, bool depth, float weight, inout vec3 colour, inout vec3 normal, inout float cover) {
    if (weight <= 0.0) return;
    vec3 d = frameDirection(f, frames);
    vec3 ref = abs(d.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0);
    vec3 r = normalize(cross(ref, d));
    vec3 u = cross(d, r);
    vec3 p = fragOffset;
    vec2 local = vec2(dot(p, r), dot(p, u)) / radius;
    if (abs(local.x) > 1.0 || abs(local.y) > 1.0) return;
    vec4 nd = texture(normalTexture, frameUv(f, local, frames));
    // G894 r2 (phone orbit 23ff9c932: a stair-stepped outline floating round the crown, loose bits at the trunk): the
    // filtered normal.a mixed the edge's "not covered" 0 (and, far off, the mips' averages) into the depth, which read
    // as a false far surface and moved the point a long way. The depth is taken from the four base-level texels the
    // filter would use, only the covered ones; with none covered the point is not moved.
    vec4 gathered = depth ? textureGather(normalTexture, frameUv(f, local, frames), 3) : vec4(0.0);
    vec4 covered = step(vec4(0.5 / 255.0), gathered);
    float coveredCount = dot(covered, vec4(1.0));
    if (depth && coveredCount > 0.0) {
        float code = dot(gathered, covered) / coveredCount;
        float surface = ((code * 255.0 - 1.0) / 254.0 * 2.0 - 1.0) * radius;
        float along = max(dot(fragTowards, d), 0.25); // the frames blended are near the view: never edge-on
        p += fragTowards * ((surface - dot(p, d)) / along);
        local = vec2(dot(p, r), dot(p, u)) / radius;
        if (abs(local.x) > 1.0 || abs(local.y) > 1.0) return;
        nd = texture(normalTexture, frameUv(f, local, frames));
    }
    vec4 a = texture(albedoTexture, frameUv(f, local, frames));
    float wa = weight * a.a;
    colour += a.rgb * wa;
    normal += (nd.xyz * 2.0 - 1.0) * wa;
    cover += wa;
}

void main() {
    vec4 texel;
    vec3 n;
    if (pc.card[1].y > 0.5) {
        // Three frames, each where this point falls on it, weighted by how near its view is (G894).
        float frames = pc.card[1].x, radius = pc.card[0].w;
        bool depth = pc.card[1].z > 0.5;
        vec3 colour = vec3(0.0);
        vec3 normal = vec3(0.0);
        float cover = 0.0;
        readFrame(fragFrames01.xy, frames, radius, depth, fragWeights.x, colour, normal, cover);
        readFrame(fragFrames01.zw, frames, radius, depth, fragWeights.y, colour, normal, cover);
        readFrame(fragFrame2, frames, radius, depth, fragWeights.z, colour, normal, cover);
        if (cover < 0.5 * (fragWeights.x + fragWeights.y + fragWeights.z)) discard; // outside the blended outline
        texel = vec4(colour / cover, 1.0);
        n = normal / cover;
    } else {
        texel = texture(albedoTexture, fragUV);
        n = texture(normalTexture, fragUV).xyz * 2.0 - 1.0;
        if (texel.a < 0.5) discard; // outside the model's outline in this view
    }
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    if (lodDither < fragKeep.x || lodDither >= fragKeep.y) discard;
    vec3 N = normalize(fragAxisX * n.x + fragAxisY * n.y + fragAxisZ * n.z);
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    outColor = vec4(shadeSurface(albedo, pc.material.xy, N, fragPosWorld, fragPosLightSpace), reflectionMark(pc.material.y));
}
