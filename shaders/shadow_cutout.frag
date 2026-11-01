#version 450
// Depth only, like shadow.frag, but a texel the colour pass discards
// (model.frag: alpha < 0.5) casts no shadow either. Set 0 is the part's
// material maps (ModelModule's surface set); only the albedo is read.
layout(set = 0, binding = 0) uniform sampler2D albedoTexture;

layout(location = 0) in vec2 fragUV;

void main() {
    if (texture(albedoTexture, fragUV).a < 0.5) discard;
}
