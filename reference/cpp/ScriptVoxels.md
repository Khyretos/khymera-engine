# khy/ScriptVoxels.h

Credit: see khy/Isosurface.h. ScriptVoxels: voxel worlds for Lua scripts, voxel.* (docs/VOXELS.md, task 164).

- `class ScriptVoxels`: Voxel worlds for Lua scripts: it makes, meshes, draws and changes them.
- `void bind(ScriptVM& vm)`: Adds the voxel.* functions to a script.
- `void update(float dt)`: Takes finished jobs, uploads chunks within the budget, applies edits that waited.
- `void render(const RenderContext& ctx)`: Draws the visible worlds' chunks in the view (layered chunks through the terrain's layers when it can).
- `void renderShadow(const ShadowRenderContext& ctx)`: Draws their chunks into the shadow map.
- `void release(const std::string& source)`: Drops the worlds `source` made.
- `void clear()`: Drops every world.
- `void finish()`: Waits for every job (tests and headless runs): the worlds are ready after it.
- `void setCamera(const glm::vec3& eye)`: Where the camera is, for the far ground levels: render() sets it each frame; tests and headless runs call this.
- `void setGround(Ground ground)`: Sets what the ground under the voxels is.
- `struct TerrainHoles`: holes = true (voxel.create): the terrain is cut away where the world owns the ground (inside its edge) and put back when the world goes, one owner per spot (ownedGround). `cut(lo, hi, radius, taken)` cuts a circle round the middle of [lo, hi] (radius > 0) or the box, adds the samples it took to `taken` and returns which terrain it cut (0: none); `fill(terrain, samples)` puts them back if that terrain is still there.
- `std::function<uint64_t(const glm::vec2& lo, const glm::vec2& hi, float radius, std::vector<uint32_t>& taken)> cut`: 
- `std::function<void(uint64_t terrain, const std::vector<uint32_t>& samples)> fill`: 
- `void setTerrainHoles(TerrainHoles holes)`: Sets how the terrain is cut under a world with holes = true.
- `struct TerrainLayers`: The shared material table (ground = "terrain"): a material with `layer`, a terrain layer's name, is drawn like that layer of the terrain round it, with the same textures, tint and scale, triplanar (TerrainLook::drawVoxels), so the voxel ground and the terrain meet without a seam. `index(name)` gives the layer (-1: none); `draw` draws one chunk with the terrain's look and returns false when it can't now (the chunk then shows its colours).
- `std::function<int(const std::string& name)> index`: 
- `std::function<bool(const RenderContext& ctx, DynamicMeshRenderer& mesh)> draw`: 
- `void setTerrainLayers(TerrainLayers layers)`: Sets how materials borrow the terrain's layers.
- `static glm::vec2 layerUv(int layer)`: The uv a vertex showing terrain layer `layer` (0..3) carries: a corner of the unit square, so the weights blend bilinearly across a triangle between two materials (voxel_ground.frag reads them back).
- `struct Settings`: The settings: chunk uploads per frame, colour wobble and so on.
- `struct Stats`: Timing of filling, meshing and uploading.
- `struct MeshResult`: The mesh a worker made and how long it took.
- `struct Chunk`: One chunk: its mesh, its body and its size.
- `enum class State : uint8_t`: How a world is doing: filling, meshing or ready.
- `struct World`: One voxel world: its recipe, field and chunks.
- `const std::vector<std::unique_ptr<World>>& worlds() const`: All the worlds.
- `World* find(int id)`: A world by id, or null.
- `void regenerate(World& w, const voxel::Recipe& recipe, bool keepEdits = true)`: Editor and Lua: the same world made again from `recipe` (another cell size, seed or cave amount); its edits so far are replayed on top.
- `void remesh(World& w, const voxel::MeshOptions& options)`: Every chunk meshed again with these options (the mesher, the dual contouring bias).
- `void cutTerrain(World& w, bool cut)`: Editor and Lua: the terrain cut away over the world (or put back): now when it is ready, else once it is, and again after each regenerate.
- `static void ownedGround(const World& w, glm::vec2& lo, glm::vec2& hi, float& radius)`: Where the world owns the ground (holes): the box half its edge fade inside its sides (radius 0), or the circle half the edge fade inside its round zone.
- `bool edit(World& w, const voxel::Edit& e, std::string* why = nullptr)`: An edit as voxel.dig does it: applied now when the world is ready, else when it is.
- `static std::string toLua(const World& w)`: The Lua table that makes this world (the editor's Copy as Lua).
