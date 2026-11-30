// Big crowds on the GL tier (khy::BigCrowdModule, engine/src/BigCrowdGl.cpp): a person per instance, chosen and timed
// on the processor, posed here from the bodies' palette in a texture (RGBA16F, 2048 wide; three texels a bone, as
// crowd_common.glsl's three rows). Define CROWD_PALETTE_SET and CROWD_PALETTE_BINDING before including.
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inJoints;  // bytes / 255
layout(location = 4) in vec4 inWeights; // bytes / 255, sum to 1
layout(location = 5) in vec4 inPosYaw;  // feet, yaw
layout(location = 6) in vec4 inFrames;  // first texel of: the action's two frames (x, y), the fading one's (z, w)
layout(location = 7) in vec4 inMix;     // between x and y, between z and w, blend towards the action, scale

layout(set = CROWD_PALETTE_SET, binding = CROWD_PALETTE_BINDING) uniform sampler2D crowdPalette;

vec4 paletteTexel(int i) { return texelFetch(crowdPalette, ivec2(i & 2047, i >> 11), 0); }

void poseRows(int bone, out vec4 r0, out vec4 r1, out vec4 r2) {
    int a = int(inFrames.x) + bone * 3, b = int(inFrames.y) + bone * 3;
    r0 = mix(paletteTexel(a), paletteTexel(b), inMix.x);
    r1 = mix(paletteTexel(a + 1), paletteTexel(b + 1), inMix.x);
    r2 = mix(paletteTexel(a + 2), paletteTexel(b + 2), inMix.x);
    if (inMix.z < 0.999) {
        a = int(inFrames.z) + bone * 3;
        b = int(inFrames.w) + bone * 3;
        r0 = mix(mix(paletteTexel(a), paletteTexel(b), inMix.y), r0, inMix.z);
        r1 = mix(mix(paletteTexel(a + 1), paletteTexel(b + 1), inMix.y), r1, inMix.z);
        r2 = mix(mix(paletteTexel(a + 2), paletteTexel(b + 2), inMix.y), r2, inMix.z);
    }
}

// The vertex posed (up to four bones), in the body's space (facing +Z).
void skinVertex(out vec3 outPos, out vec3 outNormal) {
    ivec4 j = ivec4(inJoints * 255.0 + 0.5);
    vec4 p = vec4(inPosition, 1.0);
    outPos = vec3(0.0);
    outNormal = vec3(0.0);
    for (int k = 0; k < 4; ++k) {
        float w = inWeights[k];
        if (w <= 0.0) continue;
        vec4 r0, r1, r2;
        poseRows(j[k], r0, r1, r2);
        outPos += w * vec3(dot(r0, p), dot(r1, p), dot(r2, p));
        outNormal += w * vec3(dot(r0.xyz, inNormal), dot(r1.xyz, inNormal), dot(r2.xyz, inNormal));
    }
    float len = length(outNormal);
    outNormal = len > 1e-6 ? outNormal / len : inNormal;
}

vec3 turned(vec3 v) {
    float s = sin(inPosYaw.w), c = cos(inPosYaw.w);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}
vec3 toWorld(vec3 p) { return inPosYaw.xyz + inMix.w * turned(p); }
