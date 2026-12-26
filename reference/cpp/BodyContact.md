# khy/BodyContact.h

Kontact for the body: a character's own body meeting itself, on the same pieces and maps Kontact uses for hits, cloth and hair. The model is cut into one closed piece per bone (khy/BonePieces.h), each piece gets an exact map of its inside (khy/DistanceMap.h), and for any pose it says how deep one piece is inside another, where, and the way out. An animation pass (applyWeaponForm) uses it to keep the arms out of the body: the hands may touch the chest, the thigh or the other arm, they cannot go through.

- `struct BodyContactOptions`: Pure CPU, no physics world. Lengths are in the model's own units, as its bones are.
- `class BodyContact`: The cut and baked body of one model: asks how deep its pieces are inside each other for a pose.
- `struct Touch`: One piece inside another, in model space. The result of a depth query: the deepest overlap, its place and the way out.
- `static BodyContact build(const ModelData& model, const BodyContactOptions& options = {})`: Cuts `model` (its skinned meshes) and bakes the maps: a tenth of a second or so, once per model.
- `bool valid() const`: False for a model without skinned faces: every depth is then 0.
- `size_t pieceCount() const`: How many body pieces (capsules on bones) the contact check has.
- `int pieceBone(int bone) const`: The bone whose piece holds this bone's faces (itself, or the parent a small bone gave them to); -1 for none.
- `void ignore(int boneA, int boneB)`: Two pieces never checked against each other, or checked again (by any bone of each piece).
- `void contact(int boneA, int boneB)`: Lets these two bones touch-check each other again after ignore().
- `bool ignored(int boneA, int boneB) const`: True when contact between these two bones is ignored (they share a joint, or ignore() said so).
- `Touch deepest(const std::vector<glm::mat4>& world, const std::vector<int>& bones, const std::vector<int>& notIn = {}) const`: The deepest place the pieces of `bones` are inside any other piece they have contact with, for this pose (`world` = model-space bone matrices, poseToModel). depth 0: clear. `notIn`: bones whose pieces, and every piece under them, are left out this time (the other hand and its fingers when both hands hold one weapon).
- `Touch deepest(const std::vector<glm::mat4>& world) const`: The same for every piece against every other.
- `float height() const`: The model's height (its rest pose's tallest side) in model units, the length `spacing` and `restSlack` are shares of.
