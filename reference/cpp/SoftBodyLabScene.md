# khy/SoftBodyLabScene.h

The soft-body lab as a FEMFX scene (task 182): N people with FEM muscle cages on a still skeleton, each holding a wooden shield on the left forearm; a sword swung by a scripted hand chips the shield or dents an arm; an arrow goes through a thigh with drag. Parts sleep when still and wake only where something touches them. The building blocks are khy/SoftBodyLab.h.

- `class Host`: The link between the lab and the soft-body engine: it spawns and steps the bodies.
- `struct SpawnOptions`: How to spawn a body: fracture, plastic and the pinned vertices.
- `virtual Handle spawn(const TetMeshData& mesh, const Material& material, const SpawnOptions& options) = 0`: `mesh` is in world space (its rest shape is where it starts). 0 = failed.
- `virtual void remove(Handle handle) = 0`: Removes a body and its pieces.
- `virtual SoftScene* scene() = 0`: The soft-body scene the bodies live in.
- `virtual void forEachPiece(Handle handle, const std::function<void(SoftMesh&)>& fn) = 0`: Every piece of the object (one until it breaks).
- `class BareHost : public Host`: A Host on a bare FEMFX scene the caller made (no drawing): what PhysicsModule::spawnTetMeshInternal does, for the headless bench (khy_physics_lab bodies) and the tests.
- `const std::string& lastError() const`: Why the last spawn() returned 0.
- `enum class Case : uint8_t`: The tests of the lab: shield block, sword on arm, arrow, or all.
- `const char* caseName(Case c)`: The case's name.
- `const char* caseLabel(Case c)`: for a panel ("Sword on the shield")
- `[[nodiscard]] bool parseCase(const std::string& text, Case& out)`: Reads a case by its name; false for an unknown one.
- `struct Shot`: A camera position for the lab (cameraShot() below).
- `struct LabOptions`: Every knob of the lab (all tunable from the physics bench's panel).
- `class Lab`: The soft-body lab: people with soft muscle cages hit by a shield, sword or arrow.
- `LabOptions& options()`: The options, to change.
- `const LabOptions& options() const`: The options.
- `void build()`: Removes what was there, spawns options().bodies people with shields and swords.
- `void beginBuild()`: The same, spread over frames (task 182c: 8 people at once was one 81 ms frame): beginBuild() clears and plans, then buildSome(n) spawns up to n more parts a frame and returns true once everyone is there. start() finishes a build still going. Parts appear in the same order as build().
- `[[nodiscard]] bool buildSome(int parts)`: Spawns up to `parts` more parts; true once everyone is there.
- `[[nodiscard]] bool building() const`: True while a build spread over frames is not finished.
- `void clear()`: Removes every person and part, and stops the case.
- `void start(Case c)`: Starts a case on every person (restarts it if running).
- `bool running() const`: True while a case runs.
- `float caseTime() const`: Seconds since the case started (below 0: none running).
- `Case currentCase() const`: The case started last.
- `void step(float dt)`: Call once per FEMFX step, before it, with the step's dt.
- `struct Stats`: Counts of bodies, failures and tetrahedra.
- `Stats stats() const`: The counts.
- `struct ArrowView`: For drawing: every arrow's tip, direction and length.
- `std::vector<ArrowView> arrows() const`: The arrows in flight, to draw.
- `std::vector<glm::mat4> hands() const`: For drawing the scripted hands: person i's sword grip frame now.
- `Shot shot(Case c, float aspect, float fovDegrees, float leftShare = 0.0f) const`: cameraShot() for this lab, the swinging arm and its blade in the frame too.
- `Shot cameraShot(const LabOptions& options, Case c, float aspect, float fovDegrees, float leftShare = 0.0f, const std::vector<glm::vec3>& extra = {})`: Where to put the camera to film a case (task 182c): the people it is about fill the frame, seen from where the sword or arrow shows best. Shield: the middle person's shield and upper body from the front right (the blade comes in from the front left). Arm: the middle person's right upper arm from the front. Arrow: the last person in the row from the side, the thigh to the back wall (nobody stands between). All: the whole row from the front right. `aspect` is width / height, `fovDegrees` the vertical field of view. `leftShare` of the window's width (0..0.6) is covered from the left (the demo's panel): the shot frames in the rest. `extra` points are framed too (Lab::shot adds the swordsman's arm and blade).
- `void shotBox(const LabOptions& options, Case c, glm::vec3& lo, glm::vec3& hi)`: What cameraShot() frames (world space, a box); for the tests.
- `glm::vec3 personBase(const LabOptions& options, int i)`: Where person `i` stands in the row (feet).
