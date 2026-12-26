# khy/modules/BigCrowdModule.h

Big crowds (ENG-F73 part 2, docs/BIG_CROWDS.md): thousands to a million animated people. khy/BigCrowd.h has the CPU side (baking bodies, the town's walkers); this module puts them on the GPU and draws them:

- `class BigCrowdModule : public Module`: Draws thousands to a million animated people. On the GL tier (a browser) the processor culls them and at most 1500 are drawn (engine/src/BigCrowdGl.cpp).
- `int addBody(CrowdBodyBake bake, std::vector<std::string> variants = {})`: ---- bodies (before anyone is shown; adding one later rebuilds the GPU copies) A baked body and its colour variants (textures with the same UV layout; empty = variantsOf(bake.albedo)). Returns its index, or -1 (at most 255).
- `static std::vector<std::string> variantsOf(const std::string& albedo)`: The textures beside `albedo` named like it with another number and letter (Synty's "..._01_A.png" -> 01_A .. 04_C), `albedo` first.
- `size_t bodyCount() const`: How many bodies were added.
- `const CrowdBodyBake& body(size_t i) const`: One body's bake.
- `std::vector<uint32_t> variantCounts() const`: Per body: how many colour variants (layers) it has.
- `void clearBodies()`: Removes everyone and every body (waits for the GPU first).
- `void setPeople(const std::vector<CrowdAgentGpu>& people)`: ---- people This frame's people, as the CPU moves them (CrowdTown::write): their `layer` is the body's own variant number. Replaces the plane.
- `struct Plane`: The stress plane: how many people, how dense, how they move, and what stands among them.
- `void startPlane(const Plane& plane)`: The stress plane: `count` people the GPU moves itself. Replaces setPeople.
- `float planeSide() const`: The plane's side in metres (from count and density).
- `void stop()`: nobody
- `uint32_t people() const`: How many people there are now.
- `bool onPlane() const`: Whether the GPU moves them (the plane) rather than setPeople.
- `struct Settings`: ---- what it costs
- `Settings& settings()`: The settings, to change.
- `struct Stats`: Counts of the people and how many are drawn at each level of detail.
- `const Stats& stats() const`: The counts.
- `[[nodiscard]] bool ready() const`: True when it is ready to draw.
