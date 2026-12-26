# khy/Fasteners.h

Fasteners (docs/BREAKABLES.md "Fasteners"): nails, screws, bolts, straps and glue that hold a breakable's piece to another piece or to the world, as joints that give. A plank nailed to a post stays when its wall breaks round it, hangs and swings on the last nail, and drops once that nail pulls out. Kreative Destruction 2026-11-29: pull nails with a claw hammer, cut straps, break glued tiles off. Real numbers (withdrawal and shear loads in N) as timber design tables give them; a game sets its own per fastener.

- `enum class FastenerKind : uint8_t`: What holds: how it gives and what it lets the piece do while it holds.
- `const char* fastenerKindName(FastenerKind kind)`: A fastener's kind by name ("nail", "screw", "bolt", "strap", "glue") and back.
- `bool fastenerKindFromName(const std::string& name, FastenerKind& out)`: From fastenerKindName; false for anything else.
- `struct FastenerDefaults`: What a kind holds unless a fastener says otherwise: a common 3.3 mm nail 50 mm into softwood withdraws at about 600 N and shears at about 900 N (timber design tables); the others scale from it.
- `FastenerDefaults fastenerDefaults(FastenerKind kind)`: The defaults of `kind`.
- `struct FastenerDesc`: A fastener to make (Fasteners::add).
- `struct Fastener`: A fastener as it is now.
- `class Fasteners`: The fasteners of one breakables system.
- `Id add(const FastenerDesc& desc)`: Drives one in: the held piece is the breakable piece nearest `position` (within reach); what it goes into is the next piece along the axis, or the world. 0 when no breakable piece is there.
- `void remove(Id id)`: Takes it out without an event (a script tidying up).
- `bool pull(Id id, float amount)`: Pulls it out by `amount` (0..1, a claw hammer's tug); true when that let it go.
- `bool release(Id id)`: Lets it go now (a cut strap); true when it was holding.
- `const Fastener* get(Id id) const`: The fastener, or nullptr.
- `std::vector<Id> near(const glm::vec3& point, float radius) const`: Holding fasteners within `radius` m of `point`, nearest first.
- `size_t holding() const`: How many are holding.
- `void update(float dt)`: After each physics step: follows the pieces, joins the two sides while they are separate bodies, reads the pull on each and lets go the ones that gave.
- `std::function<void(Id, const Fastener&)> onLetGo`: Called once for each fastener that let go (pulled out, sheared, snapped, its piece gone).
