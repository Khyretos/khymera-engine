# khy/JiggleTissue.h

Soft parts that bounce with the body (G262): a breast, a buttock. One zone of JiggleSkin moved as a whole by one of three solvers, the same parameters for each, so they can be compared side by side on the same body: Springs - a damped spring per axis of the part's own frame (across, up, out), driven by how the body speeds up and slows down. Microseconds for a whole character; the default. Jolt    - a closed soft body (a filled bag: RigidWorld cloth, Jolt's pressure soft body) with its back held on the body, in a physics world of its own. Femfx   - a dome of tetrahedra (AMD FEMFX finite elements) with its back held on the body, in a scene of its own. Each takes the zone frames every frame and gives back where each part's middle is pushed to; JiggleSkin moves the skin round it (khy/JigglePhysics.h). Pure interface here; docs/JIGGLE.md "Bounce per part".

- `struct JiggleCollider`: A world-space collider the points are pushed out of: a sphere when a and b are equal, a capsule otherwise. Personal colliders (the chest, the upper arms) keep breasts from swinging through the body. Defined here so this header compiles on its own; khy/JigglePhysics.h includes it.
- `struct TissueSpring`: How one soft part bounces, per axis of its own frame: x across the body (left and right), y up, z out of the body (a breast's front, a buttock's back).
- `struct TissueZone`: One part as the solvers see it: its spring and its size round its middle, in its own frame.
- `enum class TissueKind : uint8_t`: Which solver moves the parts.
- `const char* tissueKindName(TissueKind kind)`: "springs", "jolt" or "femfx".
- `[[nodiscard]] bool parseTissueKind(const std::string& text, TissueKind& out)`: Reads a solver's name; false for an unknown one.
- `class TissueSolver`: Moves soft parts with the body; one of the three solvers above.
- `virtual TissueKind kind() const = 0`: Which solver this is.
- `virtual void update(const std::vector<glm::mat4>& frames, const std::vector<JiggleCollider>& colliders, float dt, std::vector<glm::vec3>& offsets) = 0`: One frame of dt seconds. frames: each part's frame now, world space (origin = its middle where the animation puts it, columns x, y, z = across, up, out, unit length). colliders: things that touch the parts (a stick), world space; empty = none. offsets: where each part's middle is pushed from its frame's origin, world space (resized to the parts).
- `virtual void reset() = 0`: Forgets the motion (a teleport, a cut).
- `virtual void retune(const std::vector<TissueZone>& zones) = 0`: New parameters for the parts (sliders), same count. The soft solvers build their bodies again.
- `virtual size_t points() const = 0`: Points it moves in all (spring ends, soft-body vertices, finite-element vertices), for the cost line.
- `double lastMs() const`: Milliseconds the last update() took.
- `std::unique_ptr<TissueSolver> makeTissueSolver(TissueKind kind, const std::vector<TissueZone>& zones, std::string* why = nullptr)`: A solver of `kind` for these parts; null when the build has no such solver (FEMFX off) or it failed to start (`why` says which).
- `std::unique_ptr<TissueSolver> makeFemfxTissue(const std::vector<TissueZone>& zones, std::string* why)`: The FEMFX one (engine/src/backends/femfx/FemfxTissue.cpp); null in a build without FEMFX. makeTissueSolver calls it.
- `float tissueContact(const glm::mat4& frame, const glm::vec3& centre, const glm::vec3& half, const JiggleCollider& c, glm::vec3* surface = nullptr, glm::vec3* out = nullptr)`: How far a capsule or sphere reaches into a part: the part as an ellipsoid of `half` round `centre` in `frame`'s axes. Returns the depth (metres, <= 0 = not touching) and, when touching, the point on the part's surface nearest the collider and the way out of the part there (world, unit).
