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

layout(push_constant) uniform PushConstants {
    mat4 card;     // [0] = centre (model space) and radius; [1].x = frames per side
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

void main() {
    mat4 model = mat4(inModel0, inModel1, inModel2, inModel3);
    vec3 centre = pc.card[0].xyz;
    float radius = pc.card[0].w, frames = pc.card[1].x;
    mat3 axes = mat3(model);
    vec3 centreWorld = (model * vec4(centre, 1.0)).xyz;
    vec3 towards = normalize(inverse(axes) * (lighting.cameraPos.xyz - centreWorld));
    ivec2 frame = frameFor(towards, frames);
    vec3 d = frameDirection(frame, frames);
    vec3 ref = abs(d.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(ref, d));
    vec3 up = cross(d, right);
    // Two triangles: (-1,-1) (1,-1) (1,1), (-1,-1) (1,1) (-1,1).
    const vec2 corners[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    vec2 c = corners[gl_VertexIndex % 6];
    vec4 worldPos = model * vec4(centre + (right * c.x + up * c.y) * radius, 1.0);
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
