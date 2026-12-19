#pragma once

#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// Bone pieces: a skinned character's own model cut into one closed piece per bone, at import. Each piece is given
// to the physics as an exact shape (RigidWorld::Shape::DistanceMap) that rides its bone, so a blow, an arrow or a
// ray lands on the character's real faces in any pose, and cloth and hair lie on them (docs/KONTACT.md, "Hits:
// where a blow lands"). Where khy::BodyProxies fits a capsule to each bone, this keeps the skin itself.
//
//   auto pieces = khy::cutBonePieces(model);                 // once per model
//   khy::BonePieceColliders colliders;
//   colliders.create(world, pieces, modelToWorld, skinMatrices);  // for hits; BonePieceUse::ClothAndHair for clothes
//   // every fixed step, after the animation, before world.step(dt):
//   colliders.update(world, modelToWorld, skinMatrices, dt);
//   // a hit: which bone was it?
//   int bone = colliders.boneOf(world.raycast(from, dir, reach).body);
//
// How it cuts: every face goes to the bone that moves most of its corners; a bone with too few faces gives them to
// its parent; every open edge of a piece (where the cut ran, or where the model itself was open, as at an eye
// socket) is closed with a cap. Near a joint the real skin stretches between two bones and the pieces do not: there
// a hit can land a little off the drawn skin (the test BonePieces.ABentArm measures it).

// One piece, in the model's rest (bind) space, moved by bone `bone`'s skin matrix. Closed, so inside is defined.
struct BonePiece {
    int bone = -1;
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    int caps = 0;       // how many open rims were closed
    bool closed = true; // false when the model itself has an edge three faces share there: hits still land on it, but
                        // it has no inside for cloth to be kept out of
};

// How to cut.
struct BonePieceOptions {
    // A bone with fewer faces than this gives them to its parent (fingers, toes and face bones join the hand, the
    // foot and the head). A root bone keeps what it has.
    int minTriangles = 60;
    // The same as a share of all the model's faces: a detailed model's finger has hundreds of faces and is still
    // one hundredth of the body.
    float minShare = 0.01f;
    // Corners closer than this (m) are one corner: models split their corners along texture seams.
    float weld = 1e-5f;
};

// The pieces of `model`'s skinned meshes. Empty for a model without bones.
std::vector<BonePiece> cutBonePieces(const ModelData& model, const BonePieceOptions& options = {});
// The same from bare data: `boneOfPoint` is the bone that moves each point most, `parents` each bone's parent (-1 for
// a root, parents before children).
std::vector<BonePiece> cutBonePieces(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const std::vector<int>& boneOfPoint,
                                     const std::vector<int>& parents, const BonePieceOptions& options = {});

// Who meets the pieces.
enum class BonePieceUse : uint8_t {
    Hits,         // rays only (RigidWorld::raycast): where a blow, an arrow or a look lands. Nothing is pushed.
    ClothAndHair, // only cloth and hair feel them (BodyDesc::clothOnly); rays pass
    Solid,        // everything: props and stones bounce off the character's real skin
};

// The pieces as kinematic exact shapes in a RigidWorld. A character that wants hits and clothes makes two sets.
class BonePieceColliders {
public:
    // `mapCells`: cells along a piece's longest side (RigidWorld::BodyDesc::mapCells; ClothAndHair and Solid).
    void create(RigidWorld& world, const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices,
                BonePieceUse use = BonePieceUse::Hits, int mapCells = 32);
    // Moves every piece to where its bone is now, with the velocity that takes it there in dt.
    void update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt);
    void remove(RigidWorld& world);                                               // takes every piece out of the world
    size_t size() const { return m_bodies.size(); }                               // how many pieces
    const std::vector<RigidWorld::BodyId>& bodies() const { return m_bodies; }   // their bodies
    // The bone whose piece this body is, or -1.
    int boneOf(RigidWorld::BodyId body) const;

private:
    std::vector<int> m_bones;
    std::vector<RigidWorld::BodyId> m_bodies;
};

} // namespace khy
