#pragma once
// ScriptParts: the thing.* Lua API over khy::parts::Store (docs/PARTS.md) and the real objects the parts make: a zone
// part is a trigger area, a light part a point light, a model part a model, all at the thing's transform part.
// The owner (the script runtime) supplies how to make lights and models; zones are made here.
#include "khy/Parts.h"
#include "khy/ScriptLights.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>

struct lua_State;

namespace khy {

class ScriptVM;
class ScriptZones;

// The thing.* Lua functions and the real objects (lights, zones, models, bodies) parts make.
class ScriptParts {
public:
    ScriptParts();
    // The things and their parts.
    parts::Store& store() { return m_store; }
    // The things and their parts, read only.
    const parts::Store& store() const { return m_store; }

    // What the real world offers. Every one may be left empty (no models in a headless test).
    struct World {
        ScriptZones* zones = nullptr;
        std::function<int(const ScriptLights::Desc&)> addLight;                  // -> a slot, or -1
        std::function<void(int slot, const ScriptLights::Desc&)> setLight;
        std::function<void(int slot)> removeLight;
        std::function<uint32_t(const std::string& asset, const glm::mat4&)> spawnModel; // -> an instance, or 0
        std::function<void(uint32_t, const glm::mat4&, bool visible, const glm::vec3& tint)> updateModel;
        std::function<void(uint32_t)> removeModel;
        // The body part: a physics body at the transform part. `shape` is box, sphere or capsule.
        struct Body {
            std::string shape = "box";
            glm::vec3 size{1.0f};
            float mass = 1.0f;
            bool isStatic = false;
            glm::vec3 pos{0.0f};
            float yawDegrees = 0.0f;
        };
        std::function<uint32_t(const Body&)> addBody;                  // -> a body id, or 0
        std::function<void(uint32_t, const Body&)> moveBody;           // the thing moved (the body keeps its speed)
        std::function<void(uint32_t)> removeBody;
    };
    // Hands it the calls that make, move and remove bodies in the physics world.
    void attach(World world) { m_world = std::move(world); }
    // Adds the thing.* functions to a script.
    void bind(ScriptVM& vm);
    // The project's things (things.json): loaded now, the real objects made from them.
    [[nodiscard]] bool load(const std::string& file, std::string* error = nullptr);
    // Writes the things to `file` (through a .tmp file); false (and `error`) when it can't.
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const { return m_store.save(file, error); }
    // The file changed on disk: the things the file and the editor made are replaced by what it holds now; things scripts made stay.
    // False (and `error`) when the file is not valid; nothing changes then.
    [[nodiscard]] bool reloadFile(const std::string& file, std::string* error = nullptr);
    // Things a script made go when it unloads.
    void release(const std::string& source);
    // The real thing a part made (for the editor): zone id, light slot, model instance; 0 / -1 / 0 when none.
    int zoneOf(parts::ThingId id) const;
    // The physics body the body part made (0 when none).
    uint32_t bodyOf(parts::ThingId id) const;
    // Counts every change to any thing (a module that mirrors things, like the wire list, only looks again when it moved).
    uint64_t changes() const { return m_changes; }

private:
    // What a thing's parts made in the world: zone, light, model, physics body.
    struct Real {
        int zone = 0;
        int light = -1;
        uint32_t model = 0;
        std::string asset;
        uint32_t body = 0;
        World::Body bodyDesc;
    };
    // Makes, moves or takes away the thing's real zone, light, model and body so they match its parts.
    void apply(parts::ThingId id);
    // Takes away everything the thing made in the world.
    void dropReal(parts::ThingId id);
    parts::Store m_store;
    World m_world;
    uint64_t m_changes = 0;
    std::map<parts::ThingId, Real> m_real;
    std::map<parts::ThingId, std::string> m_source; // the script that made a thing ("" for the editor's and the file's)
    ScriptVM* m_vm = nullptr;
};

} // namespace khy
