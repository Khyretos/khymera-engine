# khy/TerrainStream.h

Terrain that streams (ENG-F78, docs/TERRAIN.md "Streaming"): a world of terrain tiles far larger than one heightmap. The tiles near a focus load, the far ones go, and everything slow (making a tile's heights from noise or reading its .kkterrain file, and cutting its chunk meshes) happens on worker threads; the main thread only uploads what is ready and adds the collision. Each tile is cut into chunks drawn at distance LOD (as khy::TerrainChunks), and a chunk whose detail must change is re-cut on a worker too.

- `struct TerrainStreamConfig`: The GPU and physics side is a Sink (ScriptTerrain is the game's; tests use their own), so this class is plain logic and testable without either. Unit-tested in tests/test_terrain_stream.cpp.
- `class TerrainStream`: Terrain that loads and unloads tiles around the focus points, building a mesh for each.
- `struct ChunkMesh`: The mesh of one terrain tile at one level of detail, with its world bounds.
- `class Sink`: What the game does with tiles: called on the main thread inside update().
- `virtual void tileIn(const std::string& tile, const Terrain& terrain, std::vector<ChunkMesh>& chunks) = 0`: A tile is in: its terrain (for collision and heights) and every chunk's first mesh (chunks[i] may be empty).
- `virtual void chunkChanged(const std::string& tile, size_t chunk, ChunkMesh& mesh) = 0`: A chunk of a loaded tile was re-cut for a new distance.
- `virtual void tileOut(const std::string& tile) = 0`: The tile goes: free its meshes and collision.
- `const TerrainStreamConfig& config() const`: The settings.
- `static std::string tileName(int x, int z)`: The name of the tile at x, z.
- `std::filesystem::path tileFile(int x, int z) const`: A tile's file for this config ("" when files is empty).
- `bool setFocus(const std::string& id, const glm::vec3& position)`: Sets (or adds) a focus point such as the player; tiles near it load.
- `bool removeFocus(const std::string& id)`: Removes a focus point.
- `void update(float dt, const glm::vec3& camera)`: Streams tiles around the foci and re-cuts chunks for `camera`'s distance.
- `void clear()`: Every tile goes (tileOut for each); work in flight is dropped.
- `bool heightAt(float x, float z, float& height) const`: Height and normal of loaded ground at (x, z); false when no loaded tile covers it.
- `bool normalAt(float x, float z, glm::vec3& normal) const`: The ground's normal at (x, z); false when no loaded tile covers it.
- `const Terrain* tileAt(float x, float z) const`: The loaded tile covering (x, z), or nullptr.
- `size_t tilesLoaded() const`: How many tiles are loaded.
- `size_t tilesLoading() const`: How many tiles are loading.
- `size_t rebuildsInFlight() const`: How many mesh rebuilds are running.
- `std::vector<std::string> loaded() const`: The names of the loaded tiles.
- `float progress() const`: How much of the needed terrain is loaded, 0 to 1.
- `[[nodiscard]] bool ready() const`: True when the terrain near the focus points is loaded.
- `const StreamStats& stats() const`: Counts of loads, unloads and failures.
- `uint64_t chunksCut() const`: meshes made on workers so far
- `std::vector<StreamEvent> takeEvents()`: the stream's events since the last call (and forgets them)
- `static std::unique_ptr<Terrain> makeTile(const TerrainStreamConfig& config, int x, int z, std::string* error = nullptr)`: Builds one tile as a worker does (tests, tools): from its file when there is one, else from the noise.
