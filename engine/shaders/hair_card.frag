#version 450
// Learned from, written anew (nothing copied):
// - Kajiya, Kay 1989, "Rendering Fur with Three Dimensional Textures" (SIGGRAPH 1989): the diffuse and tangent highlight.
// - Scheuermann 2004, "Hair Rendering and Shading" (GDC 2004): the two shifted highlights, and hair as textured cards
//   whose texture carries the strands' way (a flow map) so the highlight runs along them.
#extension GL_GOOGLE_include_directive : require
// G895 hair cards (hair_card.vert): the baked groom (khy::bakeHairCards) says where on the card there is hair
// (coverage), how far in front of the card it lies (depth), which hair (strand id), how far from its root, and which
// way it runs (flow). Lit as hair.frag lights a strand, with the flow as the strand's way. Edges by coverage: with
// MSAA a share of the samples (no pattern within a pixel's share), without it cut at half: no dither, no blending.
// The shell (cardPush.mixes.y) reads the bake's coarse levels: the hair as one soft-edged solid.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragTangent;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragUv;
layout(location = 5) in vec3 fragAcross;
layout(location = 6) in float fragS;
layout(location = 0) out vec4 outColor;

#include "pbr_common.glsl"
#define HAIR_SET 2
#include "hair_common.glsl"

layout(set = 3, binding = 0) uniform sampler2D cardSurface; // r coverage, g depth (0.5 = on the card), b strand id, a root to tip
layout(set = 3, binding = 1) uniform sampler2D cardFlow;    // rg the hairs' way across and along the card (0.5 = 0)

// HairRenderer's CardPush.
layout(push_constant) uniform CardPush {
    vec4 card;  // x = width (m), y = segments per card, z = variants in the atlas, w = mip levels
    vec4 mixes; // x = cards (0 none .. 1 all their coverage), y = shell (0 cards .. 1 solid), z = coverage cut, w = guides
} cardPush;

layout(constant_id = 255) const int kSamples = 1; // the pipeline's sample count (VulkanGpuDevice::createGraphicsPipeline)

float cardSpec(vec3 T, vec3 H, float exponent) {
    float th = dot(T, H);
    float sinTH = sqrt(max(1.0 - th * th, 0.0));
    return smoothstep(-1.0, 0.0, th) * pow(sinTH, exponent);
}

void main() {
    vec4 surf = texture(cardSurface, fragUv);
    float cover = surf.r;
    // The shell: the coarsest levels, the gaps between strands filled, the outline kept soft.
    float shell = clamp(cardPush.mixes.y, 0.0, 1.0);
    if (shell > 0.0) {
        float coarse = textureLod(cardSurface, fragUv, max(cardPush.card.w - 2.0, 0.0)).r;
        cover = mix(cover, smoothstep(0.08, 0.3, coarse), shell);
    }
    // Coming in (mixes.x 0 -> 1) the cut goes from above any coverage down to the set cut: the cards grow in where
    // they are fullest first.
    float cut = mix(1.02, clamp(cardPush.mixes.z, 0.02, 0.98), clamp(cardPush.mixes.x, 0.0, 1.0));
    float edge = max(fwidth(cover), 1e-3);
    float a = clamp((cover - cut) / edge + 0.5, 0.0, 1.0);
    int samples = clamp(kSamples, 1, 16);
    if (samples == 1) {
        if (a < 0.5) discard;
    } else {
        int covered = int(floor(a * float(samples) + 0.5));
        if (covered <= 0) discard;
        uint fullMask = (1u << uint(samples)) - 1u;
        uint mask = (1u << uint(covered)) - 1u;
        uint turn = uint((int(gl_FragCoord.x) ^ (int(gl_FragCoord.y) * 3)) & (samples - 1));
        mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
        int keep = int(mask) & gl_SampleMaskIn[0];
        if (keep == 0) discard;
        gl_SampleMask[0] = keep;
    }

    // The hairs' way on the card, into the world; the card's own way where none was baked.
    vec2 flow = texture(cardFlow, fragUv).rg * 2.0 - 1.0;
    vec3 along = normalize(fragTangent), acrossW = normalize(fragAcross);
    vec3 T = flow.x * acrossW + flow.y * along;
    T = dot(T, T) > 1e-6 ? normalize(T) : along;
    vec3 V = normalize(lighting.cameraPos.xyz - fragPosWorld);
    // The card's normal towards the camera, bent across the hair it shows (the strand id sets where on the fibre's round).
    vec3 n = normalize(cross(acrossW, along));
    if (dot(n, V) < 0.0) n = -n;
    float x = clamp(surf.b * 2.0 - 1.0, -1.0, 1.0) * mix(0.8, 0.2, shell);
    vec3 B = normalize(cross(T, n));
    vec3 N = normalize(n * sqrt(max(1.0 - x * x, 0.0)) + B * x);

    vec3 albedo = srgbToLinear(fragColor);
    float s = mix(surf.a, fragS, shell);
    // Roots darker, as the strands draw them; deeper hair (under the front ones) a little darker too.
    float occlusion = mix(0.45, 1.0, smoothstep(0.0, 0.7, s)) * mix(0.8, 1.0, clamp(surf.g * 2.0, 0.0, 1.0));
    float shine = frame.tipColor.a * (1.0 - 0.5 * shell);
    float shift = frame.look.x;
    float rough = clamp(frame.look.y, 0.05, 1.0);
    float e1 = mix(400.0, 20.0, rough), e2 = e1 * 0.25;
    vec3 T1 = normalize(T + N * shift), T2 = normalize(T - N * (shift * 1.5));

    float shadow = (lighting.ambient.a > 0.5 ? computeShadow(fragPosLightSpace) : 1.0) * cloudShadowAt(fragPosWorld);
    vec3 Lo = vec3(0.0);
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        float intensity = lighting.lights[i].colorIntensity.a;
        if (intensity <= 0.0) continue;
        vec3 radiance = lighting.lights[i].colorIntensity.rgb * intensity * lightFalloff(i, fragPosWorld) * (i == 0 ? shadow : 1.0);
        vec3 L = lighting.lights[i].directionOrPosition.w > 0.5 ? normalize(lighting.lights[i].directionOrPosition.xyz - fragPosWorld)
                                                                : normalize(-lighting.lights[i].directionOrPosition.xyz);
        vec3 H = normalize(L + V);
        float TL = dot(T, L);
        float diffuse = sqrt(max(1.0 - TL * TL, 0.0)) * clamp((dot(N, L) + 0.5) / 1.5, 0.0, 1.0);
        float lit = clamp(dot(N, L) * 0.5 + 0.5, 0.0, 1.0);
        vec3 r = vec3(cardSpec(T1, H, e1)) * shine * 0.35;
        vec3 trt = albedo * cardSpec(T2, H, e2) * shine * 0.6;
        Lo += (albedo / PI * diffuse + (r + trt) * lit) * radiance;
    }
    vec3 ambient = ambientAt(fragPosWorld, N) * albedo;
    vec3 color = applyFog((ambient + Lo) * occlusion, fragPosWorld);
    outColor = vec4(color, 1.0);
}
