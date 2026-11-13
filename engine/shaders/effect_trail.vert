#version 450
#extension GL_GOOGLE_include_directive : require
// A piece of a CPU particle's trail, or of a ribbon joining a stream's
// particles (ENG-F11, kke::ParticleEffects::buildTrails): one instance per
// piece, six corners.
#include "lighting_ubo.glsl"
#include "effect_trail.glsl"

layout(location = 0) in vec3 inA;
layout(location = 1) in vec3 inB;
layout(location = 2) in vec3 inDirA;
layout(location = 3) in vec3 inDirB;
layout(location = 4) in vec4 inColorA; // rgb (light, or sRGB albedo when lit), a = opacity
layout(location = 5) in vec4 inColorB;
layout(location = 6) in vec4 inWidths; // x = width at a, y = at b (m), z = 1: see-through, lit

const vec2 kCorners[6] = vec2[6](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));

void main() {
    vec2 c = kCorners[gl_VertexIndex];
    vec4 ca = inColorA, cb = inColorB;
    if (inWidths.z > 0.5) {
        ca.rgb = trailLit(ca.rgb);
        cb.rgb = trailLit(cb.rgb);
    }
    trailCorner(inA, inB, inDirA, inDirB, inWidths.x, inWidths.y, ca, cb, c.y, c.x);
}
