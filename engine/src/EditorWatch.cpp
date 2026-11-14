#include "kke/EditorWatch.h"

#include <algorithm>
#include <mutex>

namespace kke::editor::watch {

namespace {

thread_local const char* t_owner = nullptr;

struct Registry {
    std::mutex mutex;
    std::vector<Pool> pools;
    std::vector<Library> libraries;
    uint32_t nextPool = 1, nextLibrary = 1;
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

const Pool* findPool(const std::vector<Pool>& pools, const ParticleSim* sim) {
    for (const Pool& p : pools)
        if (p.sim == sim) return &p;
    return nullptr;
}

} // namespace kke::editor::watch
