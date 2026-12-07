#include "khy/EditorWatch.h"

#include <algorithm>
#include <atomic>
#include <mutex>

namespace khy::editor::watch {

namespace {

thread_local const char* t_owner = nullptr;
std::atomic<uint64_t> g_tick{ 0 };

struct Registry {
    std::mutex mutex;
    std::vector<Pool> pools;
    std::vector<Library> libraries;
    std::vector<Mesh> meshes;
    std::vector<Breakables> breakables;
    std::vector<Melt> melts;
    uint32_t nextPool = 1, nextLibrary = 1, nextMesh = 1, nextBreakables = 1, nextMelt = 1;
};

Registry& registry() {
    static Registry r; // never destroyed before the pools: function-local, made on first use
    return r;
}

std::string ownerNow() { return t_owner ? std::string(t_owner) : std::string(); }

} // namespace

OwnerScope::OwnerScope(const char* owner) : m_previous(t_owner) { t_owner = owner; }
OwnerScope::~OwnerScope() { t_owner = m_previous; }
const char* currentOwner() { return t_owner ? t_owner : ""; }

void addPool(const ParticleEffects* fx, const ParticleSim* sim) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.pools.push_back({ fx, sim, ownerNow(), r.nextPool++ });
}

void removePool(const ParticleEffects* fx) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.pools.erase(std::remove_if(r.pools.begin(), r.pools.end(), [fx](const Pool& p) { return p.fx == fx; }), r.pools.end());
}

void addLibrary(ParticleLibrary* library, const ParticleSim* sim) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.libraries.push_back({ library, sim, ownerNow(), r.nextLibrary++ });
}

void removeLibrary(const ParticleLibrary* library) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.libraries.erase(std::remove_if(r.libraries.begin(), r.libraries.end(), [library](const Library& l) { return l.library == library; }),
                      r.libraries.end());
}

void setOwner(const void* poolOrLibrary, const std::string& owner) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (Pool& p : r.pools)
        if (static_cast<const void*>(p.fx) == poolOrLibrary) p.owner = owner;
    for (Library& l : r.libraries)
        if (static_cast<const void*>(l.library) == poolOrLibrary) l.owner = owner;
    for (Breakables& b : r.breakables)
        if (static_cast<const void*>(b.set) == poolOrLibrary) b.owner = owner;
}

void addBreakables(const ScriptBreakables* set) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.breakables.push_back({ set, ownerNow(), r.nextBreakables++ });
}

void removeBreakables(const ScriptBreakables* set) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.breakables.erase(std::remove_if(r.breakables.begin(), r.breakables.end(), [set](const Breakables& b) { return b.set == set; }), r.breakables.end());
}

void addMelt(const MeltVolume* volume, const std::string& name) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (Melt& m : r.melts)
        if (m.volume == volume) {
            m.name = name;
            return;
        }
    r.melts.push_back({ volume, ownerNow(), name, r.nextMelt++ });
}

void removeMelt(const MeltVolume* volume) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.melts.erase(std::remove_if(r.melts.begin(), r.melts.end(), [volume](const Melt& m) { return m.volume == volume; }), r.melts.end());
}

std::vector<Breakables> breakables() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.breakables;
}

std::vector<Melt> melts() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.melts;
}

std::vector<Pool> pools() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.pools;
}

std::vector<Library> libraries() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.libraries;
}

ParticleLibrary* library(uint32_t slot) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (const Library& l : r.libraries)
        if (l.slot == slot) return l.library;
    return nullptr;
}

void addMesh(const DynamicMeshRenderer* mesh) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.meshes.push_back({ mesh, nullptr, nullptr, ownerNow(), {}, r.nextMesh++ });
}

void addSpheres(const SphereImpostorRenderer* spheres) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.meshes.push_back({ nullptr, spheres, nullptr, ownerNow(), {}, r.nextMesh++ });
}

void addLiquid(FluidSurfaceRenderer* liquid) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.meshes.push_back({ nullptr, nullptr, liquid, ownerNow(), {}, r.nextMesh++ });
}

void removeMesh(const void* thing) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.meshes.erase(std::remove_if(r.meshes.begin(), r.meshes.end(),
                                  [thing](const Mesh& m) { return address(m) == thing; }),
                   r.meshes.end());
}

void name(const void* thing, const std::string& name) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (Mesh& m : r.meshes)
        if (address(m) == thing) m.name = name;
}

void adoptOwner(const void* thing) {
    if (!t_owner || !*t_owner) return;
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    for (Mesh& m : r.meshes)
        if (address(m) == thing && m.owner.empty()) m.owner = t_owner;
}

std::vector<Mesh> meshes() {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    return r.meshes;
}

void meshesInto(std::vector<Mesh>& out) {
    Registry& r = registry();
    std::lock_guard<std::mutex> lock(r.mutex);
    out = r.meshes; // copy-assignment: rows already there are assigned over, keeping their strings' room
}

void tick() { g_tick.fetch_add(1, std::memory_order_relaxed); }
uint64_t frameTick() { return g_tick.load(std::memory_order_relaxed); }

const Pool* findPool(const std::vector<Pool>& pools, const ParticleSim* sim) {
    for (const Pool& p : pools)
        if (p.sim == sim) return &p;
    return nullptr;
}

} // namespace khy::editor::watch
