# khy/BodyShape.h

Credit: idea only (a product feature, no code taken): the Physics Asset capsules of Unreal Engine (Epic Games).

- `enum class BodyPart : uint8_t`: Pure CPU, unit-tested in tests/test_body_shape.cpp. docs/EQUIPMENT.md shows how the games use it.
- `const char* bodyPartName(BodyPart part)`: The body part's name.
- `bool isArmPart(BodyPart part, bool left)`: Arms (and hands) of one side; true for the arm parts only.
- `struct Capsule`: A capsule: the segment a-b swept by `radius`.
- `float capsuleOverlap(const Capsule& first, const Capsule& second, glm::vec3& push)`: How far two capsules overlap (> 0) or are apart (< 0), and the way to push `first` out of `second` (unit length; any when they don't overlap).
- `class BodyShape`: A character's body as capsules on its bones.
- `struct Part`: One capsule: its part, bone and ends.
- `static BodyShape fit(const ModelData& model)`: `model`: the character with its skinned mesh (the mesh is only read here). Bones are found by their usual names (canonicalBoneName: pelvis, spine_01..03, neck_01, head, thigh/calf/foot, upperarm/ lowerarm/hand, _l/_r), so UAL, Unreal and Synty rigs all work.
- `bool valid() const`: fit found at least one part
- `const std::vector<Part>& parts() const`: every capsule fit made
- `const Part* part(BodyPart p) const`: that part's capsule, or null when the rig has none
- `std::vector<Capsule> posed(const std::vector<glm::mat4>& world) const`: Every part in model space for this frame's bones (poseToModel).
- `Capsule posed(const Part& part, const std::vector<glm::mat4>& world) const`: one part the same way
- `struct BodyAvoid`: --------------------------------------------------------------------- An arm that knows the body. solveHumanArm keeps an arm to a person's joint ranges; this also keeps it outside the body: 1. a hand aimed inside the torso, head or legs is moved to just outside them; 2. the elbow swings round the shoulder-hand line (within the arm's swivel range) to where neither the upper arm nor the forearm goes through the body, preferring where it would have been and where it was last frame (so it doesn't flicker); an arm reaching up past the head makes the head lean away (the neck bends, up to `headTilt`), as people do; 3. if no elbow position is clear (the hand wants to reach through the chest to the far side), the hand moves out until the arm clears; 4. anything held in the hand (`held`, capsules in the hand bone's space: a racket, a sword, a rifle) is kept out of the body too, by moving the hand. `margin` is the gap kept (a hand resting on a thigh touches it; it never sinks in). `maxShift` caps how far the hand gives way: a climber whose hand must stay on its hold sets it small and moves the body.
- `struct BodyAvoidState`: Per arm, kept between frames by the caller.
- `struct BodyAvoidResult`: What the arm solver did, and the extra elbow turn.
- `BodyAvoidResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const BodyShape& body, const BodyAvoid& avoid = BodyAvoid{}, BodyAvoidState* state = nullptr, const ArmLimits& l`: Moves a human arm to a goal, around the body.
- `BodyAvoidResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const BodyShape& body, const BodyAvoid& avoid, BodyAvoidState* state, const ArmLimits& limits, std::vector<glm::`: The same, given `world` = poseToModel(model, pose) and keeping it so (khy::updateModelBelow): the same result without computing the whole skeleton again after each step.
- `float armPenetration(const std::vector<glm::mat4>& world, const HumanArm& arm, const BodyShape& body, const BodyAvoid& avoid = BodyAvoid{})`: How deep this arm (upper arm from half-way out, forearm, hand, and the held capsules) is inside the rest of the body for the posed bones.
