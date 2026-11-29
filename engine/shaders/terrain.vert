#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragNormalWorld;
layout(location = 2) out vec3 fragPosWorld;
layout(location = 3) out vec4 fragPosLightSpace;
layout(location = 4) out vec2 fragMetallicRoughness;
layout(location = 5) out vec2 fragUV;

// khy::TerrainLook: terrain chunks are built in world space, so there is
// no model matrix; the push constants are terrain.frag's.
// Mirrors khy::LightingBuffer's GPULight/LightingUBOData C++ structs
// byte-for-byte -- see engine/src/LightingBuffer.cpp for the CPU side
// this is fed from, and Application.h for Light/Lighting, the
// game-facing API that ultimately fills this in.
struct GPULight {
    vec4 directionOrPosition;
    vec4 colorIntensity;
    vec4 params;
};

layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16]; // khy::Lighting::kMaxLights
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj; // appended -- see this file's own PushConstants comment for why
} lighting;

void main() {
    vec4 worldPos = vec4(inPosition, 1.0);
    gl_Position = lighting.viewProj * worldPos;
    fragColor = inColor;
    fragPosWorld = worldPos.xyz;
    fragNormalWorld = normalize(inNormal);
    fragPosLightSpace = lighting.lightViewProj * worldPos;
    fragMetallicRoughness = vec2(0.0, 0.9);
    fragUV = inUV;
}
