// Physics backends by name, and the RigidWorld that forwards to the one it was made with (khy/PhysicsBackend.h,
// docs/BACKENDS.md). The Jolt backend is in engine/src/backends/jolt/; a second one registers here the same way.
#include "khy/PhysicsBackend.h"

#include "khy/DevTools.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"

#if KHY_ENABLE_JOLT
#include "jolt/JoltWorld.h"
#endif

#include <utility>
#include <map>
#include <mutex>

#ifndef KHY_PHYSICS_DEFAULT
#define KHY_PHYSICS_DEFAULT "jolt" // CMake KHY_PHYSICS_BACKEND
#endif

namespace khy {

namespace {

struct Registry {
    std::mutex mutex;
    std::map<std::string, PhysicsFactory> factories;
    Registry() {
#if KHY_ENABLE_JOLT
        factories["jolt"] = [](const RigidWorld::Settings& s) { return makeJoltBackend(s); };
#endif
    }
};

Registry& registry() {
    static Registry r;
    return r;
}

} // namespace

bool registerPhysicsBackend(const std::string& name, PhysicsFactory factory) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return !name.empty() && factory && r.factories.emplace(name, std::move(factory)).second;
}

std::vector<std::string> physicsBackendNames() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    std::vector<std::string> out;
    out.reserve(r.factories.size());
    for (const auto& [name, f] : r.factories) out.push_back(name);
    return out;
}

std::string defaultPhysicsBackend() {
    if (const char* e = dev::env("KHY_PHYSICS"); e && *e) return e;
    return KHY_PHYSICS_DEFAULT;
}

std::unique_ptr<PhysicsBackend> makePhysicsBackend(const RigidWorld::Settings& settings, std::string* error) {
    const std::string want = settings.backend.empty() ? defaultPhysicsBackend() : settings.backend;
    PhysicsFactory factory;
    {
        Registry& r = registry();
        std::lock_guard<std::mutex> lock(r.mutex);
        if (const auto it = r.factories.find(want); it != r.factories.end()) factory = it->second;
    }
    if (!factory) {
        std::string known;
        for (const std::string& n : physicsBackendNames()) known += (known.empty() ? "" : ", ") + n;
        const std::string why = "physics backend '" + want + "' is not built into this program (it has: " + (known.empty() ? "none" : known) + ")";
        if (error) *error = why;
        log::get("Physics")->error("{}", why);
        return nullptr;
    }
    return factory(settings);
}

RigidWorld::RigidWorld() : RigidWorld(Settings{}) {}

RigidWorld::RigidWorld(const Settings& settings) : m(makePhysicsBackend(settings)) {
    if (m) log::get("Physics")->debug("physics backend: {}", m->backendName());
}

RigidWorld::~RigidWorld() {
    watch::remove(*this); // the editor's Cloth panel lists it no more
}

} // namespace khy
