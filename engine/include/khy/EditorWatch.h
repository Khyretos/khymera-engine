#pragma once

// What the live editor can see that no module lists for it (task 158,
// docs/EDITOR.md "Effects, sounds, scripts and events"): every particle
// pool (khy::ParticleEffects) and every effect library (khy::ParticleLibrary)
// alive right now, wherever a demo, a game or the scripts made them, and
// which module made each. They add themselves when made and take themselves
// off when destroyed, so a demo's C++ needs no editor code for its effects
// to show in the scene tree.
//
// Who made one: Application runs every module call inside an OwnerScope
// (the module's name), so a pool made in a module's init() or update() is
// labelled with that module. Developer builds only (khy::dev::kEnabled):
// in a shipping build every call here is compiled out by the callers.

#include <cstdint>
#include <string>
#include <vector>

namespace khy {
class DynamicMeshRenderer;
class MeltVolume;
class ScriptBreakables;
class FluidSurfaceRenderer;
class ParticleEffects;
class ParticleLibrary;
class ParticleSim;
class SphereImpostorRenderer;
} // namespace khy

namespace khy::editor::watch {

// The module whose code runs now on this thread ("" outside any): set by
// Application around each module call. Cheap (a pointer swap).
class OwnerScope {
public:
    explicit OwnerScope(const char* owner); // `owner` runs now (until this scope ends)
    ~OwnerScope();                          // the one before it runs again
    OwnerScope(const OwnerScope&) = delete;
    OwnerScope& operator=(const OwnerScope&) = delete;

private:
    const char* m_previous;
};
// The module whose call is running now, to say who made something.
const char* currentOwner();

// A particle pool the editor can show: the effects, the simulation, who made it.
struct Pool {
    const ParticleEffects* fx = nullptr;
    const ParticleSim* sim = nullptr;
    std::string owner; // the module that made it ("" when made outside a module call)
    uint32_t slot = 0; // stable for its life: 1, 2, 3... in the order they were made
};
// A particle library the editor can show.
struct Library {
    ParticleLibrary* library = nullptr;
    const ParticleSim* sim = nullptr; // the pool it plays into
    std::string owner;
    uint32_t slot = 0;
};

// Tells the editor a particle pool exists.
void addPool(const ParticleEffects* fx, const ParticleSim* sim);
// Tells the editor a particle pool is gone.
void removePool(const ParticleEffects* fx);
// Tells the editor a particle library exists.
void addLibrary(ParticleLibrary* library, const ParticleSim* sim);
// Tells the editor a particle library is gone.
void removeLibrary(const ParticleLibrary* library);
// Renames what a pool, library or set of breakables is listed under (ScriptModule calls its own "Scripts").
void setOwner(const void* poolOrLibrary, const std::string& owner);

// Copies, for the editor's main-thread reads.
std::vector<Pool> pools();
std::vector<Library> libraries(); // (copies, as pools())
// The library in `slot`, or null when it is gone.
ParticleLibrary* library(uint32_t slot);
// The pool in `pools` that plays into `sim`, or null.
const Pool* findPool(const std::vector<Pool>& pools, const ParticleSim* sim);

// Meshes a module builds and draws itself (cloth, water, melting blocks,
// terrain chunks: khy::DynamicMeshRenderer), sphere batches
// (khy::SphereImpostorRenderer) and liquids drawn from particles
// (khy::FluidSurfaceRenderer). They add themselves; the module that first
// draws one is its owner when none made it. A demo can give one a name the
// editor shows ("Flag", "Pool water") with name(); it is optional.
struct Mesh {
    const DynamicMeshRenderer* mesh = nullptr;      // one of the two
    const SphereImpostorRenderer* spheres = nullptr;
    FluidSurfaceRenderer* liquid = nullptr; // water, lava, molten metal (its settings are edited live)
    std::string owner;
    std::string name; // "" = not named
    uint32_t slot = 0;
};
// Copies the meshes into `out`, reusing its rows and their strings (the editor reads them every frame).
void meshesInto(std::vector<Mesh>& out);
// Tells the editor a mesh renderer exists.
void addMesh(const DynamicMeshRenderer* mesh);
// Tells the editor a sphere renderer exists.
void addSpheres(const SphereImpostorRenderer* spheres);
// Tells the editor a liquid renderer exists.
void addLiquid(FluidSurfaceRenderer* liquid);
// Tells the editor a mesh or sphere renderer is gone.
void removeMesh(const void* meshOrSpheres);
// Gives a mesh or sphere renderer a name in the editor.
void name(const void* meshOrSpheres, const std::string& name);
// The owner, if it has none yet: the module running now (called at a draw).
void adoptOwner(const void* meshOrSpheres);
// A copy of the meshes (meshesInto reuses rows instead).
std::vector<Mesh> meshes();

// Its address, whichever kind it is.
inline const void* address(const Mesh& m) {
    return m.mesh ? static_cast<const void*>(m.mesh) : m.spheres ? static_cast<const void*>(m.spheres) : static_cast<const void*>(m.liquid);
}

// Things that break or melt that are not FEMFX objects (those the editor
// reads from PhysicsModule): every khy::ScriptBreakables (Jolt pieces:
// breakable.* without FEMFX, the destruction demo's walls and streets)
// adds itself; a melting block (khy::MeltVolume) is added by the module
// that owns it, with a name. Listed under "Soft and breakable" (158-4: the
// group was empty in the destruction and melt demos, which use these).
struct Breakables {
    const ScriptBreakables* set = nullptr;
    std::string owner;
    uint32_t slot = 0;
};
// A melt volume the editor can show.
struct Melt {
    const MeltVolume* volume = nullptr;
    std::string owner;
    std::string name;
    uint32_t slot = 0;
};
// Tells the editor a set of breakables exists.
void addBreakables(const ScriptBreakables* set);
// Tells the editor a set of breakables is gone.
void removeBreakables(const ScriptBreakables* set);
// Tells the editor a melt volume exists.
void addMelt(const MeltVolume* volume, const std::string& name);
// Tells the editor a melt volume is gone.
void removeMelt(const MeltVolume* volume);
// Every set of breakables the editor knows.
std::vector<Breakables> breakables();
// Every melt volume the editor knows.
std::vector<Melt> melts();

// The editor's frame count, bumped once a frame while the editor runs: a
// mesh keeps the tick it was last drawn at, so "drawn now" is a compare.
void tick();
uint64_t frameTick(); // the count tick() has reached

} // namespace khy::editor::watch
