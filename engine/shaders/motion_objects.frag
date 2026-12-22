#version 450
// Per-object motion vectors: previous uv - current uv. nowClip comes unjittered: the vertex shaders that share this
// (motion_objects, motion_instanced, crowd_motion) take the jitter off, for each has it at its own place in its push
// constants. Read here from the first one's place, grass and crowds got other bytes for it.
layout(location = 0) in vec4 nowClip;
layout(location = 1) in vec4 prevClip;
layout(location = 0) out vec2 outMotion;
void main() {
    vec2 now = nowClip.xy / nowClip.w * 0.5 + 0.5;
    vec2 prev = prevClip.xy / prevClip.w * 0.5 + 0.5;
    outMotion = prev - now;
}
