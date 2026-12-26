#pragma once
// ScriptWorld: the world.* Lua API over khy::WorldStreamer (docs/SCENES.md "Streaming").
#include "khy/WorldStream.h"

#include <glm/glm.hpp>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace khy {

class ScriptVM;

// A streamed world a script describes: the cells, and two functions that load
// and unload one (spawn its bodies, models and scenes, take them away).
// `load(cell)` answers true (or nothing) when the cell is in, "pending" when it
// will be (then world.done(name)), or false and a reason. The camera can be
// the focus (followCamera) or the script sets foci by hand.
class ScriptWorld {
public:
    ScriptWorld();
    ~ScriptWorld();
    // Adds the world.* functions to a script.
    void bind(ScriptVM& vm);
    // Advances the streamer and runs the hooks (CellLoaded, CellUnloaded, CellFailed).
    void update(float dt, ScriptVM& vm, const glm::vec3& cameraPosition, const glm::vec3& cameraForward = glm::vec3(0.0f));
    // The script that set the world up is gone: it is forgotten (without calling its functions).
    void release(const std::string& source);

    // One thing a cell holds, for HLOD baking (world.contents): an asset name or path and where it stands.
    struct CellItem {
        std::string asset;
        glm::vec3 position{0.0f};
        float yaw = 0.0f;                // degrees around +Y
        glm::vec3 scale{1.0f};
    };
    // What a cell holds, as the script said (`world.contents(cell, {{asset = "SM_Wall", pos = Vec(1, 0, 2), yaw = 90, scale = 1}, ...})`); null when it said nothing.
    const std::vector<CellItem>* contents(const std::string& cell) const;
    // Sets what a cell holds.
    void setContents(const std::string& cell, std::vector<CellItem> items);
    // A far stand-in for some cells (world.hlod, khy/Hlod.h): drawn while those cells are not all loaded and a focus is within `distance` of them.
    struct HlodSwap {
        std::string name, model;      // model: what the game's loadAsset finds (an OBJ the editor's World panel baked)
        std::vector<std::string> cells;
        float distance = 400.0f;      // metres from the nearest focus to the cells' outer box
        glm::vec2 lo{0.0f}, hi{0.0f}; // the cells' box on the ground
        uint32_t instance = 0;        // the drawn model, 0 when not shown
        bool failed = false;          // the model could not be loaded (said once)
    };
    // How the swap puts the stand-in in the world and takes it out (the script module gives them: spawn returns 0 when the file is not there).
    void setHlodHooks(std::function<uint32_t(const std::string&)> spawn, std::function<void(uint32_t)> remove);
    // The stand-ins the script described.
    const std::vector<HlodSwap>& hlods() const { return m_hlods; }
    // The streamer.
    WorldStreamer& streamer() { return m_streamer; }
    // Goes up each time a script makes the world (world.stream), a saved Lua file included: the streamer is a new one then,
    // and the editor puts its pins, layers and forced cells on it again (R51).
    uint64_t made() const { return m_made; }
    // True when scripts are using it.
    bool active() const { return m_active; }

private:
    class Backend;
    std::function<uint32_t(const std::string&)> m_spawnHlod;
    std::function<void(uint32_t)> m_removeHlod;
    std::vector<HlodSwap> m_hlods;
    void dropHlods(); // takes every stand-in out of the world and forgets them
    WorldStreamer m_streamer;
    std::map<std::string, std::vector<CellItem>> m_contents;
    std::unique_ptr<Backend> m_backend;
    std::string m_owner;
    uint64_t m_made = 0;
    bool m_active = false, m_followCamera = false;
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
