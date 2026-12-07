#pragma once
// Credit: see khy/Isosurface.h.
// VoxelField: a volume of ground made of samples on a grid, for the parts of a
// world a heightfield can't hold: caves, overhangs, arches, cliffs and every
// zone the game marks as diggable (docs/VOXELS.md, docs/PROCEDURAL_WORLDS.md
// phase P1, task 164).
//
// Each grid point holds two bytes: a signed distance to the surface
// (negative = solid, in 1/16 of a cell, so it reaches about 8 cells either
// way) and a material id (0 = air, 1.. = the game's materials). Points come in
// chunks of 32 x 32 x 32; a chunk that is all air or all one solid material
// keeps no samples at all (0 bytes), so only chunks the surface passes
// through cost memory. The meshers (khy/Isosurface.h) turn a chunk into
// triangles; khy::ScriptVoxels draws and collides them (voxel.* in Lua).
//
// The world is generated once, at the start, from a Recipe (pure data: the
// same recipe and seed give the same field on every machine); after that it
// changes only through edits (dig, build, paint) and only inside the zones
// the recipe marks as deformable. Every edit is kept in a log, in world
// units, so it can be replayed (a save, a network peer, the same world at
// another cell size).
//
//     khy::voxel::Recipe r;
//     r.cell = 0.5f; r.size = {64, 32, 64}; r.caves = 0.5f;
//     khy::voxel::Field field(r);
//     field.generate(&pool);                       // TaskPool: chunks in parallel
//     std::vector<int> dirty;
//     field.edit({ khy::voxel::Edit::Dig, {10, 4, 10}, 1.5f }, &dirty);
//
// Pure data and maths: no renderer, no physics (tests/test_voxels.cpp).
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class TaskPool;

namespace voxel {

inline constexpr int kChunk = 32;                // points per chunk side
inline constexpr int kChunkPoints = kChunk * kChunk * kChunk;
inline constexpr float kUnits = 16.0f;           // distance steps per cell
inline constexpr int8_t kAir = 127, kSolid = -127; // the far ends of the distance

// One sample: the distance to the surface and the material.
struct Sample {
    int8_t d = kAir;   // signed distance in 1/kUnits cells; < 0 solid
    uint8_t m = 0;     // material: 0 air, else an index into Recipe::materials + 1
    // True when the sample is inside the ground.
    bool solid() const { return d < 0; }
    bool operator==(const Sample& o) const { return d == o.d && m == o.m; }
};

// What a material looks, sounds and feels like. The meshers read `sharp`
// (dual contouring keeps its edges); the rest is for the game.
struct Material {
    std::string name;
    glm::vec3 color{ 0.5f };  // linear albedo
    bool sharp = false;       // cut stone, bricks: flat faces, kept edges
    uint32_t physics = 0;     // the physics material (footsteps, impacts)
    std::string sound;        // audio event when dug ("impact.dirt")
    uint8_t steep = 0;        // drawn as this material where the face is steep (grass on a cliff shows its soil); 0 = itself
    std::string layer;        // the terrain layer it looks like ("grass"): its textures, tint and scale, triplanar; "" = `color`
};

// A box of one material added to the ground (a ruin wall, a block, a pillar).
struct Block {
    glm::vec3 min{ 0.0f }, max{ 0.0f };
    uint8_t material = 1;
    bool carve = false;       // true: cut this box out instead (a doorway, a room)
};

// Everything that decides the world, as data (voxel.create{...} in Lua).
struct Recipe {
    std::string name = "voxels";
    uint64_t seed = 1;
    float cell = 0.5f;               // metres between points (0.5 default, 0.25 fine)
    glm::vec3 origin{ 0.0f };        // the world corner (lowest x, y, z)
    glm::vec3 size{ 32.0f, 16.0f, 32.0f }; // metres; rounded up to whole chunks
    // The ground: ground(x, z) gives its height (the heightfield terrain's,
    // so the two meet); without it the ground is noise hills round groundY.
    std::function<float(float x, float z)> ground;
    bool hasGround = true;           // false: only the blocks (a ruin standing on the land)
    float groundY = 6.0f;            // metres above origin.y
    float hills = 3.0f;              // metres up and down (no `ground` only)
    float hillScale = 24.0f;         // metres across a hill
    float overhang = 0.35f;          // 0 smooth slopes .. 1 ledges, arches and overhangs
    float overhangScale = 7.0f;      // metres across one
    float caves = 0.5f;              // 0 none .. 1 a maze of tunnels
    float caveScale = 14.0f;         // metres along a tunnel's turns
    float caveRadius = 1.6f;         // metres: tunnel half-width
    float caveDepth = 2.5f;          // metres of ground kept over a tunnel (0: they open to the sky)
    // Within `edge` metres of the world's sides caves and overhangs fade out
    // and the ground sinks `sink` metres under ground(x, z), so a heightfield
    // that goes on round the volume covers the joint (one owner per spot).
    float edge = 3.0f;
    float sink = 0.0f;
    // A round zone instead of the whole box (a hole cut in the terrain): >0 =
    // radius in metres round the box's middle; outside it the ground sinks.
    float round = 0.0f;
    // Layers from the top down: `top` (grass) for topDepth metres, then
    // `soil` down to soilDepth, then `stone`. 1-based material indices.
    uint8_t top = 1, soil = 2, stone = 3;
    float topDepth = 0.4f, soilDepth = 2.5f;
    std::vector<Block> blocks;
    std::vector<Material> materials; // index 0 here is material id 1
    // Where edits may change the field. Empty and deformAll false: nowhere
    // (the world stays as generated).
    struct Zone { glm::vec3 min{ 0.0f }, max{ 0.0f }; };
    std::vector<Zone> deformable;
    bool deformAll = false;
};

// One change to the field, in world units (replays at any cell size).
struct Edit {
    // What the edit does: Dig removes ground, Build adds `material`, Paint recolours solid ground, Smooth evens the surface.
    enum Op : uint8_t { Dig, Build, Paint, Smooth };
    // The edit's form: a ball of `radius` or a cube of side 2 * radius.
    enum Shape : uint8_t { Sphere, Cube };
    // What this edit does (see Op).
    Op op = Dig;
    glm::vec3 center{ 0.0f };
    float radius = 1.0f;     // metres (half the side for a cube)
    uint8_t material = 0;    // Build / Paint: the material; Dig: unused
    // The edit's form (see Shape).
    Shape shape = Sphere;
    float strength = 1.0f;   // Smooth only: 0..1 a pass
};

// A volume of ground made of samples on a grid.
class Field {
public:
    // Makes the grid and the material table; nothing is generated yet (all air).
    explicit Field(Recipe recipe);
    ~Field();
    Field(const Field&) = delete;
    Field& operator=(const Field&) = delete;

    // The recipe it was made from.
    const Recipe& recipe() const { return m_recipe; }
    // The size of a cell in metres.
    float cell() const { return m_recipe.cell; }
    // The corner of the grid.
    glm::vec3 origin() const { return m_recipe.origin; }
    glm::ivec3 chunks() const { return m_dims; }          // chunks per axis
    glm::ivec3 points() const { return m_dims * kChunk; } // points per axis
    // How many chunks the grid has.
    size_t chunkCount() const { return m_chunks.size(); }
    // The index of chunk coordinate `c` (x fastest).
    int chunkIndex(const glm::ivec3& c) const { return (c.z * m_dims.y + c.y) * m_dims.x + c.x; }
    // The chunk coordinate of an index (the inverse of chunkIndex()).
    glm::ivec3 chunkCoord(int index) const;
    // Where grid point `p` is in the world (origin + p * cell).
    glm::vec3 pointPosition(const glm::ivec3& p) const { return m_recipe.origin + glm::vec3(p) * m_recipe.cell; }

    // Fills every chunk from the recipe, in parallel over `pool` (null: here).
    // Returns the milliseconds it took.
    double generate(TaskPool* pool = nullptr);
    // Just one chunk (BackgroundJobs-friendly: chunks never share samples).
    void generateChunk(int index);

    // The sample at a point; outside the grid the nearest edge sample (so the
    // surface stops open at the sides instead of closing in a wall).
    Sample at(const glm::ivec3& p) const;
    // Writes the sample at a point (ignored outside the grid); a uniform chunk gets its own samples.
    void set(const glm::ivec3& p, Sample s);
    // Copies the points from `lo` (inclusive) `n` per side into `out`
    // (x fastest), with at() rules outside the grid. What a mesher reads.
    void gather(const glm::ivec3& lo, int n, std::vector<Sample>& out) const;

    // Distance to the surface in metres at any point (trilinear), and its
    // gradient (points from solid to air; not normalised).
    float distance(const glm::vec3& world) const;
    // Central differences of distance() half a cell either side.
    glm::vec3 gradient(const glm::vec3& world) const;
    uint8_t materialAt(const glm::vec3& world) const; // the nearest point's (0 = air)

    // First solid along a ray (direction normalised) within maxDistance.
    struct Hit { glm::vec3 position{ 0.0f }, normal{ 0.0f, 1.0f, 0.0f }; uint8_t material = 0; float distance = 0.0f; };
    // Fills `hit` and returns true when a solid is hit.
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, Hit& hit) const;

    // Applies an edit where the recipe allows it. Appends the chunks whose
    // mesh changes (an edit near a chunk's side touches its neighbour too)
    // to `dirty` and logs the edit. False (nothing changed): outside every
    // deformable zone, or it changed no sample.
    bool edit(const Edit& e, std::vector<int>* dirty = nullptr);
    bool allowed(const glm::vec3& world) const; // inside a deformable zone
    // Every edit applied so far, oldest first (to save or replay them).
    const std::vector<Edit>& edits() const { return m_edits; }
    // Forgets the edit log; the field keeps the changes.
    void clearEditLog() { m_edits.clear(); }

    // Bytes the samples take (uniform chunks: none), and how many chunks hold samples.
    size_t memoryBytes() const;
    // How many chunks hold their own samples (not uniform).
    size_t mixedChunks() const;
    // True when the chunk holds the surface (the meshers can skip the rest).
    bool chunkHasSurface(int index) const;
    // A hash of every sample: the same recipe and edits give the same hash.
    uint64_t hash() const;
    // Materials by id (0 = air: an empty name).
    const Material& material(uint8_t id) const;

    // Distance in metres from the recipe alone (what generate() writes, before
    // edits); exposed for tests and for a preview without a field.
    static float recipeDistance(const Recipe& r, const glm::vec3& world, uint8_t& material);

private:
    // One kChunk-cubed block of samples, or one sample when the whole block is the same.
    struct Chunk {
        // No samples: the whole chunk is `uniform`.
        std::unique_ptr<Sample[]> data;
        Sample uniform{};
        bool surface = false; // holds both solid and air (or touches a neighbour that does)
    };
    Sample* writable(Chunk& c);   // gives a uniform chunk its own samples
    void compact(Chunk& c);       // drops the samples of a chunk that became uniform
    // Appends to `dirty` (once each) every chunk whose mesh reads a point between lo and hi.
    void markDirty(const glm::ivec3& lo, const glm::ivec3& hi, std::vector<int>* dirty) const;
    Recipe m_recipe;
    glm::ivec3 m_dims{ 1 };
    std::vector<Chunk> m_chunks;
    std::vector<Edit> m_edits;
    Material m_airMaterial;
};

// Value noise in 3D and 2D for the recipe (exposed for tests): -1..1, smooth,
// the same on every machine for the same seed.
float noise3(const glm::vec3& p, uint64_t seed);
// The 2D version of noise3().
float noise2(const glm::vec2& p, uint64_t seed);

} // namespace voxel
} // namespace khy
