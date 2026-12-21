#version 450
// Impostors (ENG-F62, docs/LOD.md "Impostors", khy/Impostor.h): one card per
// far instance showing the baked view nearest the camera's direction. The
// same instance data as model_instanced.vert (binding 0 here, per instance);
// the corners come from gl_VertexIndex (6 per card, no vertex buffer).
// Frame layout and card axes: khy::impostorFrameFor / impostorFrameDirection /
// impostorFrameBasis, mirrored below.
layout(location = 8) in vec4 inModel0;
layout(location = 9) in vec4 inModel1;
layout(location = 10) in vec4 inModel2;
layout(location = 11) in vec4 inModel3;
layout(location = 12) in vec4 inTint;
layout(location = 13) in vec4 inKeep;

layout(location = 0) out vec3 fragColor;
layout(location = 1) out vec3 fragPosWorld;
layout(location = 2) out vec4 fragPosLightSpace;
layout(location = 3) out vec2 fragUV;
layout(location = 4) flat out vec2 fragKeep;
layout(location = 5) flat out vec3 fragAxisX; // the model's axes in the world (unit): normals are baked in model space
layout(location = 6) flat out vec3 fragAxisY;
layout(location = 7) flat out vec3 fragAxisZ;
// G894 three-frame blend (pc.card[1].y = 1): the card faces the camera itself, and each of the three frames nearest
// the view direction is read where the card's point falls on that frame's picture (impostor_card.frag projects
// fragOffset, the point's model-space offset from the centre; with depth, pc.card[1].z, along fragTowards first).
layout(location = 8) out vec3 fragOffset;
layout(location = 9) flat out vec3 fragTowards;
layout(location = 10) flat out vec3 fragWeights;
layout(location = 11) flat out ivec4 fragFrames01; // frames 0 and 1 (i, j)
layout(location = 12) flat out ivec2 fragFrame2;

layout(push_constant) uniform PushConstants {
    mat4 card;     // [0] = centre (model space) and radius; [1].x = frames per side, [1].w = the pull (G485 r3)
    vec4 material; // x metallic, y roughness
    vec4 tint;     // rgb: the model's colour (sRGB)
    vec4 keep;     // unused here: per instance (inKeep)
} pc;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16]; // khy::Lighting::kMaxLights
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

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

// The frame grid's continuous position of a direction (0 .. frames - 1 each way), as frameFor before rounding.
vec2 frameGrid(vec3 d, float frames) {
    d.y = max(d.y, 0.0);
    float s = abs(d.x) + abs(d.y) + abs(d.z);
    if (s < 1e-12) return vec2((frames - 1.0) * 0.5);
    vec2 p = d.xz / s;
    vec2 uv = vec2(p.x + p.y, p.x - p.y) * 0.5 + 0.5;
    return clamp(uv * (frames - 1.0), vec2(0.0), vec2(frames - 1.0));
}

void frameAxes(vec3 d, out vec3 right, out vec3 up) {
    vec3 ref = abs(d.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0);
    right = normalize(cross(ref, d));
    up = cross(d, right);
}

void main() {
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    vec3 centre = pc.card[0].xyz;
    float radius = pc.card[0].w, frames = pc.card[1].x;
    mat3 axes = mat3(model);
    vec3 centreWorld = (model * vec4(centre, 1.0)).xyz;
    vec3 towards = normalize(inverse(axes) * (lighting.cameraPos.xyz - centreWorld));
    ivec2 frame = frameFor(towards, frames);
    bool blend = pc.card[1].y > 0.5;
    // Blending: the card faces the camera (below the horizon: as seen from on it, like the frames).
    vec3 d = blend ? normalize(vec3(towards.x, max(towards.y, 0.0), towards.z) + vec3(0.0, 1e-6, 0.0)) : frameDirection(frame, frames);
    vec3 right, up;
    frameAxes(d, right, up);
    // Two triangles: (-1,-1) (1,-1) (1,1), (-1,-1) (1,1) (-1,1).
    const vec2 corners[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 c = corners[gl_VertexIndex % 6];
    // A blended card is a little bigger: a frame's picture seen from up to half a frame step away still fits on it.
    float grow = blend ? 1.15 : 1.0;
    vec3 offset = (right * c.x + up * c.y) * radius * grow;
    vec4 worldPos = model * vec4(centre + offset, 1.0);
    // G485 r3 (phone, far town rows looked sunk): a card through the model's middle has the ground in front of the model
    // (its own yard, the street) between it and the camera along the rays to its lower half. It is drawn pull x radius
    // nearer the camera, shrunk by the same ratio, so it covers the same pixels in front of all of the model.
    vec3 toEye = lighting.cameraPos.xyz - centreWorld;
    float eyeDistance = length(toEye);
    float pullBy = min(pc.card[1].w * radius * length(axes[0]), 0.9 * eyeDistance);
    if (pullBy > 0.0 && eyeDistance > 1e-4) {
        float keepSize = (eyeDistance - pullBy) / eyeDistance;
        worldPos.xyz = lighting.cameraPos.xyz + (worldPos.xyz - lighting.cameraPos.xyz) * keepSize; // the same rays, nearer
    }
    // The triangle of frames around the view on the grid, and their weights (barycentric).
    vec2 g = frameGrid(towards, frames);
    ivec2 last = ivec2(int(frames) - 1);
    ivec2 b = min(ivec2(floor(g)), max(last - 1, ivec2(0)));
    vec2 t = clamp(g - vec2(b), 0.0, 1.0);
    ivec2 f0, f1, f2;
    vec3 w;
    if (t.x + t.y <= 1.0) {
        f0 = b; f1 = b + ivec2(1, 0); f2 = b + ivec2(0, 1);
        w = vec3(1.0 - t.x - t.y, t.x, t.y);
    } else {
        f0 = b + ivec2(1, 1); f1 = b + ivec2(0, 1); f2 = b + ivec2(1, 0);
        w = vec3(t.x + t.y - 1.0, 1.0 - t.x, 1.0 - t.y);
    }
    f0 = clamp(f0, ivec2(0), last); f1 = clamp(f1, ivec2(0), last); f2 = clamp(f2, ivec2(0), last);
    fragFrames01 = ivec4(f0, f1);
    fragFrame2 = f2;
    fragWeights = blend ? w : vec3(1.0, 0.0, 0.0);
    fragOffset = offset;
    fragTowards = d;
    if (!blend) {
        fragFrames01 = ivec4(frame, frame);
        fragFrame2 = frame;
    }
    gl_Position = lighting.viewProj * worldPos;
    fragColor = pc.tint.rgb * inTint.rgb;
    fragPosWorld = worldPos.xyz;
    fragPosLightSpace = lighting.lightViewProj * worldPos;
    fragUV = (vec2(frame) + vec2(c.x * 0.5 + 0.5, 0.5 - c.y * 0.5)) / frames;
    fragKeep = inKeep.xy;
    fragAxisX = normalize(axes[0]);
    fragAxisY = normalize(axes[1]);
    fragAxisZ = normalize(axes[2]);
}
