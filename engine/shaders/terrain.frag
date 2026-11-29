#version 450
#extension GL_GOOGLE_include_directive : require
// Textured terrain (ENG-F76, khy::TerrainLook): every pixel blends the
// layers itself (terrain_layers.glsl). Used with terrain.vert. The virtual
// texture mode (terrain_vt.frag, ENG-F09) reads the same blend baked once.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#define KHY_TOON_KIND 1
#include "pbr_common.glsl"

// Set 2: the control map (RGBA8 data: layer 0..3 weights per sample) and
// the four layers' colour textures (sRGB, alpha = height).
layout(set = 2, binding = 0) uniform sampler2D controlMap;
layout(set = 2, binding = 1) uniform sampler2D layer0;
layout(set = 2, binding = 2) uniform sampler2D layer1;
layout(set = 2, binding = 3) uniform sampler2D layer2;
layout(set = 2, binding = 4) uniform sampler2D layer3;

// Mirrors khy::TerrainLook's TerrainPush (112 bytes).
layout(push_constant) uniform TerrainPush {
    vec4 area;    // corner x, corner z, size in metres, samples per side
    vec4 scale;   // metres per repeat, per layer
    vec4 tint[4]; // rgb: multiplies the texture; w: roughness
    vec4 options; // x: height blend (0 = by weight only), y: triplanar on steep ground (1/0), z: detiling 0..1
} pc;

#include "terrain_layers.glsl"

void main() {
    vec3 p = fragPosWorld;
    vec3 n = normalize(fragNormalWorld);
    vec3 dpx = dFdx(p), dpy = dFdy(p);
    vec4 ground = terrainSurface(p, n, dpx, dpy);
    ground = wetGround(ground, fragUV.y, p, lighting.cloudGlow.z); // by rivers and lakes (khy::Terrain::markWater)
    vec3 lit = shadeSurface(ground.rgb, vec2(0.0, ground.a), n, p, fragPosLightSpace);
    outColor = vec4(lit, reflectionMark(ground.a));
}
