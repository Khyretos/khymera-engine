#version 450
#extension GL_GOOGLE_include_directive : require
// Makes one page of the terrain's virtual texture (ENG-F09, khy::TerrainLook):
// terrain.frag's layer blend (terrain_layers.glsl) at each texel's spot on the
// ground, with the height and normal taken from the height field itself, so
// the page matches what the live blend shows there. Colour goes to the sRGB
// atlas, roughness to its alpha.
layout(location = 0) in vec2 terrainUv;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D controlMap;
layout(set = 0, binding = 1) uniform sampler2D layer0;
layout(set = 0, binding = 2) uniform sampler2D layer1;
layout(set = 0, binding = 3) uniform sampler2D layer2;
layout(set = 0, binding = 4) uniform sampler2D layer3;
// khy::Terrain::heights(): relative to the corner, row-major, samples x samples.
layout(set = 0, binding = 5) readonly buffer Heights { float heights[]; };

layout(push_constant) uniform TerrainBakePush {
    vec4 area;    // corner x, corner z, size in metres, samples per side
    vec4 scale;
    vec4 tint[4];
    vec4 options;
    vec4 bake;    // x: first job, y: corner height, z: atlas size in pixels
} pc;

#define TERRAIN_CONTROL_GRADIENTS
const int kLite = 0; // the bake is made once: never lean (terrain_layers.glsl reads kLite)
#include "terrain_layers.glsl"

float sampleAt(int x, int z) {
    int n = int(pc.area.w);
    return heights[clamp(z, 0, n - 1) * n + clamp(x, 0, n - 1)];
}

// As khy::Terrain::heightAt: the cell's two triangles share the diagonal.
float heightAt(vec2 xz) {
    float n = pc.area.w, s = pc.area.z / (n - 1.0);
    vec2 g = clamp((xz - pc.area.xy) / s, vec2(0.0), vec2(n - 1.0));
    ivec2 c = min(ivec2(g), ivec2(int(n) - 2));
    float u = g.x - float(c.x), v = g.y - float(c.y);
    float h00 = sampleAt(c.x, c.y), h10 = sampleAt(c.x + 1, c.y), h01 = sampleAt(c.x, c.y + 1), h11 = sampleAt(c.x + 1, c.y + 1);
    float h = v >= u ? h00 + v * (h01 - h00) + u * (h11 - h01) : h00 + u * (h10 - h00) + v * (h11 - h10);
    return pc.bake.y + h;
}

void main() {
    // Border texels past the terrain's edge repeat the edge.
    vec2 xz = pc.area.xy + clamp(terrainUv, vec2(0.0), vec2(1.0)) * pc.area.z;
    float s = pc.area.z / (pc.area.w - 1.0);
    // As khy::Terrain::normalAt.
    float hl = heightAt(xz - vec2(s, 0.0)), hr = heightAt(xz + vec2(s, 0.0));
    float hd = heightAt(xz - vec2(0.0, s)), hu = heightAt(xz + vec2(0.0, s));
    vec3 n = normalize(vec3(hl - hr, 2.0 * s, hd - hu));
    vec3 p = vec3(xz.x, heightAt(xz), xz.y);
    // A texel's step on the ground, along the slope.
    float step = pc.area.z * length(dFdx(terrainUv));
    vec3 dpx = vec3(step, (hr - hl) / (2.0 * s) * step, 0.0);
    vec3 dpy = vec3(0.0, (hu - hd) / (2.0 * s) * step, step);
    outColor = terrainSurface(p, n, dpx, dpy);
}
