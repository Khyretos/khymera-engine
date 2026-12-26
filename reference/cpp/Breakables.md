# khy/Breakables.h

Credit: see khy/VoronoiFracture.h.

- `enum class BreakKind : uint8_t`: What a prop is made of, which decides how it gives: wood splinters, stone breaks into chunks, glass shatters from where it was hit, ceramic breaks into shards, metal bends and stays bent (FEMFX plasticity).
- `struct BreakPreset`: A kind of breakable: its id, label and how it breaks.
- `const BreakPreset& breakPreset(BreakKind kind)`: The preset of a kind of breakable.
- `bool breakKindFromId(const std::string& id, BreakKind& out)`: "wood", "stone", ... or a preset's label. False for anything else.
- `bool guessBreakKind(const std::string& name, BreakKind& out)`: A guess from an asset's name (a Synty file name, a mesh name): SM_Prop_Crate_01 is wood, SM_Veh_Car_Sedan_01 metal, SM_Prop_Bottle_01 glass, SM_Env_Rock_03 stone, SM_Prop_Vase_02 ceramic. False when the name says nothing, or names something that shouldn't break (ground, floor, road, terrain, sky, water, a building's shell): leave those static.
- `class Breakables`: Makes props from a model pack bendable and breakable.
- `struct Options`: How a prop breaks: its kind and pattern.
- `uint32_t make(ModelModule::InstanceId instance, const glm::mat4& transform, const Options& options, std::string* stats = nullptr)`: Turns a placed, non-skinned instance into a breakable at `transform` (where it stands now). Returns the physics handle, 0 when it can't (neither FEMFX nor Jolt, physics full, a skinned or empty model, too big). `stats`, if given, gets a line for a log or a panel. Static colliders the game gave the prop are the game's to remove: they'd be in the way.
- `void restore(ModelModule::InstanceId instance)`: Back to a plain prop (drawn from its mesh at its transform).
- `void remove(ModelModule::InstanceId instance)`: Forget it (the instance is being removed): physics goes, nothing drawn.
- `void clear()`: Every breakable's physics goes (from a module's shutdown(), while PhysicsModule is still there; the destructor leaves physics alone).
- `bool has(ModelModule::InstanceId instance) const`: True when the instance is breakable.
- `uint32_t handle(ModelModule::InstanceId instance) const`: The instance's breakable handle.
- `size_t count() const`: How many breakables there are.
- `void update()`: Redraws every breakable that moved from its tets (props asleep and already drawn cost nothing). Call every frame from update().
- `const std::vector<ModelModule::InstanceId>& lost() const`: Instances the physics dropped (its runaway guard) during the last update(): they are drawn as plain props again; the game may want to give them their collider back.
- `RigidBreakables* rigid()`: The Jolt pieces (builds without FEMFX; null until the first make()).
