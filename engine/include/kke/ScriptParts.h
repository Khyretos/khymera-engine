#pragma once
// ScriptParts: the thing.* Lua API over kke::parts::Store (docs/PARTS.md) and the real objects the parts make: a zone
// part is a trigger area, a light part a point light, a model part a model, all at the thing's transform part.
// The owner (the script runtime) supplies how to make lights and models; zones are made here.
#include "kke/Parts.h"
#include "kke/ScriptLights.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>

struct lua_State;

namespace kke {

class ScriptVM;
class ScriptZones;

class ScriptParts {
public:
    ScriptParts();
    parts::Store& store() { return m_store; }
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
    };
    void attach(World world) { m_world = std::move(world); }
    // Adds the thing.* functions to a script.
    void bind(ScriptVM& vm);
    // The project's things (things.json): loaded now, the real objects made from them.
    bool load(const std::string& file, std::string* error = nullptr);
    bool save(const std::string& file, std::string* error = nullptr) const { return m_store.save(file, error); }
    // Things a script made go when it unloads.
    void release(const std::string& source);
    // The real thing a part made (for the editor): zone id, light slot, model instance; 0 / -1 / 0 when none.
    int zoneOf(parts::ThingId id) const;

private:
    struct Real {
        int zone = 0;
        int light = -1;
        uint32_t model = 0;
        std::string asset;
    };
    void apply(parts::ThingId id);
    void dropReal(parts::ThingId id);
    parts::Store m_store;
    World m_world;
    std::map<parts::ThingId, Real> m_real;
    std::map<parts::ThingId, std::string> m_source; // the script that made a thing ("" for the editor's and the file's)
    ScriptVM* m_vm = nullptr;
};

} // namespace kke
