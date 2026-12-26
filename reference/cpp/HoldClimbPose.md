# khy/HoldClimbPose.h

A body on a climbing wall: hands on their holds, feet on their footholds, the hips where the climber's logic put them (khy::Climber). Moved here from the climb race (games/climb_race/Body.cpp, 2026-12-01) so every body that climbs on holds (the shared player, the climb race's racers) poses the same.

- `struct HoldGrip`: How a hand sits on a hold (world space). The hold is a dome on the rock (ClimbWall::appendHold): a ring of about its size on the rock and an apex its depth out, so a ball through both (a crimp is wider: a capsule). The knuckles sit on its upper front and the fingers point on up over it, along its surface, so khy::wrapFingers curls them onto its top: over the lip of a jug or a crimp's thin edge, flat on a sloper.
- `HoldGrip gripOnHold(const glm::vec3& point, glm::vec3 n, ClimbHold::Kind kind, float size, float skin)`: `point` where the hand closes, `n` the rock's normal there, `skin` how far the knuckles stay off the hold (about a finger's radius).
- `struct HoldClimbRig`: The body's limbs, found once per skeleton.
- `struct Hand`: Each hand in the rest pose: which way the fingers point and the thumb side faces (model space), to turn it onto a hold.
- `bool valid() const`: Both arms, both legs and the pelvis were found.
- `static HoldClimbRig build(const ModelData& rig, const Pose& rest, const ModelData& drawn)`: `rig` the skeleton, `rest` its rest pose (AnimationSet::restPose), `drawn` the model with its mesh (for the hands and the body's shape).
- `Climber::Settings proportions(const ModelData& rig, const Pose& rest, Climber::Settings base = {}) const`: A climber with this body's reach (arm, hand and leg lengths, shoulder and hip widths from the rest pose), on top of `base`.
- `struct HoldClimbInput`: What the body does this frame (world space).
- `std::function<float(const glm::vec3&)> intoRock`: How far a point (world) is inside the rock, < 0 outside; null: no knee check.
- `struct HoldClimbState`: One body's state, frame to frame.
- `void applyHoldClimb(const ModelData& rig, const HoldClimbRig& body, HoldClimbState& state, Pose& pose, const glm::mat4& xf, const HoldClimbInput& in, float dt)`: Poses `pose` (the clips' pose, local) onto the holds. `xf` the model's world transform. Does nothing (but ease the weights) when neither climbing nor hanging.
