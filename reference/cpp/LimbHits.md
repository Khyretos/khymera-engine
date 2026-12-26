# khy/LimbHits.h

Limb hits checked by the host (G811, Kontact report NET-5; docs/NETWORKING.md "Limb hits"). A client sees its blow land on a character's bone piece (khy/BonePieces.h: the real skin, one closed piece per bone) and claims it: which piece, the point in the piece's rest (bind) space, the net tick it was drawing and where it saw the point. The host keeps every character's bone poses of the last ticks (LimbPoseHistory), puts the target's pieces where they were at the claimed tick and judges the claim (judgeLimbHit): the point must lie on that piece's skin, and near the blow the host knows. A judged hit is sent to everyone as the piece and the rest-space point, so every machine marks the wound at the same place on the skin whatever pose it draws the target in.

- `glm::mat4 blendPoseMatrix(const glm::mat4& a, const glm::mat4& b, float t)`: Two poses of one matrix (a model or a bone) blended `t` of the way: the turn by slerp, place and size straight, as a client draws between snapshots. LimbPoseHistory::poseAt and HitboxHistory::rewind blend with it.
- `class LimbPoseHistory`: The bone poses a character had over its last net ticks, for the host to judge a claimed hit where the client saw it.
- `void record(uint32_t tick, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin)`: This tick's model-to-world matrix and skin matrices (one per bone, model space as BonePieceColliders takes them). Ticks count up; one not newer than the newest kept is ignored.
- `bool poseAt(float tick, glm::mat4& modelToWorld, std::vector<glm::mat4>& skin) const`: The pose at `tick`: between two recorded ticks each matrix is blended (turn by slerp, place and size straight), as a client draws between snapshots. False when the tick is older than the oldest kept or newer than the newest.
- `bool has(float tick) const`: True when poseAt(tick) has a pose.
- `size_t capacity() const`: How many ticks it keeps.
- `uint32_t newest() const`: The newest recorded tick (0 before any).
- `struct LimbHit`: Where a ray first meets a character's bone pieces in a pose.
- `LimbHit findLimbHit(const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin, const glm::vec3& from, const glm::vec3& dir, float reach)`: The first piece face a ray from `from` along `dir` (any length) meets within `reach` m, with the pieces posed by `skin` (BonePiece::bone indexes it; a bone out of range stays at rest) and `modelToWorld`.
- `glm::vec3 limbPointInWorld(const BonePiece& piece, const glm::vec3& rest, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin)`: A rest-space point of a piece moved to the world by a pose.
- `float limbSkinDistance(const BonePiece& piece, const glm::vec3& rest)`: How far a rest-space point is from a piece's skin (its triangles), m.
- `struct LimbSkinPoint`: The point of a posed piece's skin nearest a world point (G1013: where a blow meets the skin).
- `LimbSkinPoint nearestOnLimb(const BonePiece& piece, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin, const glm::vec3& point)`: Nearest skin point of `piece` posed by `skin` and `modelToWorld` to `point`.
- `struct LimbHitClaim`: What a client says it hit.
- `struct LimbBlow`: A blow the host knows: the weapon's or the fist's path at the claimed tick, as a segment with a radius.
- `struct LimbHitRules`: How strict the host is. Every number is the game's to change (Combat's online settings when G1013 wires it).
- `struct LimbHitVerdict`: The host's answer to a claim.
- `LimbHitVerdict judgeLimbHit(const LimbHitClaim& claim, const std::vector<BonePiece>& pieces, const LimbPoseHistory& history, const LimbHitRules& rules = {}, const LimbBlow* blow = nullptr)`: Judges a claim with the target's pieces and pose history; `blow` (optional) is the host's own path of the strike.
