# khy/ScriptParts.h

ScriptParts: the thing.* Lua API over khy::parts::Store (docs/PARTS.md) and the real objects the parts make: a zone part is a trigger area, a light part a point light, a model part a model, all at the thing's transform part. The owner (the script runtime) supplies how to make lights and models; zones are made here.

- `class ScriptParts`: The thing.* Lua functions and the real objects (lights, zones, models, bodies) parts make.
- `parts::Store& store()`: The things and their parts.
- `const parts::Store& store() const`: The things and their parts, read only.
- `struct World`: What the real world offers. Every one may be left empty (no models in a headless test).
- `std::function<int(const ScriptLights::Desc&)> addLight`: -> a slot, or -1
- `std::function<void(int slot, const ScriptLights::Desc&)> setLight`: 
- `std::function<void(int slot)> removeLight`: 
- `std::function<uint32_t(const std::string& asset, const glm::mat4&)> spawnModel`: -> an instance, or 0
- `std::function<void(uint32_t, const glm::mat4&, bool visible, const glm::vec3& tint)> updateModel`: 
- `std::function<void(uint32_t)> removeModel`: 
- `struct Body`: The body part: a physics body at the transform part. `shape` is box, sphere or capsule.
- `std::function<uint32_t(const Body&)> addBody`: -> a body id, or 0
- `std::function<void(uint32_t, const Body&)> moveBody`: the thing moved (the body keeps its speed)
- `std::function<void(uint32_t)> removeBody`: 
- `void attach(World world)`: Hands it the calls that make, move and remove bodies in the physics world.
- `void bind(ScriptVM& vm)`: Adds the thing.* functions to a script.
- `[[nodiscard]] bool load(const std::string& file, std::string* error = nullptr)`: The project's things (things.json): loaded now, the real objects made from them.
- `[[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const`: Writes the things to `file` (through a .tmp file); false (and `error`) when it can't.
- `[[nodiscard]] bool reloadFile(const std::string& file, std::string* error = nullptr)`: The file changed on disk: the things the file and the editor made are replaced by what it holds now; things scripts made stay. False (and `error`) when the file is not valid; nothing changes then.
- `void release(const std::string& source)`: Things a script made go when it unloads.
- `int zoneOf(parts::ThingId id) const`: The real thing a part made (for the editor): zone id, light slot, model instance; 0 / -1 / 0 when none.
- `uint32_t bodyOf(parts::ThingId id) const`: The physics body the body part made (0 when none).
- `uint64_t changes() const`: Counts every change to any thing (a module that mirrors things, like the wire list, only looks again when it moved).
