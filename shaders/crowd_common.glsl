// Big crowds (kke::BigCrowdModule, docs/BIG_CROWDS.md): what every crowd
// shader reads. A person is an Agent (32 bytes, kke::CrowdAgentGpu); a body's
// clips are baked into skin matrices (kke::bakeCrowdBody), three vec4 rows
// per bone per frame, read here instead of skinning on the CPU.
//
// Set 2 of the crowd's draws (BigCrowdModule::m_layout):
//   0 albedo layers (crowd.frag via model_main.glsl), 1-4 the other maps,
//   5-6 the cards (crowd_card.frag), 7 agents, 8 last frame's agents,
//   9 the visible list, 10 the palette, 11 bodies, 12 clips.

struct Agent {
    vec4 posYaw;  // feet, yaw (0 = facing +Z)
    uint look;    // body | layer << 8 | action << 16 | fromAction << 20 | blend << 24
    float phase;  // seconds into the action's clip
    float fromPhase;
    float spare;  // below 0: not drawn; 2..4: drawn at spare - 2 times its size (agentScale)
};

struct Body {
    uvec4 info;   // x palette start (vec4s), y bones, z first clip, w layer count
    vec4 card;    // the card's centre (xyz) and radius
    vec4 cardLay; // x views per side, y pixels per view, z poses, w height
    vec4 cull;    // x radius of the sphere round (0, height / 2, 0)
};

struct Clip {
    uvec4 frames; // x first frame, y frames, z first card pose, w card poses
    vec4 time;    // x frames per second, y seconds long, z feet speed, w 1 = loops
};

#ifdef CROWD_GRAPHICS
layout(std430, set = 2, binding = 7) readonly buffer Agents { Agent agents[]; };
layout(std430, set = 2, binding = 8) readonly buffer PrevAgents { Agent prevAgents[]; };
layout(std430, set = 2, binding = 9) readonly buffer Visible { uint visible[]; };
layout(std430, set = 2, binding = 10) readonly buffer Palette { vec4 palette[]; };
layout(std430, set = 2, binding = 11) readonly buffer Bodies { Body bodies[]; };
layout(std430, set = 2, binding = 12) readonly buffer Clips { Clip clips[]; };

uint agentBody(Agent a) { return a.look & 255u; }
uint agentLayer(Agent a) { return (a.look >> 8u) & 255u; }
uint agentAction(Agent a) { return (a.look >> 16u) & 15u; }
uint agentFrom(Agent a) { return (a.look >> 20u) & 15u; }
float agentBlend(Agent a) { return float(a.look >> 24u) / 255.0; }

// The two frames around `phase` and how far between them.
void clipFrames(Clip c, float phase, out uint f0, out uint f1, out float w) {
    float d = max(c.time.y, 1e-3);
    float t = c.time.w > 0.5 ? mod(phase, d) : clamp(phase, 0.0, d);
    float f = t * c.time.x;
    uint n = max(c.frames.y, 1u);
    f0 = min(uint(f), n - 1u);
    f1 = c.time.w > 0.5 ? (f0 + 1u) % n : min(f0 + 1u, n - 1u);
    w = fract(f);
    f0 += c.frames.x;
    f1 += c.frames.x;
}

// One bone's skin matrix rows for an agent: its action at `phase`, faded from
// the last action's while blend < 1.
void boneRows(Body b, uint bone, uint action, float phase, uint from, float fromPhase, float blend,
              out vec4 r0, out vec4 r1, out vec4 r2) {
    uint f0, f1;
    float w;
    clipFrames(clips[b.info.z + action], phase, f0, f1, w);
    uint i0 = b.info.x + (f0 * b.info.y + bone) * 3u, i1 = b.info.x + (f1 * b.info.y + bone) * 3u;
    r0 = mix(palette[i0], palette[i1], w);
    r1 = mix(palette[i0 + 1u], palette[i1 + 1u], w);
    r2 = mix(palette[i0 + 2u], palette[i1 + 2u], w);
    if (blend < 0.999) {
        clipFrames(clips[b.info.z + from], fromPhase, f0, f1, w);
        i0 = b.info.x + (f0 * b.info.y + bone) * 3u;
        i1 = b.info.x + (f1 * b.info.y + bone) * 3u;
        r0 = mix(mix(palette[i0], palette[i1], w), r0, blend);
        r1 = mix(mix(palette[i0 + 1u], palette[i1 + 1u], w), r1, blend);
        r2 = mix(mix(palette[i0 + 2u], palette[i1 + 2u], w), r2, blend);
    }
}

// A vertex skinned with up to four bones (joints and weights as bytes / 255).
void skinVertex(Agent a, vec3 pos, vec3 normal, vec4 joints, vec4 weights, out vec3 outPos, out vec3 outNormal) {
    Body b = bodies[agentBody(a)];
    uvec4 j = uvec4(joints * 255.0 + 0.5);
    vec4 p = vec4(pos, 1.0);
    outPos = vec3(0.0);
    outNormal = vec3(0.0);
    uint action = agentAction(a), from = agentFrom(a);
    float blend = agentBlend(a);
    for (int k = 0; k < 4; ++k) {
        float wk = weights[k];
        if (wk <= 0.0) continue;
        vec4 r0, r1, r2;
        boneRows(b, min(j[k], b.info.y - 1u), action, a.phase, from, a.fromPhase, blend, r0, r1, r2);
        outPos += wk * vec3(dot(r0, p), dot(r1, p), dot(r2, p));
        outNormal += wk * vec3(dot(r0.xyz, normal), dot(r1.xyz, normal), dot(r2.xyz, normal));
    }
    float len = length(outNormal);
    outNormal = len > 1e-6 ? outNormal / len : normal;
}

// How big it is drawn: spare 2..4 is a scale of 0..2 (kke::crowdSpareScale: a young
// animal); anything else (0 a townsperson, the plane's 0..1) is its baked size.
float agentScale(Agent a) { return a.spare >= 2.0 ? a.spare - 2.0 : 1.0; }

// Model space (facing +Z) to the world: turned by yaw, scaled, at the feet.
vec3 agentToWorld(Agent a, vec3 p) {
    float s = sin(a.posYaw.w), c = cos(a.posYaw.w);
    return a.posYaw.xyz + agentScale(a) * vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z);
}
vec3 agentDirToWorld(Agent a, vec3 d) {
    float s = sin(a.posYaw.w), c = cos(a.posYaw.w);
    return vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
}
#endif
