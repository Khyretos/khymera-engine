#pragma once
// Credit: see khy/Isosurface.h.
// ScriptVoxels: voxel worlds for Lua scripts, voxel.* (docs/VOXELS.md, task 164).
//
//   local w = voxel.create{ pos = Vec(-32, -8, -32), size = Vec(64, 32, 64), cell = 0.5,
//                           ground = "terrain", caves = 0.6, deformable = true }
//   if voxel.ready(w) then voxel.dig(w, hitPoint, 1.2) end
//
// Each world is a khy::voxel::Field (khy/VoxelField.h) meshed chunk by chunk
// with one of the meshers in khy/Isosurface.h. Generating and meshing run on
// worker threads (BackgroundJobs): the frame never waits for them. Finished
// chunks are drawn (one DynamicMeshRenderer each, lit and shadowed) and
// collide (one static Jolt mesh each), a few a frame within uploadsPerFrame.
// A dig or a build changes the field on the main thread (a fraction of a
// millisecond) and re-meshes only the chunks it touched, on the workers.
//
// The editor's Voxels view (EditorVoxelUi.cpp) lists the worlds with their
// costs and changes every setting live: the mesher, the cell size, the
// recipe (regenerated, the edits replayed on top), the upload budget.
#include "khy/BackgroundJobs.h"
#include "khy/Isosurface.h"
#include "khy/VoxelField.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

class Application;
class DynamicMeshRenderer;
class RigidWorld;
class ScriptVM;
struct RenderContext;
struct ShadowRenderContext;

// Voxel worlds for Lua scripts: it makes, meshes, draws and changes them.
class ScriptVoxels {
public:
    // Without an app (tests) nothing is drawn; without a world nothing collides.
    ScriptVoxels(Application* app, RigidWorld* world);
    ~ScriptVoxels();
    ScriptVoxels(const ScriptVoxels&) = delete;
    ScriptVoxels& operator=(const ScriptVoxels&) = delete;

    // Adds the voxel.* functions to a script.
    void bind(ScriptVM& vm);
    // Takes finished jobs, uploads chunks within the budget, applies edits that waited.
    void update(float dt);
    // Draws the visible worlds' chunks in the view (layered chunks through the terrain's layers when it can).
    void render(const RenderContext& ctx);
    // Draws their chunks into the shadow map.
    void renderShadow(const ShadowRenderContext& ctx);
    // Drops the worlds `source` made.
    void release(const std::string& source);
    // Drops every world.
    void clear();
    // Waits for every job (tests and headless runs): the worlds are ready after it.
    void finish();
    // Where the camera is, for the far ground levels: render() sets it each frame; tests and headless runs call this.
    void setCamera(const glm::vec3& eye) {
        m_eye = eye;
        m_hasEye = true;
    }

    // ground = "terrain": the height of the heightfield at (x, z); false off it.
    using Ground = std::function<bool(float x, float z, float& height)>;
    // Sets what the ground under the voxels is.
    void setGround(Ground ground) { m_ground = std::move(ground); }
    // holes = true (voxel.create): the terrain is cut away where the world owns the ground (inside its edge) and
    // put back when the world goes, one owner per spot (ownedGround). `cut(lo, hi, radius, taken)` cuts a circle round the middle
    // of [lo, hi] (radius > 0) or the box, adds the samples it took to `taken` and returns which terrain it cut
    // (0: none); `fill(terrain, samples)` puts them back if that terrain is still there.
    struct TerrainHoles {
        std::function<uint64_t(const glm::vec2& lo, const glm::vec2& hi, float radius, std::vector<uint32_t>& taken)> cut;
        std::function<void(uint64_t terrain, const std::vector<uint32_t>& samples)> fill;
    };
    // Sets how the terrain is cut under a world with holes = true.
    void setTerrainHoles(TerrainHoles holes) { m_holes = std::move(holes); }
    // The shared material table (ground = "terrain"): a material with `layer`, a terrain layer's name, is drawn like
    // that layer of the terrain round it, with the same textures, tint and scale, triplanar (TerrainLook::drawVoxels),
    // so the voxel ground and the terrain meet without a seam. `index(name)` gives the layer (-1: none); `draw` draws
    // one chunk with the terrain's look and returns false when it can't now (the chunk then shows its colours).
    struct TerrainLayers {
        std::function<int(const std::string& name)> index;
        std::function<bool(const RenderContext& ctx, DynamicMeshRenderer& mesh)> draw;
    };
    // Sets how materials borrow the terrain's layers.
    void setTerrainLayers(TerrainLayers layers) { m_layers = std::move(layers); }
    // The uv a vertex showing terrain layer `layer` (0..3) carries: a corner of the unit square, so the weights blend
    // bilinearly across a triangle between two materials (voxel_ground.frag reads them back).
    static glm::vec2 layerUv(int layer) { return glm::vec2(float(layer & 1), float((layer >> 1) & 1)); }

    // The settings: chunk uploads per frame, colour wobble and so on.
    struct Settings {
        int uploadsPerFrame = 6;    // chunks drawn and collided each frame, at most
        float tint = 0.06f;         // colour wobble per vertex (0 flat .. 0.2 patchy)
        float steepSlope = 0.62f;   // faces whose up is below this show the steep material
        float roughness = 0.9f;
        bool collision = true;
        int threads = 0;            // workers; 0 = cores - 2 (at least 1)
        size_t maxPoints = size_t(96) << 20; // per world (2 bytes each when every chunk holds samples)
        // Far ground, smooth mesher only (khy/VoxelLod.h): chunks farther than this from the camera are
        // meshed from every 2nd point, twice as far every 4th, up to lodLevels; 0 = every chunk full.
        float lodDistance = 0.0f;   // metres
        int lodLevels = 2;
    };
    Settings settings;

    // Timing of filling, meshing and uploading.
    struct Stats {
        double fillMs = 0.0;        // filling the field: wall time, all workers
        double meshMs = 0.0;        // meshing every chunk once: sum of worker time
        double readyMs = 0.0;       // from voxel.create to every chunk drawn
        double lastEditMs = 0.0;    // main thread: the edit and gathering the chunks it touched
        double lastRemeshMs = 0.0;  // wall time from that edit to its chunks drawn
        size_t triangles = 0, meshBytes = 0, surfaceChunks = 0, uploads = 0;
        size_t coarseChunks = 0;    // chunks drawn coarser than full (far ground)
        size_t layeredChunks = 0;   // chunks drawn with the terrain's layers (TerrainLayers)
    };
    // The mesh a worker made and how long it took.
    struct MeshResult {
        std::shared_ptr<voxel::ChunkMesh> mesh;
        double ms = 0.0; // worker time
    };
    // One chunk: its mesh, its body and its size.
    struct Chunk {
        std::unique_ptr<DynamicMeshRenderer> mesh;
        uint32_t body = 0xffffffffu; // RigidWorld::kNoBody
        size_t triangles = 0, vertices = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
        uint64_t version = 0;        // the newest change asked for
        std::shared_ptr<BackgroundJobs::TypedTicket<MeshResult>> ticket;
        uint64_t ticketVersion = 0;
        std::shared_ptr<voxel::ChunkMesh> ready; // made, waiting for an upload slot
        uint64_t readyVersion = 0;
        // Far ground: the level and finer sides it is (being) meshed at, and whether by VoxelLod.
        int lod = 0;
        uint8_t finerSides = 0;
        bool lodMesher = false;
        bool layered = false;        // every vertex shows a terrain layer: drawn with the terrain's look
    };
    // How a world is doing: filling, meshing or ready.
    enum class State : uint8_t { Filling, Meshing, Ready };
    // One voxel world: its recipe, field and chunks.
    struct World {
        int id = 0;
        std::string source, name;
        voxel::Recipe recipe;
        voxel::MeshOptions mesh;
        bool groundFromTerrain = false;
        bool holes = false;                 // the terrain cut away over it (TerrainHoles)
        uint64_t holesIn = 0;               // the terrain it cut (0: none)
        std::vector<uint32_t> holeSamples;  // the samples it took
        std::unique_ptr<voxel::Field> field;
        std::vector<Chunk> chunks;
        State state = State::Filling;
        size_t pending = 0;         // jobs still running in this state
        std::vector<std::shared_ptr<BackgroundJobs::Ticket>> fills;
        std::vector<voxel::Edit> waiting; // edits made before it was ready (applied then)
        bool visible = true;
        Stats stats;
        double startedAt = 0.0, editAt = 0.0, fillStart = 0.0;
        bool editInFlight = false;
    };
    // All the worlds.
    const std::vector<std::unique_ptr<World>>& worlds() const { return m_worlds; }
    // A world by id, or null.
    World* find(int id);

    // Editor and Lua: the same world made again from `recipe` (another cell
    // size, seed or cave amount); its edits so far are replayed on top.
    void regenerate(World& w, const voxel::Recipe& recipe, bool keepEdits = true);
    // Every chunk meshed again with these options (the mesher, the dual contouring bias).
    void remesh(World& w, const voxel::MeshOptions& options);
    // Editor and Lua: the terrain cut away over the world (or put back): now when it is ready, else once it is, and
    // again after each regenerate.
    void cutTerrain(World& w, bool cut);
    // Where the world owns the ground (holes): the box half its edge fade inside its sides (radius 0), or the
    // circle half the edge fade inside its round zone.
    static void ownedGround(const World& w, glm::vec2& lo, glm::vec2& hi, float& radius);
    // An edit as voxel.dig does it: applied now when the world is ready, else when it is.
    bool edit(World& w, const voxel::Edit& e, std::string* why = nullptr);
    // The Lua table that makes this world (the editor's Copy as Lua).
    static std::string toLua(const World& w);

private:
    // The worker pool, made on first use (settings.threads, else cores - 2).
    BackgroundJobs& jobs();
    // A fresh field from the recipe, one fill job per chunk (old jobs and chunks dropped).
    void startFill(World& w);
    // Meshes one chunk on a worker; `gatherHere` copies its voxels now (the
    // field may change before the job runs), else the job reads the field.
    void startMesh(World& w, int chunk, bool gatherHere);
    // True when a voxel world builds far chunks at lower detail.
    bool lodOn(const World& w) const;
    void updateLod(World& w); // levels from the camera, re-meshing chunks whose level or sides changed
    // A meshed chunk onto the GPU (material colours or terrain layers) and,
    // with collision on, as a static mesh body sounding like its main material.
    void upload(World& w, int index, const voxel::ChunkMesh& m);
    // Stops the chunk's job and drops its body and mesh.
    void dropChunk(Chunk& c);
    void dropWorld(World& w); // its jobs stopped, its chunks gone, the terrain under it put back
    // Cuts (or fills back) the terrain under a voxel world's ground.
    void applyHoles(World& w, bool cut);
    void retireMesh(Chunk& c); // through Application::retire: a frame in flight may still draw it
    // voxel.create's table at `index` into the world's recipe (name, seed, cell, pos, size, ground, caves, materials ...).
    void readRecipe(lua_State* L, int index, World& w);
    Application* m_app;
    RigidWorld* m_world;
    Ground m_ground;
    TerrainHoles m_holes;
    TerrainLayers m_layers;
    std::unique_ptr<BackgroundJobs> m_jobs;
    std::vector<std::unique_ptr<World>> m_worlds;
    int m_nextId = 1;
    double m_clock = 0.0; // seconds since made (update's dt summed; the wall clock for stats)
    glm::vec3 m_eye{ 0.0f };   // the camera, from the last render (far ground levels)
    bool m_hasEye = false;
    double m_lodCheckAt = 0.0;
};

} // namespace khy
