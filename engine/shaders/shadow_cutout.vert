#version 450
// shadow.vert for parts whose albedo is a cut-out card (leaves, branches:
// ModelMaterial::alphaTest): passes the UV on so shadow_cutout.frag can
// drop the transparent texels, and the crown's shadow is leaf-shaped.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;

layout(push_constant) uniform ShadowPushConstants {
    mat4 lightViewProj;
    mat4 model;
} pc;

layout(location = 0) out vec2 fragUV;

void main() {
    fragUV = inUV;
    gl_Position = pc.lightViewProj * pc.model * vec4(inPosition, 1.0);
}
