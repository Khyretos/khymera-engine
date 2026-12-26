# khy/ScriptWorld.h

ScriptWorld: the world.* Lua API over khy::WorldStreamer (docs/SCENES.md "Streaming").

- `class ScriptWorld`: A streamed world a script describes: the cells, and two functions that load and unload one (spawn its bodies, models and scenes, take them away). `load(cell)` answers true (or nothing) when the cell is in, "pending" when it will be (then world.done(name)), or false and a reason. The camera can be the focus (followCamera) or the script sets foci by hand.
- `void bind(ScriptVM& vm)`: Adds the world.* functions to a script.
- `void update(float dt, ScriptVM& vm, const glm::vec3& cameraPosition, const glm::vec3& cameraForward = glm::vec3(0.0f))`: Advances the streamer and runs the hooks (CellLoaded, CellUnloaded, CellFailed).
- `void release(const std::string& source)`: The script that set the world up is gone: it is forgotten (without calling its functions).
- `struct CellItem`: One thing a cell holds, for HLOD baking (world.contents): an asset name or path and where it stands.
- `const std::vector<CellItem>* contents(const std::string& cell) const`: What a cell holds, as the script said (`world.contents(cell, {{asset = "SM_Wall", pos = Vec(1, 0, 2), yaw = 90, scale = 1}, ...})`); null when it said nothing.
- `void setContents(const std::string& cell, std::vector<CellItem> items)`: Sets what a cell holds.
- `struct HlodSwap`: A far stand-in for some cells (world.hlod, khy/Hlod.h): drawn while those cells are not all loaded and a focus is within `distance` of them.
- `void setHlodHooks(std::function<uint32_t(const std::string&)> spawn, std::function<void(uint32_t)> remove)`: How the swap puts the stand-in in the world and takes it out (the script module gives them: spawn returns 0 when the file is not there).
- `const std::vector<HlodSwap>& hlods() const`: The stand-ins the script described.
- `WorldStreamer& streamer()`: The streamer.
- `uint64_t made() const`: Goes up each time a script makes the world (world.stream), a saved Lua file included: the streamer is a new one then, and the editor puts its pins, layers and forced cells on it again (R51).
- `bool active() const`: True when scripts are using it.
