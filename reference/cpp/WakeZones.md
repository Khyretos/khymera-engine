# khy/WakeZones.h

Wake-up zones (row 29c, step 1; research/femfx-worlds.md H1 + H2 and section 7): things that bend (a steel beam, a car door, a brick wall) stand still and cost nothing until something hits them; a hit wakes the one it struck into a live soft body (FEMFX, or khy::VehicleCage's springs), which bends, breaks and settles, then bakes its new shape back and frees its tetrahedra. This class is the bookkeeping only, the same for any solver: which thing a hit is in, whether it may wake (a budget of awake tetrahedra, so the frame time stays flat and the quality bends instead), which awake ones must bake early to make room, and when an awake one has settled. The caller makes and frees the soft bodies; WakeZones says when.

- `struct WakeZoneOptions`: How many may be awake, and when an awake one has settled.
- `class WakeZones`: Which things a hit wakes and which settle again, kept under the awake-tetrahedra budget.
- `enum class State : uint8_t`: What each thing is doing.
- `struct Decision`: What a hit or a wake decided.
- `struct Settled`: An awake one that has settled (update): bake it back (bake) or only let it sleep.
- `struct Stats`: Counts since the start (for a panel and the proof runs).
- `uint32_t add(const glm::vec3& lo, const glm::vec3& hi, size_t tets, size_t coarseTets = 0, float importance = 1.0f)`: A thing that can wake: its box in the world (lo, hi), its tets when awake, the tets of a coarser cage (0: none) and how much it matters (1 = as much as anything; a quest prop 3, a background fence 0.3). Returns its id (never 0).
- `void remove(uint32_t sleeper)`: Forgets a thing (taken away, or broken into rigid rubble for good). Its tets no longer count.
- `void setBox(uint32_t sleeper, const glm::vec3& lo, const glm::vec3& hi)`: Moves a thing's box (a door that swung, a car that drove on): hits are found in the new box.
- `Decision hit(const glm::vec3& point, const glm::vec3& eye)`: A hit at `point` seen from `eye`: wakes the thing whose box holds it (the smallest, when boxes overlap).
- `Decision wake(uint32_t sleeper, const glm::vec3& eye)`: Wakes this thing (a hit already known to be in it, a vehicle driving onto it, a script).
- `void moving(uint32_t sleeper, float fastestSpeed)`: How fast the fastest corner of an awake thing moves now (m/s): tell it every step for each awake one.
- `std::vector<Settled> update(float dt)`: Runs the clocks `dt` seconds; returns the awake ones that settled now (they are Static, or Resting, already).
- `void baked(uint32_t sleeper)`: The caller baked this one early or by itself (a level reload): Static, its tets free.
- `State state(uint32_t sleeper) const`: Its state (Static for an unknown id).
- `bool coarse(uint32_t sleeper) const`: Whether it woke on its coarser cage (while awake or resting).
- `size_t awakeTets() const`: Tets awake or resting now, against WakeZoneOptions::tetBudget.
- `size_t awakeCount() const`: How many things are awake (not resting) now.
- `size_t size() const`: How many things it knows.
- `const Stats& stats() const`: The counts since the start.
- `WakeZoneOptions& options()`: The options, to read or change (a smaller budget takes effect at the next wake).
- `const WakeZoneOptions& options() const`: The options, to read.
