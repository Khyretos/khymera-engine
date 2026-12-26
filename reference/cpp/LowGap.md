# khy/LowGap.h

Low gaps (task G120, Kees 2026-11-26): how a character gets through an opening lower than itself.

- `enum class LowGapPosture`: How low the body goes to get through: standing, ducking, crouch walking, crawling or flat on the belly.
- `struct LowGapSettings`: The sizes the low-gap rays and postures work with, in metres.
- `struct LowGapProbe`: What the rays found: the free height ahead and which forward rays hit.
- `LowGapProbe probeLowGap(const RigidWorld& world, const glm::vec3& feet, const glm::vec3& ahead, const LowGapSettings& s, const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& accept = {})`: The rays. `feet` is the capsule's bottom, `ahead` the level direction it is going. `accept` filters what counts (pass the level only: a sparring partner leaning over you is not a roof, task 196b).
- `LowGapPosture choosePosture(float room, const LowGapSettings& s, bool crouchToggle = false)`: The posture for that room (`crouchToggle`: the player's own crouch button keeps at least a crouch).
- `float postureCapsule(LowGapPosture p, float room, const LowGapSettings& s)`: The capsule height the posture wants in that room.
- `std::vector<SettingRef> lowGapSettingRefs(LowGapSettings& s, const std::string& prefix = "")`: G876: every LowGapSettings number by name (prefix + "standRoom", "duckRoom", ...; the forward rays as "rayHead", "rayTorso", "rayHips", "rayKnees"), so a game tunes the low-gap ladder from its data file, Lua or the editor.
- `float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare)`: G876: the walk's crouch speed for a posture (2 = on hands and knees: crawlSpeed); otherwise the crouch walk's crouchSpeed, eased towards crawlSpeed by crawlShare (0..1: how much the crawl still owns the body, getting up).
- `float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare, float proneSpeed, float proneShare)`: G120 part 2: the same with lying flat (posture 3: proneSpeed); on hands and knees the crawl's speed eases towards proneSpeed by proneShare (0..1: how far down on the belly the body is, going down or getting up).
- `float postureRadius(LowGapPosture p, float standing, const LowGapSettings& s)`: The capsule radius the posture wants: proneRadius lying flat, else `standing` (the character's own).
- `bool lowGapPasses(float room, const LowGapSettings& s)`: Whether the lowest posture there is (Prone, or Crawl with prone off) gets through that room at all: its capsule and the margin fit under it. False: the body stays where it is, in front of the gap.
- `float duckHead(const ModelData& rig, Pose& pose, float maxHeadY, float weight = 1.0f, float maxBend = 70.0f)`: The procedural duck: bends the spine forward and arches the neck (the head turned back up to look ahead) until the head bone is no higher than `maxHeadY` (the model's own space, its up axis +Y: the caller maps the room from the world with the inverse of the model's transform). A head already lower leaves the pose alone. The legs and hips are not touched, so foot IK done before stays. Returns the forward bend used (degrees, at most maxBend).
- `float duckHead(const ModelData& rig, std::vector<glm::mat4>& modelBones, float maxHeadY, float weight = 1.0f, float maxBend = 70.0f)`: the same on model-space bones
