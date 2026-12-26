# khy/EditorWatch.h

What the live editor can see that no module lists for it (task 158, docs/EDITOR.md "Effects, sounds, scripts and events"): every particle pool (khy::ParticleEffects) and every effect library (khy::ParticleLibrary) alive right now, wherever a demo, a game or the scripts made them, and which module made each. They add themselves when made and take themselves off when destroyed, so a demo's C++ needs no editor code for its effects to show in the scene tree.

- `class OwnerScope`: The module whose code runs now on this thread ("" outside any): set by Application around each module call. Cheap (a pointer swap).
- `const char* currentOwner()`: The module whose call is running now, to say who made something.
- `struct Pool`: A particle pool the editor can show: the effects, the simulation, who made it.
- `struct Library`: A particle library the editor can show.
- `void addPool(const ParticleEffects* fx, const ParticleSim* sim)`: Tells the editor a particle pool exists.
- `void removePool(const ParticleEffects* fx)`: Tells the editor a particle pool is gone.
- `void addLibrary(ParticleLibrary* library, const ParticleSim* sim)`: Tells the editor a particle library exists.
- `void removeLibrary(const ParticleLibrary* library)`: Tells the editor a particle library is gone.
- `void setOwner(const void* poolOrLibrary, const std::string& owner)`: Renames what a pool, library or set of breakables is listed under (ScriptModule calls its own "Scripts").
- `std::vector<Pool> pools()`: Copies, for the editor's main-thread reads.
- `std::vector<Library> libraries()`: (copies, as pools())
- `ParticleLibrary* library(uint32_t slot)`: The library in `slot`, or null when it is gone.
- `const Pool* findPool(const std::vector<Pool>& pools, const ParticleSim* sim)`: The pool in `pools` that plays into `sim`, or null.
- `struct Mesh`: Meshes a module builds and draws itself (cloth, water, melting blocks, terrain chunks: khy::DynamicMeshRenderer), sphere batches (khy::SphereImpostorRenderer) and liquids drawn from particles (khy::FluidSurfaceRenderer). They add themselves; the module that first draws one is its owner when none made it. A demo can give one a name the editor shows ("Flag", "Pool water") with name(); it is optional.
- `void meshesInto(std::vector<Mesh>& out)`: Copies the meshes into `out`, reusing its rows and their strings (the editor reads them every frame).
- `void addMesh(const DynamicMeshRenderer* mesh)`: Tells the editor a mesh renderer exists.
- `void addSpheres(const SphereImpostorRenderer* spheres)`: Tells the editor a sphere renderer exists.
- `void addLiquid(FluidSurfaceRenderer* liquid)`: Tells the editor a liquid renderer exists.
- `void removeMesh(const void* meshOrSpheres)`: Tells the editor a mesh or sphere renderer is gone.
- `void name(const void* meshOrSpheres, const std::string& name)`: Gives a mesh or sphere renderer a name in the editor.
- `void adoptOwner(const void* meshOrSpheres)`: The owner, if it has none yet: the module running now (called at a draw).
- `std::vector<Mesh> meshes()`: A copy of the meshes (meshesInto reuses rows instead).
- `inline const void* address(const Mesh& m)`: Its address, whichever kind it is.
- `struct Breakables`: Things that break or melt that are not FEMFX objects (those the editor reads from PhysicsModule): every khy::ScriptBreakables (Jolt pieces: breakable.* without FEMFX, the destruction demo's walls and streets) adds itself; a melting block (khy::MeltVolume) is added by the module that owns it, with a name. Listed under "Soft and breakable" (158-4: the group was empty in the destruction and melt demos, which use these).
- `struct Melt`: A melt volume the editor can show.
- `void addBreakables(const ScriptBreakables* set)`: Tells the editor a set of breakables exists.
- `void removeBreakables(const ScriptBreakables* set)`: Tells the editor a set of breakables is gone.
- `void addMelt(const MeltVolume* volume, const std::string& name)`: Tells the editor a melt volume exists.
- `void removeMelt(const MeltVolume* volume)`: Tells the editor a melt volume is gone.
- `std::vector<Breakables> breakables()`: Every set of breakables the editor knows.
- `std::vector<Melt> melts()`: Every melt volume the editor knows.
- `void tick()`: The editor's frame count, bumped once a frame while the editor runs: a mesh keeps the tick it was last drawn at, so "drawn now" is a compare.
- `uint64_t frameTick()`: the count tick() has reached
