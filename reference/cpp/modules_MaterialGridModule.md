# khy/modules/MaterialGridModule.h

This entire module only exists when KHY_ENABLE_FEMFX is on — same guard, same reasoning, as khy::PhysicsModule itself (see PhysicsModule.h). Found as a real, previously-latent bug: this header always included/used PhysicsModule unconditionally, which compiled fine every time it happened to be tested (always with FEMFX on), but khy_engine itself builds once per CMake configuration regardless of which specific demo enables FEMFX — a build with KHY_ENABLE_FEMFX=0 failed immediately once this file was actually compiled as part of one. Guarding the whole module this way is also the honest reflection of reality: MaterialGridModule has nothing meaningful to do without a PhysicsModule to select materials for.

- `class MaterialGridModule : public Module`: Requires both khy::UiModule and khy::PhysicsModule to already be added and initialised first — same requirement, same reasoning, as every other RmlUi-content module in this engine.
- `static int presetCount()`: The same five materials for other UIs (a controller-driven panel, a script): wood, stone, iron, rubber, glass.
- `static const char* presetLabel(int index)`: "" outside 0..presetCount()-1
- `static Material presetMaterial(int index)`: a default Material outside 0..presetCount()-1
