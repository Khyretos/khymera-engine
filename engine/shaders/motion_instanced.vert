#version 450
#extension GL_GOOGLE_include_directive : require
// Per-object motion vectors for INSTANCED copies (ENG-F14, khy::ModelModule::
// recordMotionVectors): foliage swaying in the wind and batched copies that
// moved, drawn where they are now (jittered) and where they were last frame
// (last frame's matrix, last frame's wind). Without it FSR took grass for
// still and smeared it. Fragment: motion_objects.frag.
layout(location = 0) in vec3 inPosition; // binding 0: the mesh
layout(location = 1) in vec4 inNow0;     // binding 1, per instance: this frame's model matrix
layout(location = 2) in vec4 inNow1;
layout(location = 3) in vec4 inNow2;
layout(location = 4) in vec4 inNow3;
layout(location = 5) in vec4 inPrev0;    // last frame's
layout(location = 6) in vec4 inPrev1;
layout(location = 7) in vec4 inPrev2;
layout(location = 8) in vec4 inPrev3;
layout(location = 9) in vec4 inSway;     // x: the instance's sway
layout(push_constant) uniform Push {
    mat4 current;  // this frame's jittered viewProj
    mat4 previous; // last frame's unjittered viewProj
    vec4 jitter;   // xy = this frame's jitter in NDC
    vec4 windNow;  // (x, z direction, m/s, seconds), as the instanced draw used
    vec4 windPrev; // last frame's
} pc;
layout(location = 0) out vec4 nowClip;
layout(location = 1) out vec4 prevClip;

#include "wind_sway.glsl"

void main() {
    mat4 now = mat4(inNow0, inNow1, inNow2, inNow3);
    mat4 prev = mat4(inPrev0, inPrev1, inPrev2, inPrev3);
    vec4 worldNow = now * vec4(inPosition, 1.0);
    worldNow.xyz += windSway(inPosition, now, inSway.x, pc.windNow);
    vec4 worldPrev = prev * vec4(inPosition, 1.0);
    worldPrev.xyz += windSway(inPosition, prev, inSway.x, pc.windPrev);
    gl_Position = pc.current * worldNow;
    nowClip = gl_Position;
    nowClip.xy -= pc.jitter.xy * nowClip.w; // motion_objects.frag wants it unjittered
    prevClip = pc.previous * worldPrev;
}
