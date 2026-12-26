# khy/BonePieces.h

Bone pieces: a skinned character's own model cut into one closed piece per bone, at import. Each piece is given to the physics as an exact shape (RigidWorld::Shape::DistanceMap) that rides its bone, so a blow, an arrow or a ray lands on the character's real faces in any pose, and cloth and hair lie on them (docs/KONTACT.md, "Hits: where a blow lands"). Where khy::BodyProxies fits a capsule to each bone, this keeps the skin itself.

- `struct BonePiece`: One piece, in the model's rest (bind) space, moved by bone `bone`'s skin matrix. Closed, so inside is defined.
- `struct BonePieceOptions`: How to cut.
- `std::vector<BonePiece> cutBonePieces(const ModelData& model, const BonePieceOptions& options = {})`: The pieces of `model`'s skinned meshes. Empty for a model without bones.
- `std::vector<BonePiece> cutBonePieces(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const std::vector<int>& boneOfPoint, const std::vector<int>& parents, const BonePieceOptions& options = {})`: The same from bare data: `boneOfPoint` is the bone that moves each point most, `parents` each bone's parent (-1 for a root, parents before children).
- `enum class BonePieceUse : uint8_t`: Who meets the pieces.
- `class BonePieceColliders`: The pieces as kinematic exact shapes in a RigidWorld. A character that wants hits and clothes makes two sets.
- `void create(RigidWorld& world, const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, BonePieceUse use = BonePieceUse::Hits, int mapCells = 32)`: `mapCells`: cells along a piece's longest side (RigidWorld::BodyDesc::mapCells; ClothAndHair and Solid).
- `void update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt)`: Moves every piece to where its bone is now, with the velocity that takes it there in dt.
- `void remove(RigidWorld& world)`: takes every piece out of the world
- `size_t size() const`: how many pieces
- `const std::vector<RigidWorld::BodyId>& bodies() const`: their bodies
- `int boneOf(RigidWorld::BodyId body) const`: The bone whose piece this body is, or -1.
