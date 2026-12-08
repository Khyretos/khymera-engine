#version 450
// The camera's see-through, the part that is neither all there nor gone (Kees 2026-11-26 14:11: no squares, "a true
// smooth alpha blend"): a wall on a see-through layer that cube.frag / glow.frag left out because
// cameraCutoutCover is under 1 is drawn again here, after everything opaque, blended over what is behind it at that
// cover (0.5: half see-through). Where the cover is 1 the opaque pass drew it; where it is 0 nothing is drawn.
// DynamicMeshRenderer::drawSeeThroughFade: cube.vert, alpha blending, no depth writes, the target's alpha (the
// reflection mark) left as it was.
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D albedoTexture;

#include "pbr_common.glsl"
#include "camera_cutout.glsl"

void main() {
    // the see-through mark (khy::Lighting::kSeeThroughMark) comes off the metallic
    vec2 metallicRoughness = fragMetallicRoughness.x > 1.5 ? fragMetallicRoughness - vec2(2.0, 0.0) : fragMetallicRoughness;
    float cover = mix(1.0, cameraCutoutCover(fragPosWorld), cameraFadeShare(fragUV)); // a script body eases in and out
    if (cover >= kCutoutOpaque || cover <= 0.0) discard; // drawn opaque already, or gone
    vec3 albedo = srgbToLinear(fragColor) * texture(albedoTexture, fragUV).rgb;
    outColor = vec4(shadeSurface(albedo, metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace), cover);
}
