#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (khy::BigCrowdModule): the people in the sun's shadow map, posed
// as crowd.vert. The culling pass made a list per cascade.
#ifdef KHY_GL_TIER
#define CROWD_PALETTE_SET 0
#define CROWD_PALETTE_BINDING 0
#include "crowd_gl.glsl"
#else
#define CROWD_GRAPHICS 1
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inJoints;
layout(location = 4) in vec4 inWeights;
#endif

layout(push_constant) uniform Push {
    mat4 lightViewProj;
} pc;

#ifndef KHY_GL_TIER
#include "crowd_common.glsl"
#endif

void main() {
    vec3 p, n;
#ifdef KHY_GL_TIER
    skinVertex(p, n);
    gl_Position = pc.lightViewProj * vec4(toWorld(p), 1.0);
#else
    Agent a = agents[visible[gl_InstanceIndex]];
    skinVertex(a, inPosition, inNormal, inJoints, inWeights, p, n);
    gl_Position = pc.lightViewProj * vec4(agentToWorld(a, p), 1.0);
#endif
}
