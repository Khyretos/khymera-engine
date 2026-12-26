# khy/BodyClipping.h

Learned from (idea only, no code): capsule physics assets as Unreal's Physics Asset Editor and Unity's Ragdoll Wizard make them; closest points of two segments: Ericson 2005, "Real-Time Collision Detection" (Morgan Kaufmann), 5.1.9.

- `struct BodyCapsule`: One bone's capsule: from the bone's origin to tip, radius thick.
- `struct BodyCapsules`: A model's capsules and which pairs of them count, measured once (measureBodyCapsules).
- `size_t size() const`: How many capsules there are.
- `struct BodyClip`: One place a pose clips.
- `BodyCapsules measureBodyCapsules(const ModelData& model, int minVertices = 24)`: Measures the capsules from the model's skinned meshes and its rest pose. Fingers and toes get none (they touch all the time), nor bones with fewer than `minVertices` vertices of their own (twist bones). Empty for a model without skin.
- `std::vector<BodyClip> findBodyClipping(const BodyCapsules& body, const std::vector<glm::mat4>& bones, float minShare = 0.25f)`: The places `bones` (one matrix per bone of the model, model or world space: each bone's own space into it, as ModelModule::boneWorld and the Clip Viewer's modelSpaceBones give) clips deeper than `minShare` of the thinner capsule, deepest first.
- `void capsuleIn(const BodyCapsule& c, const std::vector<glm::mat4>& bones, glm::vec3& from, glm::vec3& to, float& radius)`: A capsule's two ends and radius in the bones' space.
