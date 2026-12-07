#version 450
#extension GL_GOOGLE_include_directive : require
// A voxel world's ground drawn like the terrain round it (163 P2, khy::TerrainLook::drawVoxels): each material
// names a terrain layer (voxel.create materials {layer = "grass"}), and the mesh carries it in uv as a corner of
// the unit square (khy::ScriptVoxels::layerUv), so between two materials the weights blend bilinearly. The
// layers' textures, tint, scale, height blend and detiling are the terrain's own (terrain_layers.glsl), and the
// sides always join in (triplanar): caves have walls and roofs. Used with terrain.vert.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#define KHY_TOON_KIND 1
#include "pbr_common.glsl"

// Set 2: terrain.frag's (the control map is not read here).
layout(set = 2, binding = 0) uniform sampler2D controlMap;
layout(set = 2, binding = 1) uniform sampler2D layer0;
layout(set = 2, binding = 2) uniform sampler2D layer1;
layout(set = 2, binding = 3) uniform sampler2D layer2;
layout(set = 2, binding = 4) uniform sampler2D layer3;

// Mirrors khy::TerrainLook's TerrainPush (112 bytes).
layout(push_constant) uniform TerrainPush {
    vec4 area;
    vec4 scale;
    vec4 tint[4];
    vec4 options;
} pc;

#define TERRAIN_VERTEX_WEIGHTS
vec4 terrainVertexWeights;
#include "terrain_layers.glsl"

void main() {
    vec2 uv = clamp(fragUV, 0.0, 1.0);
    terrainVertexWeights = vec4((1.0 - uv.x) * (1.0 - uv.y), uv.x * (1.0 - uv.y), (1.0 - uv.x) * uv.y, uv.x * uv.y);
    vec3 p = fragPosWorld;
    vec3 n = normalize(fragNormalWorld);
    vec4 ground = terrainSurface(p, n, dFdx(p), dFdy(p));
    vec3 lit = shadeSurface(ground.rgb, vec2(0.0, ground.a), n, p, fragPosLightSpace);
    outColor = vec4(lit, reflectionMark(ground.a));
}
