#version 450
#extension GL_GOOGLE_include_directive : require
// Drawn hairs into the shadow map: the same ribbons as hair.vert, facing
// the light, a little wider (a clump shadows more than one hair's width).
// PF6 shadow LOD (HairRenderer::shadowLod): every k-th hair, every n-th
// point along it, ribbons widened where thinner than a texel.
#define HAIR_SET 0
#include "hair_common.glsl"

layout(push_constant) uniform ShadowPush {
    mat4 lightViewProj;
    vec4 lightDir; // xyz: towards the light, w: draw every w-th hair
    vec4 lod;      // x: every x-th point along it, y: ribbons this much wider
} pc;

void main() {
    int pts = int(frame.counts.x + 0.5);
    int step = max(int(pc.lod.x + 0.5), 1);
    int segs = (pts - 1 + step - 1) / step;
    int perHair = segs * 6;
    int hair = gl_VertexIndex / perHair;
    int r = gl_VertexIndex - hair * perHair;
    hair *= int(frame.look.z + 0.5) * max(int(pc.lightDir.w + 0.5), 1);
    int seg = r / 6;
    int c = r - seg * 6;
    // corners 0 1 2 / 1 3 2 of the quad (point, next point) x (left, right), as hairCorner
    int corner = c < 3 ? c : (c == 3 ? 1 : (c == 4 ? 3 : 2));
    int point = min((seg + (corner >> 1)) * step, pts - 1);
    float side = (corner & 1) == 0 ? -1.0 : 1.0;
    vec3 p, t;
    float s;
    builtPoint(hair, point, p, t, s);
    if (step > 1) {
        // A joined segment faces the light along its chord (a coil's own tangent turns round it).
        vec3 a, b, ta, tb;
        float sa, sb;
        builtPoint(hair, seg * step, a, ta, sa);
        builtPoint(hair, min((seg + 1) * step, pts - 1), b, tb, sb);
        vec3 chord = b - a;
        if (dot(chord, chord) > 1e-12) t = normalize(chord);
    }
    vec3 world = p + across(t, pc.lightDir.xyz) * (side * 0.5 * max(pc.lod.y, 1.0) * frame.look.w * frame.shape.z * (1.0 - 0.6 * s));
    gl_Position = pc.lightViewProj * vec4(world, 1.0);
}
