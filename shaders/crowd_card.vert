#version 450
#extension GL_GOOGLE_include_directive : require
// Big crowds (kke::BigCrowdModule): a far person is one card showing the
// baked view of its body nearest the camera's direction, in the pose nearest
// what it does (kke::bakeCrowdBody's cards; frames as kke::impostorFrameFor).
// The corners come from gl_VertexIndex (0..3 through a 6-index list).
#define CROWD_GRAPHICS 1
layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragPosWorld;
layout(location = 2) out vec4 fragPosLightSpace;
layout(location = 3) out vec2 fragUV;      // 0..1 over the body's whole card picture
layout(location = 4) flat out vec2 fragLayers; // x the card's layer (the body), y the colour layer
layout(location = 5) flat out vec3 fragAxisX;  // the body's axes in the world (normals are baked in its space)
layout(location = 6) flat out vec3 fragAxisZ;

layout(push_constant) uniform PushConstants {
    mat4 model;
    vec4 material;
    vec4 tint;
    vec4 keep;
    vec4 emissive;
} pc;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16];
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

#include "crowd_common.glsl"

ivec2 frameFor(vec3 d, float frames) {
    d.y = max(d.y, 0.0);
    float s = abs(d.x) + abs(d.y) + abs(d.z);
    if (s < 1e-12) return ivec2((int(frames) - 1) / 2);
    vec2 p = d.xz / s;
    vec2 uv = vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
    return clamp(ivec2(round(uv * (frames - 1.0))), ivec2(0), ivec2(int(frames) - 1));
}

vec3 frameDirection(ivec2 f, float frames) {
    vec2 q = vec2(f) / (frames - 1.0) * 2.0 - 1.0;
    vec2 p = vec2(q.x + q.y, q.x - q.y) * 0.5;
    return normalize(vec3(p.x, max(0.0, 1.0 - abs(p.x) - abs(p.y)), p.y));
}

void main() {
    uint ai = visible[gl_InstanceIndex];
    Agent a = agents[ai];
    uint bi = agentBody(a);
    Body b = bodies[bi];
    float views = b.cardLay.x, poses = max(b.cardLay.z, 1.0);
    vec3 centreWorld = agentToWorld(a, b.card.xyz);
    // The camera's direction in the body's own space (turned back by its yaw).
    vec3 w = lighting.cameraPos.xyz - centreWorld;
    float s = sin(a.posYaw.w), c = cos(a.posYaw.w);
    vec3 towards = normalize(vec3(c * w.x - s * w.z, w.y, s * w.x + c * w.z));
    ivec2 frame = frameFor(towards, views);
    vec3 d = frameDirection(frame, views);
    vec3 ref = abs(d.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(ref, d));
    vec3 up = cross(d, right);
    // The pose: a walk's is the one nearest its phase.
    Clip cl = clips[b.info.z + agentAction(a)];
    uint pose = cl.frames.z;
    if (cl.frames.w > 1u) {
        float dur = max(cl.time.y, 1e-3);
        pose += uint(mod(a.phase, dur) / dur * float(cl.frames.w)) % cl.frames.w;
    }
    const vec2 corners[4] = vec2[4](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 k = corners[gl_VertexIndex & 3];
    vec3 world = agentToWorld(a, b.card.xyz + (right * k.x + up * k.y) * b.card.w);
    gl_Position = lighting.viewProj * vec4(world, 1.0);
    fragColor = pc.tint.rgb;
    fragPosWorld = world;
    fragPosLightSpace = lighting.lightViewProj * vec4(world, 1.0);
    // Frame (i, j) of pose p: column p * views + i, row j.
    fragUV = vec2((float(pose) * views + float(frame.x) + k.x * 0.5 + 0.5) / (views * poses), (float(frame.y) + 0.5 - k.y * 0.5) / views);
    fragLayers = vec2(float(bi), float(b.info.w > 0u ? agentLayer(a) : 0u));
    fragAxisX = agentDirToWorld(a, vec3(1.0, 0.0, 0.0));
    fragAxisZ = agentDirToWorld(a, vec3(0.0, 0.0, 1.0));
}
