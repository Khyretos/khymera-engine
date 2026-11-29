#version 450
// One page of the terrain's virtual texture per instance (ENG-F09,
// khy::TerrainLook): a quad over the page's square in the atlas, carrying
// which part of the terrain it shows (border included). terrain_vt_bake.frag
// blends the layers there.
struct BakeJob {
    vec4 atlasRect; // x0, y0, x1, y1 in atlas pixels
    vec4 uvRect;    // u0, v0, size u, size v over the terrain
};
layout(set = 0, binding = 6) readonly buffer Jobs { BakeJob jobs[]; };

// Mirrors khy::TerrainLook's TerrainBakePush (128 bytes); terrain_vt_bake.frag reads the rest.
layout(push_constant) uniform TerrainBakePush {
    vec4 area;
    vec4 scale;
    vec4 tint[4];
    vec4 options;
    vec4 bake; // x: first job, y: corner height, z: atlas size in pixels
} pc;

layout(location = 0) out vec2 terrainUv;

void main() {
    BakeJob j = jobs[uint(pc.bake.x) + uint(gl_InstanceIndex)];
    // Two triangles: 0 1 2, 2 1 3 over the corners (0,0) (1,0) (0,1) (1,1).
    const int corner[6] = int[6](0, 1, 2, 2, 1, 3);
    int c = corner[gl_VertexIndex];
    vec2 f = vec2(float(c & 1), float(c >> 1));
    vec2 pixel = mix(j.atlasRect.xy, j.atlasRect.zw, f);
    gl_Position = vec4(pixel / pc.bake.z * 2.0 - 1.0, 0.0, 1.0);
    terrainUv = j.uvRect.xy + f * j.uvRect.zw;
}
