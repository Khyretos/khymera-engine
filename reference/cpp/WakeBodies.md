# khy/WakeBodies.h

Things that bend when hit and stand still otherwise (row 29c step 2; step 1 is khy/WakeZones.h, the bookkeeping). research/femfx-worlds.md H1 + H2: a steel beam, a car door, a brick wall cost nothing while they stand; a hit wakes the one it struck into a soft body on a coarse cage of tetrahedra with its drawn mesh glued in it (khy/VehicleCage.h: FEMFX when the build has it, else the cage's springs), it bends and settles, then sleeps: its new shape is baked back into its still mesh and its tetrahedra are freed. A dent that goes too deep breaks it (the caller hands it to its rigid breakables). The awake-tetrahedra budget (WakeZones) keeps the frame time flat: past it a hit wakes the thing on its coarser cage, or bakes a less important awake one early, or is refused (the caller's fallback takes the hit).

- `struct WakeBodyOptions`: How the things are caged, how they bend and when they break.
- `class WakeBodies`: The things a hit can wake, each a placed model with its cage.
- `struct Body`: One thing: the copy it draws on, its mesh as dented, its cages and, while awake, its solver.
- `const VehicleCage& running() const`: the cage the solver runs
- `struct Hit`: What a hit did.
- `uint32_t add(uint32_t instance, const ModelData& model, const glm::mat4& place, float importance = 1.0f, const std::string& name = "")`: A thing that can wake: the caller's copy `instance` of `model` standing at `place` (model to world; its scale makes metres), how much it matters (WakeZones::add) and a name for the log. Returns its id (0: no triangles).
- `Hit hit(const glm::vec3& point, const glm::vec3& push, float depth, const glm::vec3& eye)`: A hit at `point` (world) pushing along `push` `depth` m deep, seen from `eye` (how big it looks: who wakes first).
- `std::vector<uint32_t> update(float dt)`: Steps the awake ones `dt` seconds, settles and bakes; returns the ones whose shape changed (draw them).
- `std::vector<uint32_t> takeBroken()`: The ones that broke since the last call (each once).
- `bool takeTopology(uint32_t zone)`: Its drawn triangles changed since the last call (cut finer where a dent landed, or a dent baked in): the caller gives ModelModule::setDeformedTopology `rest` again before the new positions.
- `void setBreakDepth(uint32_t zone, float metres)`: This one breaks when a dent goes `metres` deep (0: never; below 0: as the options say).
- `void clear()`: Forgets every thing (a scene change).
- `const Body* body(uint32_t zone) const`: null: unknown
- `std::vector<uint32_t> ids() const`: every thing's id, in the order added
- `size_t size() const`: 
- `WakeZones& zones()`: the bookkeeping (stats, awakeTets, options)
- `const WakeZones& zones() const`: the same, to read
- `WakeBodyOptions& options()`: a new cage size counts for things added after
- `glm::vec3 closestPoint(uint32_t zone, const glm::vec3& point) const`: The box of `zone` widened by the zones' margin holds `point` (a blast's reach is the caller's).
