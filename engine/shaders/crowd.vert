#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (kke::BigCrowdModule): one person's mesh, posed from its body's
// baked palette. gl_InstanceIndex picks the person from the list the culling
// pass made (engine/shaders/crowd_cull.comp). Fragment: crowd.frag (model.frag's
// lighting, the colour variant from an array layer).
#define CROWD_GRAPHICS 1
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inJoints;  // bytes / 255
layout(location = 4) in vec4 inWeights; // bytes / 255, sum to 1

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragNormalWorld;
layout(location = 2) out vec3 fragPosWorld;
layout(location = 3) out vec4 fragPosLightSpace;
layout(location = 4) out vec2 fragMetallicRoughness;
layout(location = 5) out vec2 fragUV;
layout(location = 6) out vec3 fragOverlayPos;
layout(location = 7) out vec3 fragOverlayNormal;
layout(location = 8) flat out vec2 fragKeep;
layout(location = 9) flat out float fragLayer;

layout(push_constant) uniform PushConstants {
    mat4 model;    // unused
    vec4 material; // x metallic, y roughness
    vec4 tint;     // rgb: the material's colour (sRGB)
    vec4 keep;     // z = 1: a character (no snow settles)
    vec4 emissive;
} pc;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16];
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

#include "crowd_common.glsl"

void main() {
    Agent a = agents[visible[gl_InstanceIndex]];
    vec3 p, n;
    skinVertex(a, inPosition, inNormal, inJoints, inWeights, p, n);
    vec3 world = agentToWorld(a, p);
    gl_Position = lighting.viewProj * vec4(world, 1.0);
    fragColor = pc.tint.rgb;
    fragNormalWorld = agentDirToWorld(a, n);
    fragPosWorld = world;
    fragPosLightSpace = lighting.lightViewProj * vec4(world, 1.0);
    fragMetallicRoughness = pc.material.xy;
    fragUV = inUV;
    fragOverlayPos = inPosition;
    fragOverlayNormal = inNormal;
    fragKeep = vec2(0.0, 6.0); // people: never cut by the camera's see-through (kke::lodKeepNoCutout, model_main.glsl)
    fragLayer = float(bodies[agentBody(a)].info.w > 0u ? agentLayer(a) : 0u);
}
