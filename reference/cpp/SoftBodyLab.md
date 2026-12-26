# khy/SoftBodyLab.h

The soft-body lab's building blocks (task 182, research/souls-dungeon-tools.md section 8): FEM muscle cages over a skeleton, a wooden shield and a steel sword as FEM bodies held by their grips, and an arrow that slows inside what it passes through. Pure geometry and maths, no FEMFX: unit-tested in tests/test_soft_body_lab.cpp; khy/SoftBodyBench.h runs them in a FEMFX scene (the physics bench's Bodies lab and `khy_physics_lab bodies`).

- `struct Segment`: One bone with the flesh around it: from joint `a` to joint `b` (rest pose, body space: feet at y = 0, facing +Z), a round section `radius` thick.
- `std::vector<Segment> humanoidSegments(float height = 1.8f)`: A standing person `height` tall, guard pose: the left forearm forward at chest height (it holds the shield), the right arm hanging. Ten segments: pelvis, chest, head, upper arms, forearms, thighs, shins.
- `int findSegment(const std::vector<Segment>& segments, const std::string& name)`: Index of the named segment, -1 if none.
- `glm::mat4 segmentFrame(const Segment& s)`: The segment's frame: origin at `a`, +Y along the bone, +Z as close to the body's forward (+Z) as the bone allows. Maps cage space to body space.
- `struct CageOptions`: How to build a muscle cage: cell size and cells across.
- `struct Cage`: The flesh of one segment as a tetrahedral mesh in body space: a tube of crossCells x crossCells x n cells around the bone (a square grid bent into a disc), the grid's inner nodes pinned to the bone, the rest free.
- `Cage buildMuscleCage(const Segment& s, const CageOptions& o = {})`: Builds a soft cage around a bone segment.
- `struct HeldMesh`: A tet mesh in its own space plus the vertices a hand (or a strap) holds.
- `struct SwordOptions`: A straight sword: grip from y = 0 to gripLength, the blade above it to gripLength + bladeLength; width along X, thickness along Z. The grip's vertices are the held ones.
- `HeldMesh buildSword(const SwordOptions& o = {})`: Builds a sword mesh.
- `struct ShieldOptions`: A round wooden shield: a board in the XY plane, `thickness` along Z (front face toward +Z), cut from a cells x cells grid to a disc. The held vertices are a small patch in the middle of the back face (the strap and handle).
- `HeldMesh buildShield(const ShieldOptions& o = {})`: Builds a shield mesh.
- `struct Resistance`: How hard a material is to push an arrow through (Poncelet + shaft friction): force = (head inside ? cut + quadratic * v^2 : 0) + friction * metres of shaft inside. Defaults: soft tissue, so a 30 g arrow at 55 m/s goes through a thigh and stops in a chest.
- `Resistance fleshResistance()`: How flesh resists a cut.
- `Resistance woodResistance()`: How wood resists a cut.
- `struct Arrow`: An arrow: where it is and how it flies.
- `struct TissueHit`: What lies at a point: -1 nothing, else the caller's index of the thing (an object), with its resistance.
- `struct ArrowStepOptions`: Moves the arrow by dt (gravity, then resistance from every sample of the shaft inside something, in substeps no longer than maxStep metres so it never jumps over a limb). `query` says what is at a point. The floor (y = 0) and walls (`wallZ`: a plane z = wallZ facing +Z, NaN = none) stop it. `push(point, impulse, object)` gets the momentum the arrow gave the material at each inside sample (N s, along the flight), for the material to dent.
- `void stepArrow(Arrow& a, float dt, const std::function<TissueHit(const glm::vec3&)>& query, const std::function<void(const glm::vec3&, const glm::vec3&, int)>& push, const ArrowStepOptions& o = {})`: Moves an arrow forward by dt seconds, asking the tissue what it hit.
- `bool pointInTet(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, glm::vec4* weights = nullptr)`: Point inside a tetrahedron (with a small tolerance). Barycentric weights out.
- `struct Swing`: A scripted swing of a held sword for the lab: the arm and blade turn about the shoulder from `startAngle` to `endAngle` (radians, about `axis`) in `swingSeconds`, hold `holdSeconds`, and come back in `returnSeconds`. Angle 0 points the arm and blade straight at `target`; the swing stops short of it by `stopShort` radians when the blade would otherwise go through (the blade bends against what it hits, it never passes it).
- `float duration() const`: How long the swing lasts.
- `float angleAt(float t) const`: Angle at time t (0..duration): speeding up to the stop, eased on the way back.
- `glm::mat4 gripAt(float t) const`: The hand's grip frame at time t: origin at the hand, +Y along the blade, +X the edge leading the swing, +Z against the swing axis.
- `struct SleepRule`: "Awake only where something happens": a body part sleeps once nothing in it has moved faster than `speed` (m/s, relative to its bone) for `seconds`.
- `class SleepTimer`: Per-part counter: feed it the fastest vertex speed each step; true when it should go to sleep now (once; reset() after it wakes).
- `bool feed(float maxSpeed, float dt, const SleepRule& rule)`: see above
- `void reset()`: it woke: count again
- `bool slept() const`: feed said sleep and it has not been reset
