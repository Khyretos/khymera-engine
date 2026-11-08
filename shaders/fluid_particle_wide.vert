#version 450
// Screen-space fluid (kke::FluidSurfaceRenderer): each particle is one
// instance of a 6-vertex camera-facing quad, read straight from the
// caller's FluidSurfaceRenderer::Particle array (36 bytes a particle
// instead of 6 packed vertices: 264 bytes). Same outputs as impostor.vert,
// so fluid_depth.frag and fluid_thickness.frag take either.
// This is fluid_particle.vert with quads twice the radius (kQuad 2.0), for
// the thickness pass's soft blobs (FluidSurfaceRenderer::Settings::softThickness).
layout(location = 0) in vec4 inCenterRadius;
layout(location = 1) in vec4 inColorGlow;
layout(location = 2) in float inFoam;

struct GPULight { vec4 directionOrPosition; vec4 colorIntensity; vec4 params; };
layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[16]; // kke::Lighting::kMaxLights
    vec4 ambient;
    vec4 cameraPos;
    mat4 lightViewProj;
    mat4 viewProj;
} lighting;

layout(location = 0) out vec3 fragCenter;
layout(location = 1) out vec3 fragColor;
layout(location = 2) out vec3 fragParams; // radius, glow, foam
layout(location = 3) out vec2 fragCorner;

const vec2 kCorners[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

void main() {
    vec2 corner = kCorners[gl_VertexIndex % 6];
    vec3 centre = inCenterRadius.xyz;
    float radius = inCenterRadius.w;
    vec3 toCam = normalize(lighting.cameraPos.xyz - centre);
    vec3 right = normalize(cross(abs(toCam.y) > 0.99 ? vec3(1, 0, 0) : vec3(0, 1, 0), toCam));
    vec3 up = cross(toCam, right);
    // 1.15x: perspective makes a sphere's silhouette slightly larger than its radius.
    const float kQuad = 2.0;
    vec3 world = centre + (right * corner.x + up * corner.y) * radius * kQuad;
    gl_Position = lighting.viewProj * vec4(world, 1.0);
    fragCenter = centre;
    fragColor = inColorGlow.rgb;
    fragParams = vec3(radius, inColorGlow.a, inFoam);
    fragCorner = corner * kQuad; // in radii
}
