#version 450
// Per-object motion vectors (see motion_objects.vert): previous uv - current uv, unjittered.
layout(location = 0) in vec4 nowClip;
layout(location = 1) in vec4 prevClip;
layout(location = 0) out vec2 outMotion;
layout(push_constant) uniform Push {
    mat4 model;
    mat4 viewProj;
    mat4 previous;
    vec4 jitter;
} pc;
void main() {
    vec2 now = (nowClip.xy / nowClip.w - pc.jitter.xy) * 0.5 + 0.5;
    vec2 prev = prevClip.xy / prevClip.w * 0.5 + 0.5;
    outMotion = prev - now;
}
