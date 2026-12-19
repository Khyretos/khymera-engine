#pragma once

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Equipment: things a character holds or wears, on named places of its
// skeleton, the way Unreal's skeletal-mesh sockets and the slot grids of
// Escape from Tarkov or an ARPG's paper doll work:
//   - a Socket is a frame on a bone (the palm of the right hand, the
//     middle of the back, a hip);
//   - an EquipSlot is a place something can go (right hand, back, ...),
//     each with its socket;
//   - an Equippable says which slots it fits and how it is held: its
//     grips (where on it a palm goes, how thick the handle is) and its
//     shape (capsules, so the arm IK keeps it out of the body).
// A hand holds an item by its handle in the palm, not at the wrist: the
// palm socket sits on the palm's skin where a handle lies (diagonally,
// from the heel of the hand toward the index knuckle), and the fingers
// then close round the handle until they touch it (wrapFingers).
//
// Pure CPU, unit-tested in tests/test_body_shape.cpp; docs/EQUIPMENT.md
// explains it with the tennis racket and climbing holds.

// A frame on a bone: `local` is in the bone's own space.
struct Socket {
    int bone = -1;
    glm::mat4 local{1.0f};
    // True when the socket is set up.
    bool valid() const { return bone >= 0; }
    // Where the socket is in the world, from the bone matrices.
    glm::mat4 world(const std::vector<glm::mat4>& bones) const { return bones[static_cast<size_t>(bone)] * local; }
};

// A hand: its bones and its palm, measured from the rest pose (and the
// skinned mesh, when the model has one).
struct HandRig {
    bool left = false;
    int hand = -1;                   // the hand bone (the wrist)
    int finger[4][4] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 }, { -1, -1, -1, -1 }, { -1, -1, -1, -1 } }; // index, middle, ring, pinky; _01.._03, tip
    int thumb[4] = { -1, -1, -1, -1 };
    // In the hand bone's space:
    glm::mat4 palm{1.0f};            // origin on the palm's skin where a handle lies; +Y along the handle toward the thumb side, +Z out of the palm
    glm::vec3 fingers{0.0f, 1.0f, 0.0f};   // wrist to middle knuckle
    glm::vec3 thumbSide{1.0f, 0.0f, 0.0f}; // pinky to index knuckle
    glm::vec3 palmNormal{0.0f, 0.0f, 1.0f};
    float knuckles = 0.1f;           // m from the wrist to the middle knuckle
    float fingerRadius = 0.009f;     // m
    float fingerTip[4] = { 0.02f, 0.02f, 0.02f, 0.02f }; // m of the last segment past its joint (no tip bone)
    float thumbTip = 0.025f;
    // True when the hand is set up.
    bool valid() const { return hand >= 0; }
    // The socket in the palm.
    Socket palmSocket() const { return { hand, palm }; }
};
// Finds a hand's bones on a model.
HandRig makeHandRig(const ModelData& model, bool left);

// What the fingers close on, in model space: handles (capsules) and flat
// surfaces (a rock face, a table: the fingers don't go through them).
struct GripSurface {
    // A flat surface: a point on it and its normal.
    struct Plane {
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}; // normal out of the solid
    };
    // A solid block: `frame` takes its local space (centred on the origin) to model space; half = half-sizes in metres.
    struct Box {
        glm::mat4 frame{1.0f};
        glm::vec3 half{0.0f};
    };
    // A convex solid given by its faces' planes (normals out): a broken piece's chunk, as drawn (Kees 2026-11-28: the
    // fingers bend onto the real surface, not a box round it). A point is in it when it is behind every plane.
    struct Hull {
        std::vector<Plane> planes;
    };
    std::vector<Capsule> capsules;
    std::vector<Plane> planes;
    std::vector<Box> boxes;
    std::vector<Hull> hulls;
};
// How deep a segment of skin (`seg`, its radius the skin's) is in a surface's solids (boxes and hulls), m:
// 0 = clear or just touching. Sampled at five points along it; a hull's depth at a point is the
// radius less its furthest plane distance (exact over a face, a little over at an edge). Tests use it
// to fail any hand or finger inside what it holds.
float surfaceDepth(const Capsule& seg, const GripSurface& surface);

// Curls each finger joint toward the palm, knuckle first, until that
// finger touches the surface or reaches the joint's range (a person's:
// about 90 degrees at the knuckle, 105 in the middle, 75 at the tip);
// the thumb closes the same way, less far. `close` 0 = as animated,
// 1 = closed to contact; `thumb` scales the thumb's share.
void wrapFingers(const ModelData& model, Pose& pose, const HandRig& hand, const GripSurface& surface, float close = 1.0f, float thumb = 1.0f,
                 const float* fingerClose = nullptr);
// The same, given `world` = poseToModel(model, pose) and keeping it so
// (khy::updateModelBelow).
// `fingerClose`: four scales (index, middle, ring, pinky) of `close`, or null for 1 each: 0 leaves that finger as animated.
void wrapFingers(const ModelData& model, Pose& pose, const HandRig& hand, const GripSurface& surface, float close, float thumb,
                 std::vector<glm::mat4>& world, const float* fingerClose = nullptr);

// Any chain of bones that bends onto a surface (Kees 2026-11-28: "it should work the same for every body
// with bones ... just name bone rotation no specifics"): fingers, a thumb, toes, a tail, a tentacle. Each
// joint, root first, turns about its own hinge only until the rest of the chain past it touches the surface
// (a ray per segment, swept as the joint turns) or the joint reaches its limit; a chain already in the
// surface bends back out (extendDegrees) to where it just touches. It never steers the bones above it. Nothing in it names a bone: a game fills it from data (bone names, limits, the way it
// bends), and wrapFingers fills one per finger.
struct BendChain {
    std::vector<int> bones;          // root first; the last is the tip bone when `tipLength` is 0
    float tipLength = 0.0f;          // m past the last bone (a finger with no tip bone); 0 = the last bone is the tip
    std::vector<float> maxDegrees;   // per joint (bones.size() - 1 joints, or bones.size() with a tipLength); missing = 90
    // Per joint: how far it may bend back (away from the surface) when the chain past it already starts inside (a
    // finger opened into a board): it lifts out only that far, then the joints past it take over. Missing = 0.
    std::vector<float> extendDegrees;
    // The way it bends, model space: each joint's hinge is segment x bendToward (a finger: toward the palm,
    // a toe: down). Or a fixed hinge per joint in the joint bone's own space (hinges, non-zero wins).
    glm::vec3 bendToward{ 0.0f, 0.0f, 1.0f };
    std::vector<glm::vec3> hinges;
    float radius = 0.009f;           // m: the skin's
    int steps = 8;                   // tries out to the limit per joint, then halvings (`refine`) to the contact
    int refine = 6;
};
// Bends `chain` onto `surface` (as above), `close` 0..1 of each joint's limit. `world` =
// poseToModel(model, pose) before; it is read, not changed (bring it up to date after with
// updateModelBelow from the chain's root). Returns the joints that touched.
int conformChain(const ModelData& model, Pose& pose, const std::vector<glm::mat4>& world, const BendChain& chain, const GripSurface& surface, float close = 1.0f);

// ---------------------------------------------------------------------
enum class EquipSlot : uint8_t { LeftHand, RightHand, Back, HipLeft, HipRight, Head, Count };
constexpr size_t kEquipSlots = static_cast<size_t>(EquipSlot::Count);
// The slot's name.
const char* equipSlotName(EquipSlot slot);
// The bit of a slot, for sets of slots.
constexpr uint32_t slotBit(EquipSlot slot) { return 1u << static_cast<uint32_t>(slot); }
constexpr uint32_t kBothHands = slotBit(EquipSlot::LeftHand) | slotBit(EquipSlot::RightHand);

// Where on an item a hand holds it.
struct ItemGrip {
    std::string name;            // "main", "support", "throat", "foregrip"
    // Item space: origin on the handle's axis where the palm's middle
    // goes; +Y along the handle toward the item's working end (a racket's
    // head, a sword's blade, a rifle's muzzle); +Z the way the palm faces
    // through the handle (a racket's strings in a forehand grip).
    glm::mat4 frame{1.0f};
    float radius = 0.016f;       // m: the handle's
    float halfLength = 0.06f;    // m of handle either side of the palm
    // How the fingers close: all of them (a handle), the thumb with the index and middle finger only (a ball's ring, an apple),
    // or all but the index finger, which stays out for the trigger.
    enum class Kind : uint8_t { Power, Pinch, Trigger };
    Kind kind = Kind::Power;
    // More solid the fingers must not go through, beside the handle's capsule: centre and half-sizes in the grip frame (metres).
    struct Box {
        glm::vec3 centre{0.0f}, half{0.0f};
    };
    std::vector<Box> boxes{};
};
// "power", "pinch" or "trigger" (any case); false for anything else.
bool gripKindFromName(const std::string& name, ItemGrip::Kind* out);

namespace interact { struct Entry; }
// Takes the editor's choices for a thing from its interactions entry: the first grab point's hand (power, pinch, trigger) as the
// grip kind, and the grip blocks. False (grip left as it was) when the entry has no grab point and no blocks.
bool applyInteractionGrip(const interact::Entry& entry, ItemGrip& grip);
// The kind's name.
const char* gripKindName(ItemGrip::Kind kind);

// Something that can be equipped: its name, where it may go and how it is held.
struct Equippable {
    std::string name;
    uint32_t slots = kBothHands;       // where it may go
    std::vector<ItemGrip> grips;       // [0] = how the hand it is equipped to holds it
    std::vector<Capsule> shape;        // item space, for keeping it out of the body
    // Worn rather than held (back, hips, head): the item's frame in the
    // slot's socket frame.
    std::array<glm::mat4, kEquipSlots> worn{};
    Equippable();
    int grip(const std::string& name) const; // -1 = none
};

// What a character holds or wears, on named places of its skeleton.
class Equipment {
public:
    Equipment() = default;
    // Sockets from the rest pose: the palms, the back (spine_03), the hips
    // (pelvis, out to each side), the head.
    explicit Equipment(const ModelData& model);
    // True when it is set up.
    bool valid() const { return m_hands[0].valid() || m_hands[1].valid(); }

    const HandRig& hand(int side) const { return m_hands[side & 1]; } // 0 left, 1 right
    const Socket& socket(EquipSlot slot) const { return m_sockets[static_cast<size_t>(slot)]; } // the slot's frame on its bone
    void setSocket(EquipSlot slot, const Socket& s) { m_sockets[static_cast<size_t>(slot)] = s; } // sets that frame

    // Puts `item` (kept by the caller) in `slot`, held by grip `grip` when
    // the slot is a hand. A second hand on an item the other hand holds
    // (a two-handed backhand, a rifle's foregrip) is the same item equipped
    // to that hand with another grip: the first hand places it.
    bool equip(EquipSlot slot, const Equippable& item, int grip = 0);
    void unequip(EquipSlot slot); // the slot empty
    const Equippable* item(EquipSlot slot) const { return m_items[static_cast<size_t>(slot)].item; } // null when empty
    int gripIndex(EquipSlot slot) const { return m_items[static_cast<size_t>(slot)].grip; } // which of its grips it is held by

    // Model space, for these posed bones: where the item in `slot` is.
    // For an item in both hands, the hand listed first in EquipSlot's
    // order that holds it by its grips[0] places it.
    glm::mat4 itemTransform(EquipSlot slot, const std::vector<glm::mat4>& world) const;
    // Where the hand bone must be (model space) for hand `side` to hold
    // `item` by grip `grip` with the item at `itemModel`: what arm IK aims
    // at (solveHumanArm's hand and handRotation).
    glm::mat4 handFor(int side, const Equippable& item, int grip, const glm::mat4& itemModel) const;
    ArmGoal armGoal(int side, const Equippable& item, int grip, const glm::mat4& itemModel) const; // handFor() as an ArmGoal
    // The item in hand `side`'s bone space (constant while it is held),
    // and its shape there, for BodyAvoid::held.
    glm::mat4 inHand(int side, const Equippable& item, int grip) const;
    std::vector<Capsule> heldShape(int side) const; // what hand `side` holds, as capsules in its bone space (none: empty)
    // Closes hand `side` round what it holds (after the arm IK).
    void closeHand(const ModelData& model, Pose& pose, int side, float close = 1.0f) const;
    // The same, given `world` = poseToModel(model, pose) and keeping it so.
    void closeHand(const ModelData& model, Pose& pose, int side, float close, std::vector<glm::mat4>& world) const;
    // The same round the item drawn at `itemInModel` (model space) rather than where the hand holds it: a two-handed
    // tool pinned to its work (the crowbar under a plank) is drawn there, a few cm off the hands, and fingers closed on
    // the hand's own idea of the handle looked loose on the bar as drawn (KD 29i).
    void closeHandOn(const ModelData& model, Pose& pose, int side, float close, const glm::mat4& itemInModel) const;

private:
    // Closes the fingers on the held grip's handle and boxes, the item at `item` (model space).
    void closeHandAround(const ModelData& model, Pose& pose, int side, float close, std::vector<glm::mat4>& world, const glm::mat4& item) const;
    struct Held {
        const Equippable* item = nullptr;
        int grip = 0;
    };
    std::array<HandRig, 2> m_hands;
    std::array<Socket, kEquipSlots> m_sockets;
    std::array<Held, kEquipSlots> m_items;
};

// What a game shows equipped right now, for the editor's gizmo on a held or worn item (Animation Studio > Holding):
// `parent` is the frame the item's editor values are laid in, in world space: a worn item's slot socket, or a held
// item's grip on the palm (the item is parent * inverse(its grip frame)); `own` is the game's own worn frame under the
// editor's move and turn (identity in a hand). A game reports each shown item every frame; any game using Equipment can.
struct ShownEquip {
    std::string item;  // the item's id ("rifle")
    EquipSlot slot = EquipSlot::RightHand;
    glm::mat4 parent{ 1.0f };
    glm::mat4 own{ 1.0f };
};
// Says an item is shown right now (a game calls it every frame for each shown item).
void reportShownEquip(const ShownEquip& shown);
// The item last reported in that slot within the last half second, or false.
bool shownEquip(const std::string& item, EquipSlot slot, ShownEquip& out);

} // namespace khy
