#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (kke::BigCrowdModule): the people in the sun's shadow map, posed
// as crowd.vert. The culling pass made a list per cascade.
#define CROWD_GRAPHICS 1
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inJoints;
layout(location = 4) in vec4 inWeights;

layout(push_constant) uniform Push {
    mat4 lightViewProj;
} pc;

#include "crowd_common.glsl"

void main() {
    Agent a = agents[visible[gl_InstanceIndex]];
    vec3 p, n;
    skinVertex(a, inPosition, inNormal, inJoints, inWeights, p, n);
    gl_Position = pc.lightViewProj * vec4(agentToWorld(a, p), 1.0);
}
