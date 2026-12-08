#pragma once

#include "khy/BonePieces.h"
#include "khy/DistanceMap.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// Kontact for the body: a character's own body meeting itself, on the same pieces and maps Kontact uses for hits,
// cloth and hair. The model is cut into one closed piece per bone
// (khy/BonePieces.h), each piece gets an exact map of its inside (khy/DistanceMap.h), and for any pose it says how
// deep one piece is inside another, where, and the way out. An animation pass (applyWeaponForm) uses it to keep the
// arms out of the body: the hands may touch the chest, the thigh or the other arm, they cannot go through.
//
// Kees 2026-12-02: "his own arms can clip through himself right now ... the upper arm is attached to a shoulder
// joint, so they should ignore the shoulder joint, but the forearms and generally the arms should make contact with
// the body ... contact should reject it going through ... you should be able to ignore contact from certain faces,
// but enable contact on the limbs: they can touch, but they cannot go through each other".
//
// The rules:
//   - pieces joined at a joint ignore each other (the forearm and the upper arm, the foot and the shin), and an
//     upper arm also ignores what its shoulder girdle hangs on (the chest): skin there overlaps in every pose;
//   - what already overlaps in the model's rest pose (thighs that touch, an arm against the ribs) is allowed that
//     much and no more;
//   - ignore(boneA, boneB) switches any other pair off (a pauldron bone, a skirt), contact(...) on again.
// Where khy::BodyShape wraps each bone in a capsule for the same job, this is the skin itself: a slim arm passes
// a broad chest where a capsule would stop it early or late (docs/KONTACT.md, "Body contact").
//
// Pure CPU, no physics world. Lengths are in the model's own units, as its bones are.
struct BodyContactOptions {
    BonePieceOptions cut;
    int mapCells = 28;        // cells along a piece's longest side
    float spacing = 0.02f;    // between the points a piece is felt with, as a share of the model's height (3.5 cm on a person)
    float restSlack = 0.003f; // extra allowed on top of the rest pose's overlap, as a share of the model's height
    // False: the pieces under a hand or a foot (fingers, toes) are left out. The palm and the sole stand for them:
    // fingers curl round a grip and are never where the animation's bones say within a centimetre anyway.
    bool fingers = false;
};

// The cut and baked body of one model: asks how deep its pieces are inside each other for a pose.
class BodyContact {
public:
    // One piece inside another, in model space.
    // The result of a depth query: the deepest overlap, its place and the way out.
    struct Touch {
        int bone = -1, inBone = -1; // the piece that is inside (by its bone) and the piece it is inside
        float depth = 0.0f;         // how deep (model units, > 0), beyond what the rest pose allows
        glm::vec3 point{ 0.0f };    // the deepest point
        glm::vec3 out{ 0.0f };      // the way out of `inBone`'s piece there (unit length)
    };

    // Cuts `model` (its skinned meshes) and bakes the maps: a tenth of a second or so, once per model.
    static BodyContact build(const ModelData& model, const BodyContactOptions& options = {});
    // False for a model without skinned faces: every depth is then 0.
    bool valid() const { return !m_pieces.empty(); }
    // How many body pieces (capsules on bones) the contact check has.
    size_t pieceCount() const { return m_pieces.size(); }
    // The bone whose piece holds this bone's faces (itself, or the parent a small bone gave them to); -1 for none.
    int pieceBone(int bone) const;
    // Two pieces never checked against each other, or checked again (by any bone of each piece).
    void ignore(int boneA, int boneB);
    // Lets these two bones touch-check each other again after ignore().
    void contact(int boneA, int boneB);
    // True when contact between these two bones is ignored (they share a joint, or ignore() said so).
    bool ignored(int boneA, int boneB) const;

    // The deepest place the pieces of `bones` are inside any other piece
    // they have contact with, for this pose (`world` = model-space bone matrices, poseToModel). depth 0: clear.
    // `notIn`: bones whose pieces, and every piece under them, are left out this time (the other hand and its
    // fingers when both hands hold one weapon).
    Touch deepest(const std::vector<glm::mat4>& world, const std::vector<int>& bones, const std::vector<int>& notIn = {}) const;
    // The same for every piece against every other.
    Touch deepest(const std::vector<glm::mat4>& world) const;
    // The model's height (its rest pose's tallest side) in model units, the length `spacing` and `restSlack` are shares of.
    float height() const { return m_height; }

private:
    // One body piece: a capsule along a bone.
    struct Piece {
        int bone = -1;
        DistanceMap map;               // in the mesh's own (bind) space
        std::vector<glm::vec3> feel;   // points on its skin, bind space
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
    };
    // The deepest overlap of the given pieces against every piece not in notIn, in world space.
    Touch deepestOf(const std::vector<glm::mat4>& world, const std::vector<int>& pieces, const std::vector<int>& notIn) const;
    // The piece on this bone, or -1 when the bone has none.
    int pieceIndex(int bone) const;
    std::vector<Piece> m_pieces;
    std::vector<int> m_pieceOfBone;    // per model bone: index into m_pieces, -1
    std::vector<glm::mat4> m_inverseBind;
    std::vector<int> m_parent;         // per model bone
    std::vector<uint8_t> m_ignore;     // pieces x pieces
    std::vector<float> m_allow;        // pieces x pieces: the rest pose's overlap + slack
    float m_height = 0.0f;
};

} // namespace khy
