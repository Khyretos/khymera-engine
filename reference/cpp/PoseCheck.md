# khy/PoseCheck.h

Credit: original (no outside source): the checks are written from Kees's request (D-51, 2026-11-18, quoted below); the numbers they test are the engine's own khy::ArmLimits.

- `struct PoseCheck`: Every frame it is fed the pose as drawn (after IK, model space) and what the animation wanted (where each hand should be, the held tool as a capsule) and it writes down each rule broken, which part and by how much: hand    a hand further than handTolerance from its grip (the IK could not get it there); reach   a grip further from its shoulder than the arm is long (the target can't be reached at all); elbow   an elbow bent past ArmLimits::elbowMaxFlex; across  an upper arm swung across the chest past ArmLimits::acrossChest (more allowed with the elbow bent, less with the arm raised overhead), and `behind` past ArmLimits::behind, both measured from where the chest (spine_03) faces now, not the feet: a turned chest takes the arms with it; wrist   a hand bent from its forearm (as at rest) more than wristBend, or twisted about the forearm more than pronation + wristTwist (a rig without forearm twist bones turns the hand for both); through a forearm or upper arm inside the trunk, or the tool inside the body, deeper than overlapTolerance (the body's capsules, khy::BodyShape, the IK's own body). The numbers are khy::ArmLimits' (human ranges, khy/AnimRig.h), so a fault says which number to tune. The engine thread is making the shared version of this (a procedural animation verifier); this one moves there when it lands. Pure CPU: a few capsule tests per frame, only while it is on.
- `struct Settings`: How much slack each check allows.
- `struct Fault`: One thing the check found wrong in a pose: what, which bone, how far.
- `struct Arm`: One arm's bones (indices into the pose), -1 when missing.
- `struct Wanted`: What the animation wanted this frame (model space).
- `void start()`: Starts a new run of checks (clears the faults so far).
- `void fit(const Arm& left, const Arm& right, int chestBone, const std::vector<glm::mat4>& rest)`: Once per rig: the arm bones and their rest lengths and wrists (`rest`: the rest pose, model space).
- `void feed(const std::vector<glm::mat4>& pose, const khy::BodyShape& body, const Wanted& w)`: One frame: `pose` the drawn bones (model space), `body` the IK's body capsules.
- `std::string report(bool now = false) const`: One line per rule and part, worst first: "through forearm_r 0.041 at 0.52 s". now: this frame's only.
