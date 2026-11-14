#pragma once

// What the live editor can see that no module lists for it (task 158,
// docs/EDITOR.md "Effects, sounds, scripts and events"): every particle
// pool (kke::ParticleEffects) and every effect library (kke::ParticleLibrary)
// alive right now, wherever a demo, a game or the scripts made them, and
// which module made each. They add themselves when made and take themselves
// off when destroyed, so a demo's C++ needs no editor code for its effects
// to show in the scene tree.
//
// Who made one: Application runs every module call inside an OwnerScope
// (the module's name), so a pool made in a module's init() or update() is
// labelled with that module. Developer builds only (kke::dev::kEnabled):
// in a shipping build every call here is compiled out by the callers.

#include <cstdint>
#include <string>
#include <vector>

namespace kke {
class ParticleEffects;
class ParticleLibrary;
class ParticleSim;
} // namespace kke

namespace kke::editor::watch {

// The module whose code runs now on this thread ("" outside any): set by
// Application around each module call. Cheap (a pointer swap).
class OwnerScope {
public:
    explicit OwnerScope(const char* owner);
    ~OwnerScope();
    OwnerScope(const OwnerScope&) = delete;
    OwnerScope& operator=(const OwnerScope&) = delete;

private:
    const char* m_previous;
};
const char* currentOwner();

struct Pool {
    const ParticleEffects* fx = nullptr;
    const ParticleSim* sim = nullptr;
    std::string owner; // the module that made it ("" when made outside a module call)
    uint32_t slot = 0; // stable for its life: 1, 2, 3... in the order they were made
};
struct Library {
    ParticleLibrary* library = nullptr;
    const ParticleSim* sim = nullptr; // the pool it plays into
    std::string owner;
    uint32_t slot = 0;
};

void addPool(const ParticleEffects* fx, const ParticleSim* sim);
void removePool(const ParticleEffects* fx);
void addLibrary(ParticleLibrary* library, const ParticleSim* sim);
void removeLibrary(const ParticleLibrary* library);
// Renames what a pool or library is listed under (ScriptModule calls its own "Scripts").
void setOwner(const void* poolOrLibrary, const std::string& owner);

// Copies, for the editor's main-thread reads.
std::vector<Pool> pools();
std::vector<Library> libraries();
// The library in `slot`, or null when it is gone.
ParticleLibrary* library(uint32_t slot);
const Pool* findPool(const std::vector<Pool>& pools, const ParticleSim* sim);

} // namespace kke::editor::watch
