// Credit: see src/LodChain.cpp.
// The body of model.frag and model_feedback.frag (ENG-F61: the same with texture
// streaming's feedback). Included after #version and the include extension.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 6) in vec3 fragOverlayPos;
layout(location = 7) in vec3 fragOverlayNormal;
layout(location = 8) flat in vec2 fragKeep; // a LOD cross-fade's dither range (model.vert)
layout(location = 0) out vec4 outColor;
#ifndef KHY_GL_TIER
layout(constant_id = 254) const int kDebug = 0; // KHY_MODEL_DEBUG bits (a speckle bisect): 1 no normal maps, 2 no specular, 4 leaf alpha fully kept, 16 SOLID (experiment, G457)
// Bit 16 compiles every cut-out, see-through, fade and LOD-dither path out of the shader, with no sample-mask write: the draw is then fully opaque, so a
// tile GPU can keep early-Z and LRZ (Qualcomm: discard and writing the coverage mask turn them off). It breaks leaves, fades and the camera cut, so it is
// only for measuring what the phone could win (a solid-only pipeline for opaque walls and pieces is the real change).
const bool kSolid = (kDebug & 16) != 0;
// Bit 32 LEAN (experiment, G462): no specular anti-alias kernel, no normal-map fetch or perturb, no metallic/roughness fetches (the material's
// own values): what the fragment-bound phone could win from a lean model shader. Walls and pieces look flatter; measuring only.
const bool kLean = (kDebug & 32) != 0;
layout(constant_id = 255) const int kSamples = 1; // the pipeline's sample count (VulkanGpuDevice::createGraphicsPipeline)
#else
const int kDebug = 0; // the GL tier has no specialization constants: no KHY_MODEL_DEBUG there
const bool kSolid = false;
const bool kLean = false;
#endif

#ifdef KHY_CROWD
// Big crowds (khy::BigCrowdModule, engine/shaders/crowd.frag): every body's colour
// variants are layers of one array; the layer comes per person.
layout(location = 9) flat in float fragLayer;
layout(set = 2, binding = 0) uniform sampler2DArray albedoLayers;
#define ALBEDO_SAMPLE(uv) texture(albedoLayers, vec3(uv, fragLayer))
#else
layout(set = 2, binding = 0) uniform sampler2D albedoTexture;
#define ALBEDO_SAMPLE(uv) texture(albedoTexture, uv)
#endif
layout(set = 2, binding = 1) uniform sampler2D normalTexture;    // tangent space, OpenGL (+Y up)
layout(set = 2, binding = 2) uniform sampler2D roughnessTexture; // red channel
layout(set = 2, binding = 3) uniform sampler2D metallicTexture;  // red channel
layout(set = 2, binding = 4) uniform sampler2D emissiveTexture;  // sRGB, times pc.emissive (white when there is none)
// Set 3: optional object-space overlay (Synty POLYGON Prototype's
// *_Grid_* textures). Bound to a 1x1 white texture when off.
layout(set = 3, binding = 0) uniform sampler2D overlayTexture;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 material;
    vec4 tint;
    vec4 keep;
    vec4 emissive; // rgb: the material's glow (ModelMaterial::emissive, linear), 0 = none; w = 1: opaque (nothing cut by alpha)
} pc;

// keep.z = 1: a character (anything with a skeleton), which snow never settles on.
#define WEATHER_SNOW_SCALE (1.0 - pc.keep.z)
#include "pbr_common.glsl"
// Lean surfaces (graphics.leanShading, kLite bit 2048) or the measuring bit 32: see kLean above.
const bool kLeanShader = ((kDebug & 32) | (kLite & 2048)) != 0; // one mask, not a || of two spec constants (lavapipe refused that pipeline)
#include "camera_cutout.glsl"
#include "lod_keep.glsl"

// Schueler's "Normal Mapping Without Precomputed Tangents".
vec3 perturbNormal(vec3 N, vec3 pos, vec2 uv, vec3 mapN) {
    vec3 dp1 = dFdx(pos), dp2 = dFdy(pos);
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float lenSq = max(dot(T, T), dot(B, B));
    if (lenSq < 1e-20) return N; // no UVs to take a frame from
    float invMax = inversesqrt(lenSq);
    return normalize(mat3(-T * invMax, B * invMax, N) * mapN);
}

// Triplanar projection: sample the overlay on the three planes of the
// object's rest shape and blend by the normal, so a grid lies flat on
// every face regardless of its UVs, measured in metres (1 cell = N m) like
// Synty's own Prototype grid shader. Object space rather than world space
// (which Synty uses for static level geometry) so the grid moves with the
// object: a thrown or breaking crate doesn't slide through its own grid.
vec3 triplanarOverlay(vec3 pos, vec3 n, float cellSize) {
    vec3 w = pow(abs(n), vec3(4.0));
    w /= (w.x + w.y + w.z);
    vec3 p = pos / cellSize;
    vec3 x = texture(overlayTexture, p.zy).rgb;
    vec3 y = texture(overlayTexture, p.xz).rgb;
    vec3 z = texture(overlayTexture, p.xy).rgb;
    return x * w.x + y * w.y + z * w.z;
}

// LOD cross-fades (docs/LOD.md, khy::lodDitherThreshold): the 4x4 Bayer
// pattern; a level fading in or out keeps the pixels whose threshold falls
// in its range, so the two levels share the screen without overlapping.
float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

#ifdef KHY_TEXTURE_FEEDBACK
// Texture streaming (ENG-F61, after Wicked Engine's write_mipmap_feedback, MIT): which
// resolution this pixel wants, a bit per power of two, ORed into the material's slot
// (keep.w; 0 = none). One pixel in 16 writes (a 4x4 grid), so the atomics stay few.
layout(std430, set = 0, binding = 20) buffer TextureFeedback { uint textureFeedback[]; };
void writeTextureFeedback(vec2 uv) {
    vec2 dx = dFdx(uv) * 65536.0, dy = dFdy(uv) * 65536.0; // derivatives first: uniform control flow
    uint slot = uint(pc.keep.w + 0.5);
    if (slot == 0u || (int(gl_FragCoord.x) & 3) != 0 || (int(gl_FragCoord.y) & 3) != 0) return;
    float lod = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12));
    uint level = uint(clamp(lod, 1.0, 15.0));
    atomicOr(textureFeedback[slot], 65536u >> level);
}
#endif

void main() {
    // keep.y over 2 marks a copy the see-through never cuts (khy::lodKeepNoCutout: anything not on a see-through layer,
    // every character, what one holds; ModelModule::mayHide); the 4 comes off for the LOD test below.
    bool seeThrough = !kSolid && fragKeep.y < 3.0 && !cameraFadeOn(); // the camera fade blends copies whole, never in a pattern
    vec2 keep = lodKeepMarkOff(fragKeep);
    // A see-through copy (ModelModule::setOpacity) comes as keep.y = 8 + opacity. It is drawn with model_fade.frag
    // (KHY_MODEL_FADE) after everything opaque, alpha-blended: no pattern with or without MSAA (Kees 2026-11-27: "I can
    // visibly see squares"; 2026-11-30: a protected body "dotted"). Only where that pipeline is missing does the share
    // fall back to a share of each pixel's samples (MSAA) or whole pixels.
    float fade = fragKeep.y > 7.0 ? fragKeep.y - 8.0 : 1.0;
#if defined(KHY_MODEL_FADE) && !defined(KHY_GL_TIER)
    // A big copy the camera fade has in the way (fragKeep.x 1: a pickup beside you, a container): faded where the
    // screen's circle round the player is, solid elsewhere, as walls are (KD 2026-12-07: the whole pickup faded to its
    // wheels with you at its door). Small copies keep fading whole.
    if (fade < 1.0 && fragKeep.x > 0.5) fade = max(fade, cameraCutoutCover(fragPosWorld));
#endif
    // A see-through copy takes no LOD test: its keep.x is the circle flag above, and a fragment the circle left solid
    // (behind you, fade 1) failed the test against it and vanished (KD 2026-12-07: the pickup gone, you at its door).
    if (kSolid) { fade = 1.0; keep = vec2(0.0, 2.0); }
    if (fade < 1.0 || fragKeep.y > 7.0) keep = vec2(0.0, 2.0);
#if defined(KHY_GL_TIER) && !defined(KHY_MODEL_FADE)
    if (fade < 1.0) keep = vec2(0.0, fade);
#endif
#ifndef KHY_GL_TIER
    int sampleKeep = kSolid ? -1 : gl_SampleMaskIn[0]; // what the cut-out tests below narrow (all of them for an opaque surface)
    // the camera's see-through (camera_cutout.glsl; off unless a game turns it on): a share of the samples, smooth
    if (seeThrough) {
        sampleKeep = cameraCutoutSamples(cameraCutoutCover(fragPosWorld), kSamples, sampleKeep);
        if (sampleKeep == 0) discard;
    }
#else
    if (seeThrough && cameraCutout(fragPosWorld)) discard; // the camera's see-through (camera_cutout.glsl)
#endif
#ifdef KHY_TEXTURE_FEEDBACK
    writeTextureFeedback(fragUV);
#endif
    float specAA = kLeanShader ? 0.0 : specularAAKernel(fragNormalWorld); // before the discard: it takes derivatives
    vec4 texel = ALBEDO_SAMPLE(fragUV);
    vec3 N = normalize(fragNormalWorld);
    // Derivatives in uniform control flow: perturb always, then choose.
    vec2 metallicRoughness = fragMetallicRoughness;
    if (!kLeanShader) {
        vec4 nTexel = texture(normalTexture, fragUV);
        vec3 mapped = perturbNormal(N, fragPosWorld, fragUV, nTexel.rgb * 2.0 - 1.0);
        if (nTexel.a > 0.5 && (kDebug & 1) == 0) N = mapped;
        metallicRoughness *= vec2(texture(metallicTexture, fragUV).r, texture(roughnessTexture, fragUV).r);
    }
    if ((kDebug & 2) != 0) metallicRoughness = vec2(0.0, 1.0);
    if ((kDebug & 4) != 0) texel.a = 1.0;
    // Cutout cards (leaves, ferns): transparent texels aren't there. An opaque
    // material (emissive.w = 1, ModelMaterial::opaque) keeps something else in
    // its alpha (Unity's smoothness): nothing is cut.
#ifndef KHY_GL_TIER
    // With MSAA a cut-out card covers a share of each pixel's samples (alpha to coverage) instead of all or none: a far
    // crown whose mips hold leaf alpha near the cut-off flipped pixel by pixel, which showed as speckle (b62, the town
    // from far away; only TAA hid it). The alpha is sharpened to one pixel (Wyman and McGuire, "Hashed Alpha Testing", the
    // sharpened-alpha trick of Castano, "Computer Graphics Tricks": the edge stays crisp up close) and the samples taken
    // are turned by pixel, so the share does not show as bands. Without MSAA (one sample) it is the plain test at 0.5.
    if (!kSolid && pc.emissive.w < 0.5) {
        if ((kDebug & 8) != 0 && kSamples == 1) {
            // PF10 hashed alpha: a different threshold in every pixel (interleaved gradient noise, Jimenez 2014), so a
            // texel of alpha a is kept in a share a of the pixels; TAA averages the share back into a soft edge.
            float thr = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            if (texel.a <= thr) discard;
        } else {
        float a = clamp((texel.a - 0.5) / max(fwidth(texel.a), 1e-3) + 0.5, 0.0, 1.0);
        int samples = clamp(kSamples, 1, 16);
        int covered = int(floor(a * float(samples) + 0.5));
        if (covered == 0) discard;
        uint fullMask = (1u << uint(samples)) - 1u;
        uint mask = (1u << uint(covered)) - 1u;
        uint turn = uint((int(gl_FragCoord.x) ^ (int(gl_FragCoord.y) * 3)) & (samples - 1));
        mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
        sampleKeep &= int(mask);
        if (sampleKeep == 0) discard;
        }
    }
#ifndef KHY_MODEL_FADE
    if (fade < 1.0) {
        int samples = clamp(kSamples, 1, 16);
        if (samples == 1) {
            keep = vec2(0.0, fade);
        } else {
            // The same share in every pixel, so there is no pattern at all; the share moves in steps of one sample.
            int covered = fade <= 0.0 ? 0 : clamp(int(floor(fade * float(samples) + 0.5)), 1, samples - 1);
            if (covered <= 0) discard;
            uint fullMask = (1u << uint(samples)) - 1u;
            uint mask = (1u << uint(covered)) - 1u;
            uint turn = uint((int(gl_FragCoord.x) ^ (int(gl_FragCoord.y) * 3)) & (samples - 1));
            mask = ((mask << turn) | (mask >> (uint(samples) - turn))) & fullMask;
            sampleKeep &= int(mask);
            if (sampleKeep == 0) discard;
        }
    }
#endif
#else
    if (texel.a < 0.5 && pc.emissive.w < 0.5) discard;
#endif
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    if (!kSolid && (lodDither < keep.x || lodDither >= keep.y)) discard;
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    float cellSize = pc.material.z;
    if (cellSize > 0.0) {
        vec3 overlay = triplanarOverlay(fragOverlayPos, normalize(fragOverlayNormal), cellSize);
        albedo *= mix(vec3(1.0), overlay, pc.material.w);
    }
    // A lightmapped still copy (ModelModule::setLightmap, material.z -1): its baked mask is in set 3 where the overlay
    // would be, read at the lightmap uv model.vert passes in fragOverlayPos (task 87, docs/LIGHTMAPS.md).
    if (cellSize < 0.0) {
        vec2 baked = texture(overlayTexture, fragOverlayPos.xy).rg;
        bakedSun = baked.r;
        bakedSky = baked.g;
    }
    if (pc.emissive.r + pc.emissive.g + pc.emissive.b > 0.0) surfaceEmissive = pc.emissive.rgb * texture(emissiveTexture, fragUV).rgb;
#ifdef KHY_MODEL_FADE
    // model_fade.frag: blended over what is behind at the copy's opacity (the pipeline keeps the target's alpha).
    outColor = vec4(shadeSurfaceAA(albedo, metallicRoughness, N, fragPosWorld, fragPosLightSpace, specAA), fade);
#else
    outColor = vec4(shadeSurfaceAA(albedo, metallicRoughness, N, fragPosWorld, fragPosLightSpace, specAA), reflectionMark(metallicRoughness.y));
#endif
#ifndef KHY_GL_TIER
    if (!kSolid) gl_SampleMask[0] = sampleKeep & gl_SampleMaskIn[0];
#endif
}
