#version 450
// Per-object motion vectors for FSR 2 (ENG-F14, khy::ModelModule::
// recordMotionVectors): a model drawn where it is now (with this frame's
// jitter, depth-tested against the scene) and where it was last frame (its
// last transform and, skinned, last frame's skinned vertices), so the
// fragment knows how far that surface moved. Overwrites the camera-only
// motion of engine/shaders/motion_vectors.comp on the pixels it covers.
layout(location = 0) in vec3 inPosition;     // binding 0: this frame's vertices
layout(location = 4) in vec3 inPrevPosition; // binding 1: last frame's (the same buffer for rigid meshes)
layout(push_constant) uniform Push {
    mat4 current;  // this frame's jittered viewProj * model
    mat4 previous; // last frame's unjittered viewProj * last frame's model
    vec4 jitter;   // xy = this frame's jitter in NDC (taken off again for the motion)
} pc;
layout(location = 0) out vec4 nowClip;
layout(location = 1) out vec4 prevClip;
void main() {
    nowClip = pc.current * vec4(inPosition, 1.0);
    prevClip = pc.previous * vec4(inPrevPosition, 1.0);
    gl_Position = nowClip;
}
