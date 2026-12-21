#version 450

layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#extension GL_GOOGLE_include_directive : require

// Set 2: the material's own albedo texture -- see khy::Texture and
// khy::Application's own default 1x1 white texture (bound here for
// any object that doesn't have a real one of its own), multiplied
// into the vertex color: white * color = color.
layout(set = 2, binding = 0) uniform sampler2D albedoTexture;

#define KHY_TOON_KIND 2
#include "pbr_common.glsl"
#include "camera_cutout.glsl"

void main() {
    // metallic over 3.5: the picture's alpha cuts holes (khy::Lighting::kAlphaCutMark, a leaf card); the mark comes off
    bool alphaCut = fragMetallicRoughness.x > 3.5;
    vec2 marked = alphaCut ? fragMetallicRoughness - vec2(4.0, 0.0) : fragMetallicRoughness;
    // metallic over 1.5: a draw on a layer the see-through may hide (khy::Lighting::kSeeThroughMark); the mark comes off
    bool mayHide = marked.x > 1.5;
    vec2 metallicRoughness = mayHide ? marked - vec2(2.0, 0.0) : marked;
    // the camera's see-through (camera_cutout.glsl): anything not all there is blended in after (see_through_fade.frag)
    // A script body eases in and out of it (cameraFadeShare: its uv.y).
    if (mayHide && cameraFadeCover(fragPosWorld, fragUV) < kCutoutOpaque) discard;
    // Albedo textures are VK_FORMAT_R8G8B8A8_SRGB, so sampling already
    // returns linear values; vertex colors need converting here.
    vec4 texel = texture(albedoTexture, fragUV);
    if (alphaCut && texel.a < 0.5) discard; // as model.frag cuts a card (ModelMaterial::alphaTest)
    vec3 albedo = srgbToLinear(fragColor) * texel.rgb;
    outColor = vec4(shadeSurface(albedo, metallicRoughness, fragNormalWorld, fragPosWorld, fragPosLightSpace), reflectionMark(metallicRoughness.y));
}
