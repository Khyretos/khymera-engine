#pragma once
// Fasteners (docs/BREAKABLES.md "Fasteners"): nails, screws, bolts, straps and glue that hold a breakable's piece
// to another piece or to the world, as joints that give. A plank nailed to a post stays when its wall breaks round
// it, hangs and swings on the last nail, and drops once that nail pulls out. Kreative Destruction 2026-11-29: pull
// nails with a claw hammer, cut straps, break glued tiles off. Real numbers (withdrawal and shear loads in N) as
// timber design tables give them; a game sets its own per fastener.
//
//   khy::Fasteners nails(breakables);
//   khy::FastenerDesc d;
//   d.kind = khy::FastenerKind::Nail;
//   d.position = plankFace;  d.axis = -plankNormal;     // into what it is nailed to
//   const auto id = nails.add(d);
//   nails.onLetGo = [](khy::Fasteners::Id id, const khy::Fastener& f) { /* a clink, a dropped nail */ };
//   nails.update(dt);                                   // after each physics step
#include "khy/BreakablePin.h"
#include "khy/RigidBreakables.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

// What holds: how it gives and what it lets the piece do while it holds.
enum class FastenerKind : uint8_t {
    Nail,  // pulls out bit by bit under a pull; the piece swings on it (one nail is a pivot)
    Screw, // holds about three times a nail, pulls out bit by bit; the piece swings on it
    Bolt,  // very strong, gives at once; holds the piece fixed
    Strap, // a band with a little slack: the piece hangs and swings below it; snaps at once
    Glue,  // holds the piece fixed, snaps at once (a tile, a glued joint), never pulls out
};

// A fastener's kind by name ("nail", "screw", "bolt", "strap", "glue") and back.
const char* fastenerKindName(FastenerKind kind);
// From fastenerKindName; false for anything else.
bool fastenerKindFromName(const std::string& name, FastenerKind& out);

// What a kind holds unless a fastener says otherwise: a common 3.3 mm nail 50 mm into softwood withdraws at about
// 600 N and shears at about 900 N (timber design tables); the others scale from it.
struct FastenerDefaults {
    float strength = 600.0f; // N pull along its axis before it starts to give
    float shear = 900.0f;    // N across its axis
    float length = 0.05f;    // m: how far it reaches into what it holds (and how far it pulls out)
    bool gradual = true;     // true: pulls out bit by bit (pullOut grows); false: gives at once
};
// The defaults of `kind`.
FastenerDefaults fastenerDefaults(FastenerKind kind);

// A fastener to make (Fasteners::add).
struct FastenerDesc {
    FastenerKind kind = FastenerKind::Nail;
    glm::vec3 position{0.0f}; // where it goes in: on the held piece's surface (world)
    glm::vec3 axis{0.0f, -1.0f, 0.0f}; // the way it goes in: from the held piece into what holds it (world)
    float strength = 0.0f;    // N along its axis; 0 = the kind's
    float shear = 0.0f;       // N across; 0 = the kind's
    float length = 0.0f;      // m; 0 = the kind's
    float pullOut = 0.0f;     // 0 = all the way in, 1 = out (lets go)
    float reach = 0.15f;      // m: how far from `position` the held piece may be
};

// A fastener as it is now.
struct Fastener {
    FastenerKind kind = FastenerKind::Nail;
    float strength = 600.0f, shear = 900.0f, length = 0.05f;
    bool gradual = true;
    float pullOut = 0.0f;             // 0..1
    float load = 0.0f;                // this step's pull over what it holds: past 1 it gives
    BreakablePin held;                // the piece it holds
    BreakablePin into;                // what it is driven into, when that is a breakable piece
    bool intoWorld = false;           // driven into the world (a static body, the ground): `into` unused
    glm::vec3 worldPoint{0.0f};       // intoWorld: where
    glm::vec3 localAxis{0.0f, -1.0f, 0.0f}; // its axis in the held piece's object space
    glm::vec3 position{0.0f};         // where it is now (world)
    glm::vec3 axis{0.0f, -1.0f, 0.0f};// its axis now (world)
    RigidWorld::JointId joint = 0;    // while the two sides are separate bodies
    RigidWorld::BodyId jointA = RigidWorld::kNoBody, jointB = RigidWorld::kNoBody;
    bool loose = false;               // it has let go (kept until remove() so a game can read why)
    // Last full look (update()): the two objects' versions then; while neither changed and both sides are one body
    // that is not moving, nothing about it can have changed and update() passes it by.
    uint64_t heldVersion = ~0ull, intoVersion = ~0ull;
};

// The fasteners of one breakables system.
class Fasteners {
public:
    using Id = uint32_t;
    // Fasteners on `breakables`' pieces (and its world).
    explicit Fasteners(RigidBreakables& breakables);
    ~Fasteners();
    Fasteners(const Fasteners&) = delete;
    Fasteners& operator=(const Fasteners&) = delete;

    // Drives one in: the held piece is the breakable piece nearest `position` (within reach); what it goes into is
    // the next piece along the axis, or the world. 0 when no breakable piece is there.
    Id add(const FastenerDesc& desc);
    // Takes it out without an event (a script tidying up).
    void remove(Id id);
    // Pulls it out by `amount` (0..1, a claw hammer's tug); true when that let it go.
    bool pull(Id id, float amount);
    // Lets it go now (a cut strap); true when it was holding.
    bool release(Id id);
    // The fastener, or nullptr.
    const Fastener* get(Id id) const;
    // Holding fasteners within `radius` m of `point`, nearest first.
    std::vector<Id> near(const glm::vec3& point, float radius) const;
    // How many are holding.
    size_t holding() const;

    // After each physics step: follows the pieces, joins the two sides while they are separate bodies, reads the
    // pull on each and lets go the ones that gave.
    void update(float dt);
    // Called once for each fastener that let go (pulled out, sheared, snapped, its piece gone).
    std::function<void(Id, const Fastener&)> onLetGo;
    // Per second, at twice its strength: how fast a gradual one pulls out (a nail creeping out of a swinging plank).
    float creep = 1.5f;

private:
    void letGo(Id id, Fastener& f); // loose now: its joint goes, onLetGo is told (once)
    void dropJoint(Fastener& f); // removes its joint from the world, if it has one
    // Each piece's bounds in its object's space, per object, made again when the object's version changes: add()
    // asks which piece holds a point several times per fastener, and a wall's voxel hulls have many corners.
    struct PieceBounds {
        uint64_t version = 0;
        std::vector<std::pair<glm::vec3, glm::vec3>> box;
    };
    const PieceBounds& boundsOf(uint32_t object); // made again when the object changed
    // The breakable piece of `body` at `point` (of those whose box holds it, the smallest); false when body is no breakable's.
    bool pieceHolding(RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk);
    RigidBreakables& m_rb;
    std::unordered_map<Id, Fastener> m_list;
    std::unordered_map<uint32_t, PieceBounds> m_bounds;
    Id m_next = 1;
};

} // namespace khy
