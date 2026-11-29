#version 450
#extension GL_GOOGLE_include_directive : require
// The depth prepass (task 148c, docs/OPTIMIZATION.md #37) for ModelModule's
// GPU-culled instanced draws: model_instanced.vert's position, nothing else.
// The prepass lays the nearest depth first, so the shaded pass after it
// (model.frag, the expensive part: every light in the cell, shadows, GI)
// runs once per pixel instead of once per surface behind it.
// gl_Position is invariant here and in model_instanced.vert, computed by the
// same expressions from the same inputs, so both passes put a pixel at the
// same depth bit for bit and the shaded pass passes its LESS_OR_EQUAL test.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;
layout(location = 2) in vec3 inNormal;
layout(location = 3) in vec2 inUV;
layout(location = 8) in vec4 inModel0;
layout(location = 9) in vec4 inModel1;
layout(location = 10) in vec4 inModel2;
layout(location = 11) in vec4 inModel3;
layout(location = 12) in vec4 inTint;
layout(location = 13) in vec4 inKeep; // xy: a LOD cross-fade's dither range (khy::lodFadeKeep)

layout(location = 2) out vec3 fragPosWorld; // the camera's see-through (depth_prepass.frag)
layout(location = 5) out vec2 fragUV;
layout(location = 8) flat out vec2 fragKeep;
invariant gl_Position;

layout(push_constant) uniform PushConstants {
    mat4 model; // model[0] = the wind (ENG-F79), as model_instanced.vert
    vec4 material;
    vec4 tint;
    vec4 keep;
    vec4 emissive;
} pc;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16]; // khy::Lighting::kMaxLights
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

#include "wind_sway.glsl"

void main() {
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    vec4 worldPos = model * vec4(inPosition, 1.0);
    worldPos.xyz += windSway(inPosition, model, inTint.a, pc.model[0]); // tint.a = the instance's sway
    gl_Position = lighting.viewProj * worldPos;
    fragPosWorld = worldPos.xyz;
    fragUV = inUV;
    fragKeep = inKeep.xy;
}
