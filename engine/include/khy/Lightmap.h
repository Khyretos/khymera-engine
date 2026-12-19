#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace khy {

struct ModelData;

// Learned from:
//   - xatlas (Jonathan Young, MIT, https://github.com/jpcy/xatlas): the lightmap unwrap, charts packed into one atlas.
//   - Cosine-weighted hemisphere samples (Malley's method: a disc sample lifted onto the hemisphere), as in Pharr, Jakob
//     and Humphreys, "Physically Based Rendering", 4th ed., 13.6.3.

// Task 87 step 1 (docs/LIGHTMAPS.md): a lightmap baker for things that never move, such as the tennis park or a fixed
// indoor map. An option: live light and the probes stay the default, because digging, building, day and night and
// destruction make baked surface light wrong most of the time.
//
//   std::vector<khy::LightmapMesh> still = { khy::lightmapMesh(court, courtMatrix), khy::lightmapMesh(stand, standMatrix) };
//   khy::LightmapLayout layout = khy::layoutLightmap(still, { .texelsPerMeter = 8.0f });  // xatlas: a second UV each
//   khy::LightmapImage light = khy::bakeLightmap(still, layout, lights);                   // rays on the CPU (tinybvh)
//   khy::dilateLightmap(light, 4);                                                          // no dark seams when filtered
//   khy::writeLightmapHdr(light, "lightmaps/park.hdr");
//
// Step 1 is the baker and its file; drawing a model with its lightmap (a second UV set in the model, the lit shaders
// reading it) and the editor's Bake button are the steps after it.

// One mesh that never moves, in world space (its matrix applied).
struct LightmapMesh {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;   // one per position; empty: each triangle's own facing
    std::vector<uint32_t> indices;    // three per triangle
};
// A model's static meshes (skinned ones are left out: they move) as one LightmapMesh, placed by `transform`.
LightmapMesh lightmapMesh(const ModelData& model, const glm::mat4& transform);

// How the atlas is laid out.
struct LightmapLayoutOptions {
    float texelsPerMeter = 8.0f; // how fine the light is: 8 = one texel each 12.5 cm
    uint32_t maxSize = 4096;     // the atlas side at most; past it the charts are scaled down to fit
    uint32_t padding = 2;        // texels between charts, so filtering one never reads its neighbour
};
// Where each mesh lies in the atlas. xatlas splits vertices along chart seams, so each mesh gets its own (longer)
// vertex list: `from` says which input vertex each one copies.
struct LightmapLayout {
    struct Placed {
        std::vector<uint32_t> from;     // per output vertex: its input vertex
        std::vector<glm::vec2> uv;      // per output vertex: 0..1 across the atlas (texel centres at (i + 0.5) / size)
        std::vector<uint32_t> indices;  // the same triangles, on the output vertices
    };
    uint32_t width = 0, height = 0;
    float texelsPerMeter = 0.0f;
    std::vector<Placed> meshes; // one per input mesh, in order
    std::string error;          // what went wrong ("" when the layout is good)
};
// Unwraps every mesh into one atlas (xatlas). An empty mesh list, or one with an index out of range, gives an empty
// layout with `error` set.
LightmapLayout layoutLightmap(const std::vector<LightmapMesh>& meshes, const LightmapLayoutOptions& options = {});

// The light that is baked: the sun, the sky and point lights, in linear colour (the engine's light units).
struct LightmapLights {
    // A sun (the key light): `sunDirection` points from the scene toward the sun; zero colour = no sun.
    glm::vec3 sunDirection{ 0.3f, 1.0f, 0.2f };
    glm::vec3 sunColor{ 3.0f, 2.9f, 2.7f };
    // The sky's light from every direction above, as the ambient a surface open to all of it gets.
    glm::vec3 skyColor{ 0.35f, 0.42f, 0.55f };
    // Lamps.
    struct Point {
        glm::vec3 position{ 0.0f };
        glm::vec3 color{ 1.0f };
        float range = 8.0f;         // m: the light fades to nothing here, as the engine fades a lamp (khy::lampFalloff)
        bool inverseSquare = false; // also 1 / (1 + d^2), as khy::Light::inverseSquare
    };
    std::vector<Point> points;
};

// How the bake samples.
struct LightmapBakeOptions {
    int skyRays = 64;       // rays per texel for the sky (cosine weighted over its hemisphere)
    float bias = 0.002f;    // m a ray starts off the surface, so it does not hit its own triangle
    float skyReach = 50.0f; // m a sky ray looks for something in the way
    uint32_t seed = 1;      // the same seed bakes the same picture
    int threads = 0;        // 0: one per core
};

// The baked light: one linear RGB texel per atlas texel (what reaches the surface; the lit shader multiplies it by the
// surface's colour). `covered` marks the texels a triangle lies on; the others are padding.
struct LightmapImage {
    uint32_t width = 0, height = 0;
    std::vector<glm::vec3> texels;
    std::vector<uint8_t> covered;
    // The texel at (x, y), y down from the top row.
    const glm::vec3& at(uint32_t x, uint32_t y) const { return texels[size_t(y) * width + x]; }
};
// Bakes `lights` onto the atlas: each covered texel's world point and facing come from its triangle; the sun and the
// lamps by one shadow ray each, the sky by `skyRays` rays. Deterministic for a seed, whatever the thread count.
LightmapImage bakeLightmap(const std::vector<LightmapMesh>& meshes, const LightmapLayout& layout, const LightmapLights& lights,
                           const LightmapBakeOptions& options = {});
// Spreads covered texels into the padding around them, `passes` texels out (each uncovered texel takes the mean of its
// covered neighbours), so bilinear filtering at a chart's edge never mixes in black.
void dilateLightmap(LightmapImage& image, int passes);
// Writes the light as a Radiance .hdr (RGBE, linear). False when the file could not be written.
bool writeLightmapHdr(const LightmapImage& image, const std::filesystem::path& file);

} // namespace khy
