#pragma once

#include "khy/Mesh.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <functional>
#include <vector>

namespace khy {

// Heightmap terrain (ENG-F75/F76/F77, docs/TERRAIN.md): a square grid of
// heights you can generate from a seed, load from a greyscale image,
// sculpt (raise, lower, smooth, flatten) and paint with up to four ground
// layers. It knows nothing about the GPU or physics: TerrainChunks cuts it
// into meshes with distance LOD, and RigidWorld's HeightField shape
// collides with the same triangles (heightAt() matches them exactly).
//
// Sample (x, z) sits at corner() + (x * spacing, height, z * spacing);
// x runs along world +x, z along world +z.
struct TerrainLayer {
    std::string name;
    glm::vec3 color{0.5f};   // linear, like physics.box colours
    // How it looks up close (ENG-F76): an image (a path the game can load,
    // e.g. a CC0 ground texture) repeated every `scale` metres and tinted
    // by `tint`; with no image the renderer makes a ground pattern from
    // `color`. `roughness` 0 (wet, shiny) .. 1 (dry, dull).
    std::string texture;
    float scale = 4.0f;
    glm::vec3 tint{1.0f};
    float roughness = 0.9f;
};

// A square grid of heights you can shape, erode, paint, cut rivers into and scatter things on.
class Terrain {
public:
    static constexpr int kMinSamples = 9;
    static constexpr int kMaxSamples = 2049;
    static constexpr int kLayers = 4;

    // `size` metres across, `samples` heights per side (clamped to
    // kMinSamples..kMaxSamples), centred on `centre` (its y is the base
    // height: a flat terrain sits there).
    Terrain(float size, int samples, const glm::vec3& centre = glm::vec3(0.0f));

    // How many samples along a side.
    int samples() const { return m_n; }
    // The side length in metres.
    float size() const { return m_size; }
    // The distance between two samples.
    float spacing() const { return m_size / float(m_n - 1); }
    // The corner with the lowest x and z.
    glm::vec3 corner() const { return m_corner; }
    // The middle of the terrain.
    glm::vec3 centre() const { return m_corner + glm::vec3(m_size * 0.5f, 0.0f, m_size * 0.5f); }

    // Heights relative to corner().y, row-major (z * samples + x).
    const std::vector<float>& heights() const { return m_heights; }
    float sample(int x, int z) const; // clamped to the grid
    // Sets one sample's height (relative to corner().y); ignored off the grid or when not finite.
    void setSample(int x, int z, float h);

    // True when the point is over the terrain.
    bool contains(float worldX, float worldZ) const;
    // World height at (x, z), on the same two triangles per cell as the
    // collision (diagonal from (x, z) to (x+1, z+1)); clamped at the edges.
    float heightAt(float worldX, float worldZ) const;
    // Smooth normal there (from the neighbouring samples).
    glm::vec3 normalAt(float worldX, float worldZ) const;
    // Steepness in degrees (0 flat, 90 a wall).
    float slopeAt(float worldX, float worldZ) const;

    // ---- making one
    struct Noise {
        uint32_t seed = 1;
        float height = 20.0f;   // metres from the lowest to the highest point (about)
        float feature = 0.0f;   // metres across the biggest hills; 0 = a quarter of the size
        int octaves = 5;        // layers of finer detail
        float roughness = 0.5f; // how much each finer layer adds (0.3 soft .. 0.7 rocky)
        bool ridged = false;    // mountain ridges instead of rolling hills
        // An island (0 = off): the coast this fraction of half the size from the middle (0.8: four
        // fifths of the way to the edge), wobbling with the noise; past it the land falls to the
        // floor (0, the sea bed). A low strip of coast runs inside it (beaches), the mountains
        // reaching down to it.
        float island = 0.0f;
        // A level plain round the middle (0 = none) out to this fraction of half the size, at
        // `plainHeight` metres: room for a town. The hills and mountains rise beyond it, high in
        // some directions and hardly at all in others (valleys), to `plainHeight` + `height`.
        float plain = 0.0f;
        float plainHeight = 0.0f;
        // A rim (0 = off): the outer band, this fraction of half the size, eases the land down to its
        // lowest height (0), level along the very edge, so a ground plane round the tile carries it
        // on (no cut sides, task 165b). Square, like the tile.
        float rim = 0.0f;
    };
    // Replaces every height with noise (the same seed gives the same land
    // on every machine). The result runs from 0 up to about `height` (with
    // a plain, `plainHeight` + `height`; an island falls to 0 at its coast).
    void generate(const Noise& noise);
    // Replaces every height from a greyscale image (8- or 16-bit PNG, ...):
    // black is 0, white is `height` metres; resampled to the grid. False
    // with `error` when it can't be read.
    [[nodiscard]] bool loadImage(const std::filesystem::path& file, float height, std::string* error = nullptr);
    // Every sample at height `h` (relative to corner().y): flat ground.
    void fill(float h);
    // One tile of a world without edges (ENG-F78, khy::TerrainStream): the same noise as generate(), but read at world
    // positions and scaled by a fixed rule instead of to this tile's own lowest and highest point, so neighbouring tiles
    // meet exactly. Sample (x, z) is global sample (x0 + x, z0 + z) of a grid with this terrain's spacing whose sample
    // (0, 0) is at world (0, 0). Heights run from 0 to `height` (about) above corner().y. The edges' normals are taken
    // from the noise beyond the tile, so tiles shade without a seam.
    void generateTile(const Noise& noise, int64_t x0, int64_t z0);
    // The height generateTile gives global sample (gx, gz) at `spacing` metres.
    static float tileNoiseHeight(const Noise& noise, int64_t gx, int64_t gz, float spacing);

    // ---- sculpting. Brushes fall off smoothly to nothing at `radius`
    // (metres, around a world position; only x and z count). Each returns
    // the samples it changed as a rectangle (empty when it missed).
    struct Rect {
        int x0 = 0, z0 = 0, x1 = -1, z1 = -1; // inclusive
        // True when the rectangle holds no samples.
        bool empty() const { return x1 < x0 || z1 < z0; }
        // Grows it to cover another rectangle.
        void add(const Rect& o);
    };
    Rect raise(const glm::vec3& at, float radius, float metres);   // negative lowers
    // Each sample moves toward the mean of its 3 x 3 neighbours, by `strength` (0..1) times the brush's falloff.
    Rect smooth(const glm::vec3& at, float radius, float strength = 0.5f);
    // Pulls the ground toward `worldHeight` (world y): fully out to 60% of the radius (a flat top a building fits on),
    // easing to nothing at the rim; `strength` 0..1.
    Rect flatten(const glm::vec3& at, float radius, float worldHeight, float strength = 1.0f);

    // ---- weathering (ENG-F77). Hydraulic erosion: `droplets` raindrops,
    // each landing at a random spot (the same for the same seed) and running
    // downhill, picking up soil where it speeds up and dropping it where it
    // slows, so valleys cut in, ridges sharpen and sediment fans out at the
    // feet of slopes (the droplet model of Beyer 2015). ~1 s for 100 000
    // drops on a 257-sample terrain.
    struct Erosion {
        uint32_t seed = 1;
        int droplets = 50000;
        int lifetime = 40;        // steps a drop runs
        float inertia = 0.05f;    // 0: straight down the slope .. 1: keeps its way
        float capacity = 4.0f;    // soil a drop can carry per unit speed and slope
        float minSlope = 0.01f;
        float erosion = 0.3f;     // how fast it picks soil up (0..1)
        float deposition = 0.3f;  // how fast it drops what it can't carry (0..1)
        float evaporation = 0.01f;
        float gravity = 4.0f;
        int radius = 3;           // samples a drop wears away around itself
        // Called now and then with the share of drops done (the load screen's bar, task 217).
        std::function<void(float done)> progress;
    };
    // Wears the land away like rain; returns the changed samples.
    Rect erode(const Erosion& erosion);
    // A river from `source` down the steepest way, through the cells, to the
    // terrain's edge or the first hollow it can't leave (a lake there): a
    // channel `width` metres across and `depth` deep whose bed always runs
    // downhill, its bed and banks painted `layer`. The path in world points
    // (empty when the source is off the terrain).
    struct River {
        glm::vec3 source{0.0f};
        float width = 6.0f;
        float depth = 1.5f;
        int layer = 2;       // painted along it (dirt); -1 = none
        float maxLength = 4000.0f;
    };
    // Digs a river; returns its path in world points.
    std::vector<glm::vec3> carveRiver(const River& river, Rect* changed = nullptr);

    // ---- biomes (ENG-F83): each sample's ground layer from where it is.
    // Rules in order, the first that fits wins: height (world metres),
    // slope (degrees) and moisture (0 dry .. 1 wet: smooth noise of `seed`,
    // `moistureScale` metres across, wetter near rivers carved before and
    // in hollows). Blends over `blend` of each range's edge so biomes don't
    // meet in hard lines. Scatter rules with `layer` then put a biome's
    // trees and rocks only in it.
    struct Biome {
        int layer = 0;
        float minHeight = -1e30f, maxHeight = 1e30f;
        float minSlope = 0.0f, maxSlope = 90.0f;
        float minMoisture = 0.0f, maxMoisture = 1.0f;
    };
    // The rules that decide what a place is made of: height, slope and moisture, with a seed.
    struct Biomes {
        std::vector<Biome> rules;
        uint32_t seed = 1;
        float moistureScale = 0.0f; // 0 = a third of the terrain
        float blend = 0.15f;        // 0..0.5 of each range
    };
    // The moisture the rules see at a sample (0..1).
    float moistureAt(int x, int z, const Biomes& biomes) const;
    // Paints the ground layers over the whole terrain by the rules (each rule's layer where its height, slope and
    // moisture fit, blended at the edges of its ranges); returns the samples painted.
    Rect paintBiomes(const Biomes& biomes);

    // ---- ground layers. Layer 0 is everywhere at first; painting moves
    // weight towards another layer. With autoRock, slopes steeper than
    // rockSlope degrees show layer 1 (rock) whatever was painted.
    std::array<TerrainLayer, kLayers> layers;
    bool autoRock = true;
    float rockSlope = 38.0f;
    // Paints a terrain layer in a circle; returns the changed samples.
    Rect paint(const glm::vec3& at, float radius, int layer, float strength = 1.0f);

    // A copy of the heights, paint and holes inside a rectangle of samples: what the editor keeps to undo a brush stroke.
    struct Patch {
        Rect rect;                                          // the samples it covers (inclusive)
        std::vector<float> heights;                         // row by row
        std::vector<std::array<uint8_t, kLayers>> weights;  // the same order
        std::vector<uint8_t> holes;                         // 1 = hole
    };
    // Copies the samples inside `r` (cut to the grid).
    Patch copyPatch(const Rect& r) const;
    // Puts a copy back; returns the rectangle it changed.
    Rect putPatch(const Patch& patch);
    // Lays what changed between two copies of the same rectangle over the land as it is now: the height difference is added
    // (a dug road stays as deep on new hills), paint and holes that differ are taken from `to`. Where the land still is as
    // `from`, it becomes exactly `to`. Returns the rectangle it changed.
    Rect putDifference(const Patch& from, const Patch& to);
    // Weights 0..255 per layer at a sample (they add up to 255).
    std::array<uint8_t, kLayers> weights(int x, int z) const;
    // What is shown at a sample: the painted weights with autoRock's slope
    // rock blended in (0..1, adding up to 1).
    std::array<float, kLayers> shownWeights(int x, int z) const;
    glm::vec3 colorAt(int x, int z) const; // what a vertex there is coloured
    // shownWeights() of every sample as RGBA8 (layer 0 in red .. layer 3 in
    // alpha), row-major like heights(): the control map the textured
    // terrain shader blends its layers by (Terrain3D's approach).
    std::vector<uint8_t> controlMap() const;

    // ---- holes (ENG-F76): cave mouths, tunnels, wells, a basement. A hole
    // sample takes away every triangle that touches it, from the mesh and
    // from the collision alike (Jolt's no-collision samples), so things
    // fall through where the ground isn't drawn.
    Rect hole(const glm::vec3& at, float radius, bool cut = true); // cut = false fills holes back in
    // One sample a hole (true) or ground again (false); ignored off the grid.
    void setHole(int x, int z, bool hole);
    bool holeSample(int x, int z) const; // false off the grid
    // Over a triangle a hole took away (false off the terrain).
    bool isHole(float worldX, float worldZ) const;
    // Holes over a footprint another ground owns (a voxel world, ScriptVoxels): a circle round the middle of
    // [lo, hi] with `radius` (> 0), else the box [lo, hi] (world x, z). The samples it took (z * resolution + x,
    // only those that were ground) are added to `taken`, so fillSamples puts back exactly those and leaves the
    // holes a script or the brush made. Returns the samples whose triangles changed (empty: none).
    Rect cutArea(const glm::vec2& lo, const glm::vec2& hi, float radius, std::vector<uint32_t>& taken);
    // Ground back at samples cutArea took; returns the samples whose triangles changed.
    Rect fillSamples(const std::vector<uint32_t>& samples);

    // ---- water on the ground (rivers, lakes; khy::ScriptWater marks it): per
    // sample 0 dry .. 1 under water, in between the wet bank just above the
    // waterline. Things aren't scattered there (ScatterRule::maxWet), and the
    // ground there is drawn dark and glossy (terrain.frag; the mesh carries it in uv.y).
    // `level(x, z, out)` gives the water's height where water is near (false elsewhere);
    // samples in the world box [lo, hi] (x, z) that are under it or up to `bank` metres
    // above it get wet. Marks only grow (two waters side by side keep both).
    template <typename Level> Rect markWater(const glm::vec2& lo, const glm::vec2& hi, float bank, Level&& level);
    float wetSample(int x, int z) const; // 0 off the grid
    float wetAt(float worldX, float worldZ) const; // bilinear
    bool anyWet() const { return !m_wet.empty(); } // markWater has marked something
    void clearWater() { m_wet.clear(); ++m_version; } // every sample dry again
    size_t holeCount() const { return m_holeCount; } // how many samples are holes
    // Any hole sample in [x0, x1] x [z0, z1] (inclusive, clamped).
    bool holesIn(int x0, int z0, int x1, int z1) const;
    // heights() with every hole sample set to RigidWorld::kHeightHole, for the collision.
    std::vector<float> collisionHeights() const;

    // ---- scattering things (trees, rocks, grass tufts: ENG-F79). Points on
    // a jittered grid, kept where the rule allows, the same for the same
    // seed on every machine.
    struct ScatterRule {
        float density = 1.0f;     // things per 100 m^2 where allowed (one every 10 x 10 m)
        int layer = -1;           // only where this layer is painted (weight >= minWeight); -1 = anywhere
        float minWeight = 0.5f;
        float maxSlope = 30.0f;   // degrees
        float minHeight = -1e30f, maxHeight = 1e30f; // world heights
        float minScale = 0.8f, maxScale = 1.2f;
        bool alignToSlope = false; // lean with the ground (rocks, grass) or stand straight (trees)
        uint32_t seed = 1;
        glm::vec2 centre{0.0f};   // with radius > 0: only inside this circle (world x, z)
        float radius = 0.0f;
        std::vector<glm::vec3> keepClear; // circles (x, z, radius) left empty: a start, a road, a house
        float maxWet = 0.05f;     // not on ground wetter than this (markWater): no trees in a river; 1 = anywhere (reeds)
        size_t maxCount = 20000;
        // Clumps (Ghost of Tsushima's grass, GDC 2021: blades take the attributes of the Voronoi cell they are in): with
        // clump > 0 m the ground is split into cells about that wide, each with a centre, a facing and a size of its own.
        // clumpPull 0..1 draws each thing towards its cell's centre (open ground between clumps at 1), and it takes on
        // clumpLook 0..1 of its clump's turn and size, so a patch reads as one plant family instead of even noise.
        float clump = 0.0f;
        float clumpPull = 0.5f;
        float clumpLook = 0.5f;
        // At least this far (m) from every other thing of the same rule (a tree's crown, a rock's width): points closer than
        // it to one already kept are left out. 0: no check (the jittered grid already keeps them about 1/sqrt(density) apart).
        float spacing = 0.0f;
    };
    // Where a scattered thing goes: position, turn, size and the way up.
    struct Placement {
        glm::vec3 position{0.0f};
        float yawDegrees = 0.0f;
        float scale = 1.0f;
        glm::vec3 up{0.0f, 1.0f, 0.0f};
        glm::mat4 transform() const; // translate, lean to `up`, turn by yaw, scale
    };
    // Picks places by a rule (height, slope, spacing, density); returns them.
    std::vector<Placement> scatter(const ScatterRule& rule) const;

    // ---- keeping it with a level (ENG-F75): a small binary file
    // (.kkterrain): size, samples, position, the layers (with their
    // textures) and rock rule, every height, every painted weight and the
    // holes, so sculpting, painting and cutting survive. Files from before
    // holes and textures still load.
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    // Null (and why) when it can't be read or isn't one.
    static std::unique_ptr<Terrain> load(const std::filesystem::path& file, std::string* error = nullptr);

    // Bumps with every change to heights; paintVersion with every paint.
    uint64_t version() const { return m_version; }
    uint64_t paintVersion() const { return m_paintVersion; } // bumps with every paint (layers, biomes)

    // The mesh for samples [x0, x0+cellsX] x [z0, z0+cellsZ], every `step`
    // samples (1 = full detail; halved until it divides both). With
    // `skirt` > 0, the edges get a curtain that deep, hiding cracks
    // between neighbours drawn at a different step. World positions.
    // Holes: their triangles are left out, and a piece with holes is
    // always drawn at full detail so they keep their shape far away.
    void buildMesh(int x0, int z0, int cellsX, int cellsZ, int step, float skirt, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) const;
    // The step buildMesh really uses for that piece (halved until it
    // divides both sizes; 1 where it has holes).
    int meshStep(int x0, int z0, int cellsX, int cellsZ, int step) const;
    // The height of the surface buildMesh draws for the piece starting at
    // sample (x0, z0) with `step` (from meshStep): heightAt on that coarser
    // grid, same diagonal. Far away the drawn ground is coarser than the
    // true ground; things standing on it are put on this one (ScriptTerrain),
    // so they don't float over a hollow or sink into a bump.
    float drawnHeightAt(float worldX, float worldZ, int x0, int z0, int step) const;

private:
    Rect brushRect(const glm::vec3& at, float radius) const; // the samples a brush at `at` with `radius` can reach
    float falloff(float dx, float dz, float radius) const; // a brush's weight at (dx, dz) from its middle: (1 - d^2/r^2)^2, 0 past r
    int m_n = 0;
    float m_size = 0.0f;
    glm::vec3 m_corner{0.0f};
    std::vector<float> m_heights;
    std::vector<std::array<uint8_t, kLayers>> m_weights;
    // generateTile: the noise and where the tile sits, for heights just past its edges (normals).
    bool m_tiled = false;
    Noise m_tileNoise;
    int64_t m_tileX0 = 0, m_tileZ0 = 0;
    float edgeSample(int x, int z) const; // sample(), or the noise past the edge of a tile
    std::vector<uint8_t> m_holes; // 1 = hole, per sample
    size_t m_holeCount = 0;
    std::vector<uint8_t> m_wet; // markWater: 0 dry .. 255 under water, per sample; empty = all dry
    uint64_t m_version = 1, m_paintVersion = 1;
};

// Marks water on a box of the terrain with a bank, using a function for the level.
template <typename Level> Terrain::Rect Terrain::markWater(const glm::vec2& lo, const glm::vec2& hi, float bank, Level&& level) {
    Rect r;
    if (m_n <= 0) return r;
    const float s = spacing();
    const int x0 = std::max(0, int(std::floor((lo.x - m_corner.x) / s))), x1 = std::min(m_n - 1, int(std::ceil((hi.x - m_corner.x) / s)));
    const int z0 = std::max(0, int(std::floor((lo.y - m_corner.z) / s))), z1 = std::min(m_n - 1, int(std::ceil((hi.y - m_corner.z) / s)));
    if (x1 < x0 || z1 < z0) return r;
    bank = std::max(bank, 1e-3f);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            float water = 0.0f;
            if (!level(glm::vec2(m_corner.x + float(x) * s, m_corner.z + float(z) * s), water)) continue;
            const float above = m_corner.y + sample(x, z) - water; // metres over the water (negative: under it)
            if (above >= bank) continue;
            const float w = above <= 0.0f ? 1.0f : 1.0f - above / bank;
            if (m_wet.empty()) m_wet.assign(m_heights.size(), 0);
            uint8_t& cell = m_wet[size_t(z) * size_t(m_n) + size_t(x)];
            const uint8_t v = uint8_t(std::lround(std::clamp(w, 0.0f, 1.0f) * 255.0f));
            if (v <= cell) continue;
            cell = v;
            if (r.empty()) r = Rect{ x, z, x, z };
            r.x0 = std::min(r.x0, x);
            r.z0 = std::min(r.z0, z);
            r.x1 = std::max(r.x1, x);
            r.z1 = std::max(r.z1, z);
        }
    if (!r.empty()) ++m_version;
    return r;
}

// A ground pattern for a terrain layer with no image of its own (ENG-F76):
// `size` x `size` RGBA8 pixels (sRGB) that repeat seamlessly, made from
// `color` with detail picked by `kind` ("grass", "rock", "dirt", "sand",
// "snow"; anything else gets a plain mottled ground). Alpha is a height
// (0 low .. 255 high) the shader uses to blend layers by: stones stick out
// of the grass round them instead of fading into it (Terrain3D's height
// blending). The same seed gives the same pixels on every machine.
std::vector<uint8_t> terrainGroundPattern(const std::string& kind, const glm::vec3& color, int size = 256, uint32_t seed = 1);

// Which detail each chunk of a terrain is drawn at, by distance from the
// camera. Chunks are `cells` x `cells` samples; the step doubles every
// `lodDistance` metres (1, 2, 4, 8). update() says which chunks need a new
// mesh (their step changed, or the terrain changed under them).
class TerrainChunks {
public:
    // One chunk: where it starts, the step it is drawn at, and whether it must be built again.
    struct Chunk {
        int x0 = 0, z0 = 0;   // first sample
        int step = 0;         // drawn at; 0 = not built yet
        bool dirty = true;    // heights or paint changed inside it
    };
    TerrainChunks(const Terrain& terrain, int cells = 32, float lodDistance = 60.0f);
    // How many cells a chunk has per side.
    int cells() const { return m_cells; }
    // The chunks.
    std::vector<Chunk>& chunks() { return m_chunks; }
    // The chunks (read only).
    const std::vector<Chunk>& chunks() const { return m_chunks; }
    // Marks the chunks touching `r` (samples) dirty.
    void touch(const Terrain::Rect& r);
    // Marks every chunk dirty (the whole terrain changed).
    void touchAll();
    // The step a chunk wants from `camera`.
    int stepFor(const Chunk& c, const glm::vec3& camera) const;
    // Indices of chunks to rebuild now (at most `budget` per call, nearest first).
    std::vector<size_t> update(const glm::vec3& camera, size_t budget = 8);
    // After rebuilding chunk i at `step`.
    void built(size_t i, int step);

private:
    const Terrain& m_terrain;
    int m_cells;
    float m_lodDistance;
    std::vector<Chunk> m_chunks;
};

} // namespace khy
