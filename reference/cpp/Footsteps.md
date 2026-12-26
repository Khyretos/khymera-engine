# khy/Footsteps.h

A foot touching down (docs/AUDIO.md "Footsteps").

- `struct FootstepEvent`: A foot touching down (docs/AUDIO.md "Footsteps").
- `class FootstepDetector`: Finds footsteps in an animated character's feet, whatever the clip: a foot that rose clear of the ground and comes back down is a step. Works from each foot's height above the ground under it, so it follows slopes and stairs, and learns each rig's resting ankle height by itself (the lowest height seen, relaxing slowly upward) instead of needing it set per character. Pure logic: tests/test_footsteps.cpp.
- `struct Settings`: When a foot counts as lifted, planted, and how loud a step is.
- `void update(int foot, const glm::vec3& position, float height, bool grounded, float bodySpeed, float dt, std::vector<FootstepEvent>& out)`: Once per frame per foot. `height`: the foot bone above the ground under it; `grounded`: the character stands (false in the air: no steps, and the landing counts as one for each foot, as loud as the fall was long).
- `void reset()`: both feet start over: rest heights learned again
- `float restHeight(int foot) const`: the learned resting height of foot 0 or 1 (1e9 = not yet)
- `class CharacterFootsteps`: Footsteps for a skinned character: finds its foot bones by name (UE's foot_l/foot_r, Mixamo's LeftFoot/RightFoot, Synty's Foot_L/Foot_R, ...), asks the physics world what's under each foot, and plays a step of that ground's material through the AudioModule.
- `bool bind(const ModelData& rig)`: False when the rig has no recognisable feet (then update does nothing).
- `bool bound() const`: bind found both feet
- `void update(const std::vector<glm::mat4>& modelBones, const glm::mat4& toWorld, RigidWorld& world, AudioModule* audio, float bodySpeed, bool grounded, float dt)`: `modelBones`: model-space bone transforms of this frame's pose (khy::poseToModel); `toWorld`: the instance transform.
- `uint64_t played() const`: How many steps were played.
