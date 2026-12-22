#pragma once
// ScriptTerrain: the terrain Lua scripts make with terrain.* (docs/TERRAIN.md).
#include "khy/Terrain.h"
#include "khy/TerrainStream.h"
#include "khy/VirtualTexturePages.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <functional>
#include <optional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct lua_State;

namespace khy {

class Application;
class DynamicMeshRenderer;
class ModelModule;
class RigidWorld;
class ScriptVM;
class TerrainLook;
struct ModelData;
struct RenderContext;
class GrassField;
struct GrassGround;
struct ShadowRenderContext;

// One terrain for the whole game, owned by the script that made it: drawn
// in chunks with distance LOD (khy::TerrainChunks), colliding through a
// static height field in the RigidWorld (so bodies, characters, rays, AI
// ground height and nav.build all see it). Sculpting rebuilds the touched
// chunks at once and the collision a moment after the brush stops.
class ScriptTerrain {
public:
    // Without an app (tests) nothing is drawn; without a world nothing collides.
    ScriptTerrain(Application* app, RigidWorld* world);
    ~ScriptTerrain();
    ScriptTerrain(const ScriptTerrain&) = delete;
    ScriptTerrain& operator=(const ScriptTerrain&) = delete;

    // Adds the terrain.* functions to a script.
    void bind(ScriptVM& vm);
    // Where terrain.scatter's models are spawned (none: scatter is an error).
    void setModels(ModelModule* models) { m_models = models; }
    // Chunk meshes for the camera at `camera`, and the collision when it's due.
    void update(float dt, const glm::vec3& camera);
    // Draws the chunks in view (and the streamed tiles, the grass blades).
    void render(const RenderContext& ctx);
    // Draws the chunks into the shadow map.
    void renderShadow(const ShadowRenderContext& ctx);
    // Takes the terrain away if `source` made it.
    void release(const std::string& source);
    // Takes the terrain away whoever made it: what was scattered, its collision, blades, look and chunks.
    void clear();

    // The terrain.
    Terrain* terrain() { return m_terrain.get(); }
    // The layer named `name` (TerrainLayer::name, case as written), or -1: what a voxel material's `layer` names.
    int layerIndex(const std::string& name) const;
    // Draws a voxel chunk with the terrain's layers (TerrainLook::drawVoxels); false when the textured look can't
    // draw now (not made yet, textured off): the chunk then shows its own colours.
    bool drawVoxels(const RenderContext& ctx, DynamicMeshRenderer& mesh);
    // Counts the terrains made here: tells one terrain from the next one at the same address (voxel holes).
    uint64_t made() const { return m_made; }
    // Water was put on the land (khy::ScriptWater: a river or a lake): marks the ground
    // under it and up to `bank` metres above it wet (Terrain::markWater; drawn dark and
    // glossy), and takes away what was scattered there (trees in a river). `level` gives
    // the water's height near (x, z), false away from it. Returns how many things went.
    size_t waterAdded(const glm::vec2& lo, const glm::vec2& hi, float bank, const std::function<bool(const glm::vec2&, float&)>& level);
    const std::string& owner() const { return m_owner; } // the script (source) that made the terrain
    // The generator's settings (the editor's Terrain row, 19 Dec: "be able to see the script ... and adjust some parameters,
    // the position, the size, the mountains"): what terrain.create was given, each as numbers (a flag 0 or 1, the place
    // three), and the editor's changes laid over them the next time the script makes the land.
    struct Setting {
        const char* key;   // terrain.create's field
        const char* label; // the Inspector's name
        const char* tip;
        int count = 1;     // 3: a place
        bool flag = false; // on or off
        bool whole = false;
        float min = 0.0f, max = 0.0f;
        const char* unit = "";
    };
    static const std::vector<Setting>& settings(); // every one, in the Inspector's order
    // What the land now standing was made with (after the editor's changes), by Setting::key. Empty before terrain.create.
    const std::map<std::string, std::vector<float>>& madeWith() const { return m_madeWith; }
    // What the script itself gave terrain.create (before the editor's changes): where a reset arrow goes back to.
    const std::map<std::string, std::vector<float>>& given() const { return m_given; }
    // terrain.create's from = "data/land.json#/town1": where the game keeps these settings itself ("" none). The editor
    // then edits that data; without it, its changes are kept in editor_placed.json "terrain" (settingsOverride).
    const std::string& from() const { return m_from; }
    // The editor's changes (ScriptModule points this at editor_placed.json's "terrain"): each key here wins over the
    // script's own value when terrain.create runs. Null or empty: the script's numbers.
    const std::map<std::string, std::vector<float>>* settingsOverride = nullptr;
    // Grazing (docs/WILDLIFE.md): an animal eats the grass (terrain.grass) round
    // (x, z). Each tuft within `radius` loses `bite` of its height (it keeps at
    // least a stub, 15%) and grows back at grassRegrowth of its height a second.
    // Returns how much was eaten, in whole tufts. Grass only; trees and rocks
    // scattered with terrain.scatter are never eaten.
    float graze(float x, float z, float radius, float bite);
    float grassRegrowth = 1.0f / 600.0f; // all of it back in ten minutes
    size_t grazedCount() const;          // tufts not yet grown back
    // Grass at these spots without a model drawn for it (tests, or a game that
    // draws its own): grazed and grown back like terrain.grass. Returns its group.
    int addGrass(std::vector<Terrain::Placement> placed);
    // How much grass stands within `radius` of (x, z), in whole tufts (a
    // tuft grazed to its stub counts 0).
    float grassAt(float x, float z, float radius);
    // The editor's terrain brush changed these samples (khy::applyBrush, Terrain::putPatch): the chunks, the
    // paint, what was scattered there and the collision follow.
    void edited(const Terrain::Rect& r) { touched(r); }
    // The editor's brush is about to change the land: the land as it is now is kept (once), so remake() knows the strokes.
    void beginStrokes();
    // Runs `run`, which runs the owner's script again (a setting changed, or its file), and lays the editor's brush strokes
    // over the new land, saved ones and ones not saved yet: as a difference, so they go along with other hills. A land of
    // another place, size or detail starts without the unsaved ones. Returns what `run` returned.
    bool remake(const std::function<bool()>& run);
    // The script whose land the strokes belong to: owner(), or the last one while its script fails to run (a typo in the Lua
    // file: no land, and the strokes wait for the next run). "" for none.
    const std::string& strokesOwner() const { return m_waiting ? m_waitingOwner : m_owner; }
    // The paused editor's sculpting (G919): update() does not run while the game is paused, so after an edit the
    // stroke's chunks, look and collision are brought up to date from here (the editor's scene view, each frame), for up to 300
    // frames after the last edit, with no time passing for the grass. True while there was such work.
    bool updateAfterEdit(const glm::vec3& camera);
    // Keeps the brush work (heights, paint, holes) in terrain_editor.kkterrain in the game's folder; terrain.create
    // puts it back on the land it makes when the size and place match. `where` names the file.
    [[nodiscard]] bool saveEdits(std::string* where = nullptr, std::string* error = nullptr) const;
    // Where the brush work is kept: the game's folder (or the working folder) / terrain_editor.kkterrain.
    std::filesystem::path editsFile() const;
    uint32_t collisionBody() const { return m_body; } // its height-field body in the RigidWorld (kNoBody when none)
    // The editor's eye on the Terrain row (G917: the eye on the land changed its icon and the ground stayed drawn): no
    // chunk is drawn while hidden, the ones made later included, nor its grass blades; the land still holds things up. For
    // this run only.
    void setHidden(bool hidden);
    bool hidden() const { return m_hidden; } // setHidden(true) and not shown again yet
    // Whether `mesh` is one of this land's chunks (the editor shows them as the one Terrain row, not as loose meshes).
    bool drawsWith(const void* mesh) const;
    size_t chunksBuilt() const { return m_chunksBuilt; } // meshes made so far (all chunks, all rebuilds)
    size_t chunkCount() const { return m_meshes.size(); } // the chunks it is drawn in
    size_t drawnLastFrame() const { return m_drawnLastFrame; } // chunks in view last frame
    // terrain.stream (ENG-F78): the streamed tiles, null when not streaming.
    TerrainStream* stream() { return m_stream.get(); }
    size_t streamedTiles() const { return m_tiles.size(); } // tiles loaded now (terrain.stream)
    // The largest streamed world a script may describe (tiles in all).
    size_t maxStreamTiles = 65536;
    // terrain.blades (khy::GrassField): the grass drawn blade by blade on a layer, null when off.
    GrassField* blades() { return m_blades.get(); }
    // The textured look (ENG-F76; null before the first draw, without an
    // app, or with terrain.look{textured = false}).
    TerrainLook* look() { return m_look.get(); }
    // Textured layers (terrain.look): off draws the flat vertex colours of before.
    bool textured = true;

    // Where terrain.create{image = "..."} looks (relative names only), in order.
    std::vector<std::filesystem::path> searchDirs;
    // The largest terrain a script may make (samples per side).
    int maxSamples = 1025;

    // Collision catches up this long after the last brush stroke (and at
    // least this often while one goes on: 4 x the delay).
    float collisionDelay = 0.25f;
    size_t chunkBuildsPerFrame = 8;
    // terrain.scatter: at most this many things on the terrain in all.
    size_t maxScattered = 50000;
    // How many things were scattered.
    size_t scatteredCount() const;

private:
    // These samples changed: their chunks, the look's paint, the blades and what stands there follow.
    void touched(const Terrain::Rect& r);
    // The height-field body again from the heights now (holes have no collision).
    void rebuildCollision();
    // A ground body FEMFX must not see as a box (PhysicsBridgeModule::ignore).
    void notMirrored(uint32_t body);
    // Things scattered on the terrain (terrain.scatter), kept on the ground when it's sculpted.
    struct ScatterGroup {
        int id = 0;
        std::vector<Terrain::Placement> placed;
        std::vector<uint32_t> instances; // ModelModule instances, one per placement
        std::vector<uint32_t> bodies;    // RigidWorld bodies when solid (else empty)
        float solidRadius = 0.0f, solidHalfHeight = 0.0f;
        bool align = false;
        float maxWet = 0.05f; // Terrain::ScatterRule::maxWet: water made later takes away what stands in it
        // terrain.grass: what grazing left of each tuft (empty: all whole) and
        // which are growing back; a grid of 8 m cells to find them (made on the first bite).
        bool grass = false;
        std::vector<float> grazed;
        std::vector<uint32_t> bitten;
        std::vector<std::vector<uint32_t>> cells;
        glm::vec2 cellLo{ 0.0f };
        int cellsX = 0, cellsZ = 0;
    };
    static constexpr float kGrazeCell = 8.0f;
    // terrain.grass: puts each tuft in its 8 m cell (once, on the first bite), so grazing finds the near ones fast.
    void indexGrass(ScatterGroup& g);
    // A placement's transform as drawn (grazed grass shorter).
    static glm::mat4 shown(const ScatterGroup& g, size_t i);
    // Grazed tufts grow back (grassRegrowth a second), drawn taller as they do.
    void regrow(float dt);
    // Takes a scattered group's models and bodies away.
    void removeGroup(ScatterGroup& g);
    // terrain.scatter's work after the model is known (terrain.grass uses it too):
    // the rule from the table at 1, the placements, sway and tint. Pushes group, count.
    int scatterLua(lua_State* L, Terrain& t, uint32_t model, const ModelData* data, float defaultSway, float tintSpread);
    // A solid scattered thing's static capsule (a tree trunk), when the group is solid.
    void addBody(ScatterGroup& g, const Terrain::Placement& p);
    // What was scattered over these samples back onto the ground (and off it where water or a hole came).
    void reground(const Terrain::Rect& r);
    // Puts what was scattered on the chunks rebuilt this frame onto the ground
    // as those chunks draw it (Terrain::drawnHeightAt). Bodies stay on the true ground.
    void settle(const std::vector<size_t>& rebuilt);
    // One group onto the chunks with a step in stepOf (index = chunk; 0 = leave
    // alone); `move` = its instances too (false: not spawned yet).
    void settle(ScatterGroup& g, const std::vector<int>& stepOf, bool move);
    std::vector<int> drawnSteps() const; // every built chunk's step as buildMesh drew it
    ModelModule* m_models = nullptr;
    std::unique_ptr<GrassField> m_blades; // terrain.blades
    int m_bladesLayer = 0;
    float m_bladesMaxSlope = 40.0f, m_bladesMaxWet = 0.3f;
    std::vector<glm::vec4> m_bladesKeepOut; // terrain.bladesKeepOut: world x z rectangles (lo x, lo z, hi x, hi z) with no blades
    // The ground grass blades stand on at that point (height, normal, whether blades may grow there).
    GrassGround bladesGround(float x, float z) const;
    std::vector<ScatterGroup> m_groups;
    int m_nextGroup = 1;
    Application* m_app;
    bool m_rangeWarned = false; // the warning about a land wider than the camera's draw range was logged
    RigidWorld* m_world;
    std::unique_ptr<Terrain> m_terrain;
    uint64_t m_made = 0;
    std::unique_ptr<TerrainChunks> m_chunks;
    std::unique_ptr<TerrainLook> m_look;
    float m_lookHeightBlend = 0.5f, m_lookDetiling = 0.6f; // terrain.look, kept for a new TerrainLook
    bool m_lookTriplanar = true;
    // terrain.look{virtual, texelsPerMetre, liveSteepness, bakesPerFrame, virtualMips, virtualCompressed, virtualFeedback} (ENG-F09)
    bool m_lookVirtual = false;
    float m_lookTexelsPerMetre = 64.0f, m_lookLiveSteepness = 1.0f;
    int m_lookBakesPerFrame = 24;
    VirtualTextureOptions m_lookVirtualOptions;
    // Hands the terrain.look settings to the textured look (the cheap look override turns the costly parts off).
    void applyLook();
    // An image a layer names (relative): where it is, "" when nowhere.
    std::string findFile(const std::string& name) const;
    std::vector<std::unique_ptr<DynamicMeshRenderer>> m_meshes; // per chunk, made on first build
    std::vector<size_t> m_meshIndices;                          // per chunk: indices uploaded (0 = nothing to draw)
    std::vector<std::pair<glm::vec3, glm::vec3>> m_bounds;      // per chunk: world bounds of its mesh
    size_t m_drawnLastFrame = 0;
    std::string m_owner;
    bool m_hidden = false; // setHidden()
    // A new chunk mesh: named in the editor's list as the land's ("Terrain chunk 3 (made by look.lua)") and hidden
    // when the land is.
    void meshMade(DynamicMeshRenderer& mesh, size_t chunk);
    std::map<std::string, std::vector<float>> m_madeWith; // madeWith()
    std::map<std::string, std::vector<float>> m_given;    // given()
    std::string m_from;                                    // from()
    uint32_t m_body = 0xffffffffu;   // RigidWorld::kNoBody
    uint32_t m_material = 0;         // terrain.create{material}: what footsteps and impacts on it sound like
    bool m_collisionDirty = false;
    int m_editFrames = 0;       // updateAfterEdit may still run this many frames (set by touched())
    bool m_noRegrow = false;    // updateAfterEdit's update: the paused game's grass does not grow back
    // The land without the editor's strokes, for remake(): as terrain.create made it when a saved terrain_editor.kkterrain
    // went on top, else as it was before the first stroke. Empty: no strokes, or a shipping build.
    Terrain::Patch m_unstroked;
    bool m_strokesBegun = false; // beginStrokes() since the land was made
    // remake() is running the script: the strokes to lay over the new land.
    struct Strokes {
        Terrain::Patch from, to;
        float size = 0.0f;
        int samples = 0;
        glm::vec3 corner{ 0.0f };
        bool begun = false;    // beginStrokes() was called: some may not be saved yet
        bool atCreate = false; // they include what the script did to the land itself: laid before it goes on (info().edited)
        bool fits(const Terrain& t) const { return t.samples() == samples && t.size() == size && t.corner() == corner; } // the same land, so the strokes lie where they lay
    };
    const Strokes* m_remaking = nullptr;
    std::optional<Strokes> m_waiting; // strokesOwner()
    std::string m_waitingOwner;
    bool m_editsLoaded = false; // terrain_editor.kkterrain went on this land (terrain.info().edited)
    float m_sinceEdit = 0.0f, m_dirtyFor = 0.0f;
    size_t m_chunksBuilt = 0;
    size_t m_freshAt = 0; // m_chunksBuilt when the terrain was made

    // terrain.stream: the tiles' meshes and collision, by tile (TerrainStream::Sink).
    class StreamSink;
    // One streamed tile: a mesh per chunk, its index counts and bounds, and its collision body.
    struct StreamedTile {
        std::vector<std::unique_ptr<DynamicMeshRenderer>> meshes;
        std::vector<size_t> indexCounts;
        std::vector<std::pair<glm::vec3, glm::vec3>> bounds;
        uint32_t body = 0xffffffffu;
    };
    // A tile's chunk mesh arrived from the stream: uploaded to that chunk's renderer.
    void streamMesh(StreamedTile& tile, size_t chunk, TerrainStream::ChunkMesh& mesh);
    std::unique_ptr<StreamSink> m_sink;
    std::unique_ptr<TerrainStream> m_stream;
    std::map<std::string, StreamedTile> m_tiles;
    std::string m_streamOwner;
    // Ends terrain.stream: every tile out, the stream gone.
    void stopStream();
};

} // namespace khy
