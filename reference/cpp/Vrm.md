# khy/Vrm.h

A VRM avatar (docs/ANIME.md): the glTF-based format VRoid Studio and most anime-style character tools export. VRM 0.x is read: the mesh and skeleton (through the glTF loader), the face's morph targets and the expressions built from them (blink, the vowels, joy, ...), each material's MToon toon-shading settings, the spring bones that swing hair and skirts, and the humanoid bone map.

- `struct VrmMorph`: One morph target: a position (and normal) offset per vertex of one mesh.
- `struct VrmExpression`: A named face (or body) expression: morph targets at given weights.
- `struct VrmToon`: MToon (VRM's toon shader): what shades a material.
- `enum class Alpha : uint8_t`: From the material's blend mode: Opaque, Cutout (alpha cut at `cutoff`) or Blend (see-through).
- `struct VrmSpringGroup`: Spring bones: a chain of bones that swings like hair (VRM 0.x secondaryAnimation; khy::VrmSprings simulates them).
- `struct VrmCollider`: One collider of a spring bone.
- `struct VrmColliderGroup`: A group of colliders on a bone.
- `struct VrmMeta`: The avatar's information: title, author, licence and what it allows.
- `struct VrmAvatar`: A VRM avatar: its model, toon materials, expressions and spring bones.
- `int expression(const std::string& nameOrPreset) const`: -1 if none (case-insensitive)
- `int bone(const std::string& humanoidName) const`: -1 if none
- `void pose(const std::vector<glm::mat4>& locals, const std::vector<float>& morphWeights, std::vector<std::vector<ModelVertex>>& out) const`: Each mesh's vertices for a pose: `locals` = every bone's local transform (computeRestPose's locals, an animation frame...), `morphWeights` = one weight per morph (empty = none; see weights()). Positions and normals in model space; the rest of each vertex as loaded.
- `std::vector<float> weights(const std::vector<float>& expressionWeights) const`: Expression weights (index = expressions) to morph weights.
- `std::vector<glm::mat4> restLocals() const`: Every bone's rest local transform.
- `VrmAvatar loadVrm(const std::string& path)`: Throws std::runtime_error with the path and the reason on failure.
