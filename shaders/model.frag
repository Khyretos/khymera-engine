#version 450
#extension GL_GOOGLE_include_directive : require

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

layout(set = 2, binding = 0) uniform sampler2D albedoTexture;
layout(set = 2, binding = 1) uniform sampler2D normalTexture;    // tangent space, OpenGL (+Y up)
layout(set = 2, binding = 2) uniform sampler2D roughnessTexture; // red channel
layout(set = 2, binding = 3) uniform sampler2D metallicTexture;  // red channel
// Set 3: optional object-space overlay (Synty POLYGON Prototype's
// *_Grid_* textures). Bound to a 1x1 white texture when off.
layout(set = 3, binding = 0) uniform sampler2D overlayTexture;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 material;
    vec4 tint;
    vec4 keep;
} pc;

// keep.z = 1: a character (anything with a skeleton), which snow never settles on.
#define WEATHER_SNOW_SCALE (1.0 - pc.keep.z)
#include "pbr_common.glsl"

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

// LOD cross-fades (docs/LOD.md, kke::lodDitherThreshold): the 4x4 Bayer
// pattern; a level fading in or out keeps the pixels whose threshold falls
// in its range, so the two levels share the screen without overlapping.
float lodDitherThreshold(ivec2 p) {
    const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    return (float(bayer[(p.y & 3) * 4 + (p.x & 3)]) + 0.5) / 16.0;
}

void main() {
    float specAA = specularAAKernel(fragNormalWorld); // before the discard: it takes derivatives
    vec4 texel = texture(albedoTexture, fragUV);
    vec3 N = normalize(fragNormalWorld);
    // Derivatives in uniform control flow: perturb always, then choose.
    vec4 nTexel = texture(normalTexture, fragUV);
    vec3 mapped = perturbNormal(N, fragPosWorld, fragUV, nTexel.rgb * 2.0 - 1.0);
    if (nTexel.a > 0.5) N = mapped;
    vec2 metallicRoughness = fragMetallicRoughness * vec2(texture(metallicTexture, fragUV).r, texture(roughnessTexture, fragUV).r);
    // Cutout cards (leaves, ferns): transparent texels aren't there.
    if (texel.a < 0.5) discard;
    float lodDither = lodDitherThreshold(ivec2(gl_FragCoord.xy));
    if (lodDither < fragKeep.x || lodDither >= fragKeep.y) discard;
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    float cellSize = pc.material.z;
    if (cellSize > 0.0) {
        vec3 overlay = triplanarOverlay(fragOverlayPos, normalize(fragOverlayNormal), cellSize);
        albedo *= mix(vec3(1.0), overlay, pc.material.w);
    }
    outColor = vec4(shadeSurfaceAA(albedo, metallicRoughness, N, fragPosWorld, fragPosLightSpace, specAA), reflectionMark(metallicRoughness.y));
}
