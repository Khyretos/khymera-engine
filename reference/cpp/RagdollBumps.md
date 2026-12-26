# khy/RagdollBumps.h

Bodies react to each other (task 176, "bodies react to each other"): a fighter knocked off its feet, or flung, that runs into another body passes the blow on. A pure check over the two bodies' parts (world boxes, as the ragdoll's bodies are), no physics of its own: the game (ScriptRagdoll) calls it each frame for the moving ragdolls near others and lands what it finds as a hit (khy/PoweredRagdoll.h decides flinch, stagger or fall).

- `struct BumpBody`: A body for the check: its parts now and a frame before (world), and their boxes' half sizes. With no parts it is a standing capsule (`feet`, `height`, `radius`), a body the animation has.
- `struct BumpRules`: The rules in numbers.
- `struct RagdollBump`: What a bump does: where it lands, the push it gives the struck body (m/s) and which of the mover's parts gave it.
- `std::optional<RagdollBump> findBump(const BumpBody& mover, const BumpBody& struck, float dt, const BumpRules& rules)`: The hardest bump of `mover`'s parts on `struck` over the last `dt` s, or none.
- `float distanceToPart(const glm::mat4& part, const glm::vec3& half, const glm::vec3& p)`: Distance from `p` to a ragdoll part: a box `half` round the body's frame `part` (world), taken as a capsule along its local Y (the way the ragdoll's limbs run) of radius max(half.x, half.z); 0 inside.
