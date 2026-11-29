#version 450
#extension GL_GOOGLE_include_directive : require
// Textured terrain from its virtual texture (ENG-F09, kke::VirtualTexture,
// kke::TerrainLook): the layers were blended once per 128 px page by
// terrain_vt_bake.frag, so a pixel here reads one page (two for trilinear)
// instead of every layer from up to three sides. The page table says where
// in the atlas each page is, or which coarser page stands in until it is
// made; one pixel in 16 (or 64) writes which page it wanted. With atlas mips
// the hardware blends a page with its own half-size copy: trilinear from one
// table read and one atlas read. From a chosen steepness
// (pc.options.w, off by default) the layers blend live, for cliffs as sharp as
// terrain.frag's; the pages are triplanar too, only a mip softer there.
// Used with terrain.vert, in place of terrain.frag.
layout(location = 0) in vec3 fragColor;
layout(location = 1) in vec3 fragNormalWorld;
layout(location = 2) in vec3 fragPosWorld;
layout(location = 3) in vec4 fragPosLightSpace;
layout(location = 4) in vec2 fragMetallicRoughness;
layout(location = 5) in vec2 fragUV;
layout(location = 0) out vec4 outColor;

#define KKE_TOON_KIND 1
#include "pbr_common.glsl"

// Set 2: terrain.frag's control map and layers (for steep ground), then the
// virtual texture: its page table (one level per mip), its atlas (sRGB
// colour, roughness in alpha) and the feedback bits.
layout(set = 2, binding = 0) uniform sampler2D controlMap;
layout(set = 2, binding = 1) uniform sampler2D layer0;
layout(set = 2, binding = 2) uniform sampler2D layer1;
layout(set = 2, binding = 3) uniform sampler2D layer2;
layout(set = 2, binding = 4) uniform sampler2D layer3;
layout(set = 2, binding = 5) uniform usampler2D pageTable;
layout(set = 2, binding = 6) uniform sampler2D pageAtlas;
layout(set = 2, binding = 7) buffer PageFeedback { uint wanted[]; } feedback;

// Mirrors kke::TerrainLook's TerrainVtPush (128 bytes).
layout(push_constant) uniform TerrainVtPush {
    vec4 area;    // corner x, corner z, size in metres, samples per side
    vec4 scale;   // metres per repeat, per layer
    vec4 tint[4]; // rgb: multiplies the texture; w: roughness
    vec4 options; // x: height blend, y: triplanar (1/0), z: detiling, w: steepness (1 - normal.y) from where layers blend live, >= 1: never
    vec4 vt;      // x: pages per side at mip 0, y: the last mip, z: mip bias,
                  // w: flags (kke::VirtualTexture::shaderFlags): frame number (bits 0-15), feedback side shift (16-17), atlas mips (18)
} pc;

#define TERRAIN_CONTROL_GRADIENTS
#include "terrain_layers.glsl"

const float kPage = 128.0, kBorder = 4.0, kSlot = 136.0;

// The page that covers uv at mip m, or the coarser one standing in; `lod` is
// the wanted mip, for the atlas's own half-size level (when it has one).
vec4 vtSample(vec2 uv, int m, float lod) {
    int pages = int(pc.vt.x) >> m;
    uint e = texelFetch(pageTable, clamp(ivec2(uv * float(pages)), ivec2(0), ivec2(pages - 1)), m).r;
    int r = int((e >> 16) & 15u);
    vec2 slot = vec2(float(e & 255u), float((e >> 8) & 255u));
    float there = float(int(pc.vt.x) >> r);
    vec2 inPage = fract(uv * there);
    vec2 at = (slot * kSlot + kBorder + inPage * kPage) / vec2(textureSize(pageAtlas, 0));
    // Finer than wanted only when the page is the one asked for; a stand-in is coarser,
    // so its full size (0) is already too soft.
    return textureLod(pageAtlas, at, clamp(lod - float(r), 0.0, 1.0));
}

void main() {
    vec3 p = fragPosWorld;
    vec3 n = normalize(fragNormalWorld);
    vec3 dpx = dFdx(p), dpy = dFdy(p);
    vec2 uv = clamp((p.xz - pc.area.xy) / pc.area.z, vec2(0.0), vec2(0.999999));
    vec2 du = dFdx(uv), dv = dFdy(uv);

    // The mip whose texels sit about a pixel apart (kke::vt::lodFor).
    float texels = pc.vt.x * kPage;
    vec2 a = du * texels, b = dv * texels;
    float lod = clamp(0.5 * log2(max(max(dot(a, a), dot(b, b)), 1e-12)) + pc.vt.z, 0.0, pc.vt.y);
    int flags = int(pc.vt.w);
    int side = 1 << ((flags >> 16) & 3);
    bool atlasMips = ((flags >> 18) & 1) != 0;
    int m0 = int(floor(lod));
    vec4 ground;
    if (atlasMips) {
        ground = vtSample(uv, m0, lod);
    } else {
        // Two pages, blended by hand.
        int m1 = min(m0 + 1, int(pc.vt.y));
        float t = lod - float(m0);
        ground = vtSample(uv, m0, 0.0);
        if (m1 != m0 && t > 0.004) ground = mix(ground, vtSample(uv, m1, 0.0), t);
    }

    // One pixel in side x side says which page it wanted, a different one each frame.
    ivec2 px = ivec2(gl_FragCoord.xy) & (side - 1);
    if (px.x + px.y * side == (flags & (side * side - 1))) {
        int pages = int(pc.vt.x);
        uint offset = 0u;
        for (int m = 0; m < m0; ++m) offset += uint((pages >> m) * (pages >> m));
        int here = pages >> m0;
        ivec2 at = clamp(ivec2(uv * float(here)), ivec2(0), ivec2(here - 1));
        uint bit = offset + uint(at.y * here + at.x);
        // Most pixels want a page someone already asked for: a plain read first, so
        // thousands of pixels don't queue up on the same word with atomics.
        uint mask = 1u << (bit & 31u);
        if ((feedback.wanted[bit >> 5] & mask) == 0u) atomicOr(feedback.wanted[bit >> 5], mask);
    }

    // Steep ground: the layers live, faded in over a short range.
    float steep = 1.0 - n.y;
    if (pc.options.w < 1.0 && steep > pc.options.w - 0.06) {
        vec4 live = terrainSurface(p, n, dpx, dpy);
        ground = mix(ground, live, smoothstep(pc.options.w - 0.06, pc.options.w, steep));
    }
    ground = wetGround(ground, fragUV.y, p, lighting.cloudGlow.z); // by rivers and lakes (kke::Terrain::markWater)
    vec3 lit = shadeSurface(ground.rgb, vec2(0.0, ground.a), n, p, fragPosLightSpace);
    outColor = vec4(lit, reflectionMark(ground.a));
}
