# khy/SceneFile.h

A level made of pack assets, as JSON (assets/scenes/*.scene.json): what to put where, and how it collides. It names assets, never ships them: the Synty packs stay in the git-ignored assets/synty/, found by name through AssetCatalog, so anyone with the same packs gets the same scene. `assetsUsed()` lists them for reproducing a scene.

- `struct SceneObject`: save()/toJson() write the same format back (defaults left out), so a scene round-trips: load -> edit -> save -> load gives the same scene.
- `enum class Collision : uint8_t`: Its static collision: the model's own triangles, its bounds as a box, or none.
- `std::string lookJson() const`: Its colours and paint as one JSON text ({"colors": ..., "paint": ...}, what the .kkb keeps); "" when it has neither.
- `bool lookFromJson(const std::string& text, std::string* why = nullptr)`: Reads lookJson()'s text back; false with `why` when it is not that shape.
- `glm::mat4 turn() const`: How it is turned: yaw, then pitch, then roll (no move, no scale).
- `struct SceneLight`: A light in a scene: where and what colour.
- `struct SceneFile`: A scene file: its packs, spawn, placements and lights.
- `struct LoadInfo`: Baked scenes (docs/BAKING_DATA.md): when <name>.scene.kkb sits next to the text file and was baked from exactly that text, load() reads the .kkb instead (no JSON or YAML parsing, 50-100x faster on big levels). An edited text file makes the .kkb stale, and then the text is read as before: an author's change is never ignored. A .kkb with no text file beside it (a shipped game) is read on its own.
- `static SceneFile load(const std::string& path, LoadInfo* info = nullptr)`: Reads a scene from a file.
- `static SceneFile parse(const std::string& json, const std::string& sourceName = "")`: Reads a scene from JSON text.
- `std::string toJson() const`: The scene as khy.scene v1 JSON text. save() throws std::runtime_error naming the file if it can't be written; it writes to a temporary file first and renames, so a crash mid-save never leaves half a level.
- `void save(const std::string& path) const`: Writes toJson() to `path` (see above).
- `std::string bake(uint64_t sourceHash = 0) const`: The scene as .kkb bytes (FlatBuffers, engine/schemas/scene.fbs), stamped with the hash of the text it came from (khy/Hash.h).
- `[[nodiscard]] static bool fromBaked(const void* data, size_t size, SceneFile& out, std::string* error = nullptr, uint64_t* sourceHash = nullptr)`: Reads .kkb bytes, verified first (a .kkb may come from a stranger's mod): false with `error` for a damaged, foreign or older-format file.
- `static std::string bakedPath(const std::string& sceneFile)`: Where a scene file's baked twin lives: "forest.scene.json" (or .yml, .yaml) -> "forest.scene.kkb".
- `static glm::mat4 placement(const SceneObject& o, const glm::vec3& boundsMin, const glm::vec3& boundsMax, glm::ivec2 cell = {0, 0})`: Model transform of one instance (grid cell `cell`), given the asset's bounds in model space.
- `std::map<std::string, int> assetsUsed() const`: How many times each asset is placed (grids counted), by name.
- `size_t instanceCount() const`: every copy it places, grid cells counted
- `bool ensureIds()`: Gives every object without a UUID (or sharing one) a new one (task 234); true when it changed any. Save the file after.
- `const SceneObject* findObject(const std::string& id) const`: The object with this UUID, or null.
