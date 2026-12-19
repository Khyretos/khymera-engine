#pragma once

#include "khy/BackgroundJobs.h"
#include "khy/Terrain.h"
#include "khy/WorldStream.h"

#include <glm/glm.hpp>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// Terrain that streams (ENG-F78, docs/TERRAIN.md "Streaming"): a world of
// terrain tiles far larger than one heightmap. The tiles near a focus load,
// the far ones go, and everything slow (making a tile's heights from noise or
// reading its .kkterrain file, and cutting its chunk meshes) happens on worker
// threads; the main thread only uploads what is ready and adds the collision.
// Each tile is cut into chunks drawn at distance LOD (as khy::TerrainChunks),
// and a chunk whose detail must change is re-cut on a worker too.
//
// Tiles from noise meet exactly: Terrain::generateTile reads one noise at
// world positions, so the shared edge row of two tiles is the same heights and
// the edges' normals look past the tile. Tile (x, z) covers world
// [x * tileSize, (x + 1) * tileSize] in x and the same in z.
//
// The GPU and physics side is a Sink (ScriptTerrain is the game's; tests use
// their own), so this class is plain logic and testable without either.
// Unit-tested in tests/test_terrain_stream.cpp.
struct TerrainStreamConfig {
    float tileSize = 256.0f;   // metres per side
    int samples = 129;         // heights per side (2^n + 1 keeps the chunk LOD steps whole)
    float baseHeight = 0.0f;   // world height of a tile's 0
    Terrain::Noise noise;      // what tiles are made of (when there is no file for one)
    // A tile's file: "{x}" and "{z}" are replaced by its indices ("terrain/tile_{x}_{z}.kkterrain"). Empty: noise
    // only. A tile with no file is made from the noise.
    std::filesystem::path files;
    int x0 = -64, z0 = -64, x1 = 63, z1 = 63; // the tiles that exist (inclusive)
    int cells = 32;            // a chunk is cells x cells samples
    float lodDistance = 0.0f;  // metres between LOD steps (0: from the spacing, as ScriptTerrain)
    StreamConfig stream{ 300.0f, 380.0f, 150.0f, 2, 1, 4, 60.0f, 5.0f, 3 };
    int threads = 2;           // worker threads (when no pool is given)
    // Deterministic hand-over (docs/DETERMINISM.md): a tile is added exactly `settleFrames` updates after it was
    // asked for, waiting for its worker if it must, and chunk re-cuts land the update after they start.
    bool deterministic = false;
    int settleFrames = 2;
    size_t rebuildsPerUpdate = 8; // chunk re-cuts started per update
};

// Terrain that loads and unloads tiles around the focus points, building a mesh for each.
class TerrainStream {
// The mesh of one terrain tile at one level of detail, with its world bounds.
public:
    struct ChunkMesh {
        int step = 0;
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // world bounds
    };
    // What the game does with tiles: called on the main thread inside update().
    class Sink {
    public:
        virtual ~Sink() = default;
        // A tile is in: its terrain (for collision and heights) and every chunk's first mesh (chunks[i] may be empty).
        virtual void tileIn(const std::string& tile, const Terrain& terrain, std::vector<ChunkMesh>& chunks) = 0;
        // A chunk of a loaded tile was re-cut for a new distance.
        virtual void chunkChanged(const std::string& tile, size_t chunk, ChunkMesh& mesh) = 0;
        // The tile goes: free its meshes and collision.
        virtual void tileOut(const std::string& tile) = 0;
    };

    // pool: the worker threads (null: its own, config.threads of them).
    TerrainStream(const TerrainStreamConfig& config, Sink* sink, BackgroundJobs* pool = nullptr);
    ~TerrainStream();
    TerrainStream(const TerrainStream&) = delete;
    TerrainStream& operator=(const TerrainStream&) = delete;

    // The settings.
    const TerrainStreamConfig& config() const { return m_config; }
    // The name of the tile at x, z.
    static std::string tileName(int x, int z);
    // A tile's file for this config ("" when files is empty).
    std::filesystem::path tileFile(int x, int z) const;

    // Sets (or adds) a focus point such as the player; tiles near it load.
    bool setFocus(const std::string& id, const glm::vec3& position) { return m_streamer.setFocus(id, position); }
    // Removes a focus point.
    bool removeFocus(const std::string& id) { return m_streamer.removeFocus(id); }
    // Streams tiles around the foci and re-cuts chunks for `camera`'s distance.
    void update(float dt, const glm::vec3& camera);
    // Every tile goes (tileOut for each); work in flight is dropped.
    void clear();

    // Height and normal of loaded ground at (x, z); false when no loaded tile covers it.
    bool heightAt(float x, float z, float& height) const;
    // The ground's normal at (x, z); false when no loaded tile covers it.
    bool normalAt(float x, float z, glm::vec3& normal) const;
    // The loaded tile covering (x, z), or nullptr.
    const Terrain* tileAt(float x, float z) const;

    // How many tiles are loaded.
    size_t tilesLoaded() const { return m_tiles.size(); }
    // How many tiles are loading.
    size_t tilesLoading() const { return m_loads.size(); }
    // How many mesh rebuilds are running.
    size_t rebuildsInFlight() const { return m_rebuilds.size(); }
    // The names of the loaded tiles.
    std::vector<std::string> loaded() const;
    // How much of the needed terrain is loaded, 0 to 1.
    float progress() const { return m_streamer.progress(); }
    // True when the terrain near the focus points is loaded.
    [[nodiscard]] bool ready() const { return m_streamer.ready(); }
    // Counts of loads, unloads and failures.
    const StreamStats& stats() const { return m_streamer.stats(); }
    uint64_t chunksCut() const { return m_chunksCut.load(); } // meshes made on workers so far
    std::vector<StreamEvent> takeEvents() { return m_streamer.takeEvents(); } // the stream's events since the last call (and forgets them)

    // Builds one tile as a worker does (tests, tools): from its file when there is one, else from the noise.
    static std::unique_ptr<Terrain> makeTile(const TerrainStreamConfig& config, int x, int z, std::string* error = nullptr);

private:
    class Backend;
    // A loaded tile: its indices, heights and chunks.
    struct Tile {
        int x = 0, z = 0;
        std::shared_ptr<Terrain> terrain; // shared with chunk re-cuts in flight
        std::unique_ptr<TerrainChunks> chunks;
    };
    // What a worker made for a tile: its heights and first chunk meshes (or why it failed).
    struct Prepared {
        std::shared_ptr<Terrain> terrain;
        std::vector<ChunkMesh> meshes;
        std::string error;
    };
    // A tile being made on a worker.
    struct Load {
        std::shared_ptr<BackgroundJobs::TypedTicket<std::shared_ptr<Prepared>>> job;
        uint64_t askedAt = 0;
        bool ready = false;   // handed to the streamer (poll said Ready)
        std::shared_ptr<Prepared> result;
    };
    // A chunk being re-cut on a worker at a new detail step.
    struct Rebuild {
        std::string tile;
        size_t chunk = 0;
        uint64_t startedAt = 0;
        std::shared_ptr<BackgroundJobs::TypedTicket<ChunkMesh>> job;
    };
    // Cuts one chunk's mesh at this detail step (with skirts) and its bounds; safe on a worker.
    static void cut(const Terrain& t, const TerrainChunks::Chunk& c, int cells, int step, ChunkMesh& out);
    // Metres between LOD steps: the config's, else 48 sample spacings (at least 30).
    float lodDistance() const;

    TerrainStreamConfig m_config;
    Sink* m_sink;
    std::unique_ptr<BackgroundJobs> m_ownPool;
    BackgroundJobs* m_pool;
    std::unique_ptr<Backend> m_backend;
    WorldStreamer m_streamer;
    std::map<std::string, Tile> m_tiles;
    std::map<std::string, Load> m_loads;
    std::vector<Rebuild> m_rebuilds;
    uint64_t m_frame = 0;
    glm::vec3 m_camera{ 0.0f }; // update()'s, for the first cut of tiles that begin loading
    std::atomic<uint64_t> m_chunksCut{ 0 };
};

} // namespace khy
