#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (khy::BigCrowdModule): per-person motion vectors for FSR (as
// motion_objects.vert): each vertex where it is now and where it was last
// frame, pose and all (last frame's agents). Fragment: motion_objects.frag.
#define CROWD_GRAPHICS 1
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inJoints;
layout(location = 4) in vec4 inWeights;

layout(push_constant) uniform Push {
    mat4 current;  // this frame's jittered viewProj
    mat4 previous; // last frame's
    vec4 jitter;
} pc;
layout(location = 0) out vec4 nowClip;
layout(location = 1) out vec4 prevClip;

#include "crowd_common.glsl"

void main() {
    uint i = visible[gl_InstanceIndex];
    Agent a = agents[i], b = prevAgents[i];
    vec3 p, n, q, m;
    skinVertex(a, inPosition, inNormal, inJoints, inWeights, p, n);
    skinVertex(b, inPosition, inNormal, inJoints, inWeights, q, m);
    gl_Position = pc.current * vec4(agentToWorld(a, p), 1.0);
    nowClip = gl_Position;
    nowClip.xy -= pc.jitter.xy * nowClip.w; // motion_objects.frag wants it unjittered
    prevClip = pc.previous * vec4(agentToWorld(b, q), 1.0);
}
