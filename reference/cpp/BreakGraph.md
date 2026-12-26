# khy/BreakGraph.h

Credit: idea only (no code taken): the support graph of NVIDIA Blast (https://github.com/NVIDIAGameWorks/Blast, its own licence) and Unreal Chaos geometry collections.

- `class BreakGraph`: The bookkeeping of a breakable object with pre-baked pieces (see khy/VoronoiFracture.h), with no physics engine in it: which tets touch which, where the piece borders are, how strong each border tet is, which borders have broken, and which pieces still hold together. PhysicsModule feeds it FEMFX stresses and spawns/removes bodies from its answers; tools/physics_lab does the same headlessly; the unit tests drive it with made-up stresses. (This is the "connection graph" of NVIDIA Blast / Chaos geometry collections.)
- `size_t tetCount() const`: How many tets there are.
- `uint32_t chunkOf(uint32_t tet) const`: Which chunk a tet is in.
- `uint32_t neighbour(uint32_t tet, int face) const`: UINT32_MAX = outside
- `bool isBorderTet(uint32_t tet) const`: has a face on another chunk
- `uint8_t originalExterior(uint32_t tet) const`: Bit f set: face f of the tet was on the outside of the whole object.
- `void arm(float baseThreshold, const std::vector<float>& rest = {}, float restFactor = 1.25f)`: Thresholds: base x strength, plus `restFactor` x the stress each tet carried at rest (settle-then-arm, BUG-043). `rest` empty = 0.
- `float threshold(uint32_t tet) const`: the stress that breaks it when new (wear lowers it)
- `bool report(uint32_t tet, float stress, const std::function<bool(uint32_t)>& sameBody)`: A tet reported `stress` this step. If over its threshold, every border it has with a neighbour in the same body (`sameBody`) breaks. Returns true if a border broke that wasn't broken before.
- `bool wear(uint32_t tet, float amount, const std::function<bool(uint32_t)>& sameBody)`: Wear (task 188b: rounds add up): `amount` (a share of what the spot takes, 1 = all) onto a border tet. Its threshold is x (1 - worn) in report(); fully worn, its borders in the same body break now (true if one broke that wasn't). Arming again keeps the wear.
- `float worn(uint32_t tet) const`: 0 new .. 1 worn through
- `bool isBroken(uint32_t chunkA, uint32_t chunkB) const`: True when the border between two chunks is broken.
- `size_t brokenBorderCount() const`: How many borders are broken.
- `std::vector<std::pair<uint32_t, uint32_t>> brokenBorders() const`: Every broken border as (smaller, larger) piece ids, sorted: what a multiplayer host sends (khy::net::BreakMsg).
- `bool breakBorder(uint32_t chunkA, uint32_t chunkB)`: Breaks the border between two pieces because someone else said so (a network client following its host). False when the pieces don't touch (not a border of this object) or it was already broken.
- `std::vector<std::vector<uint32_t>> groups(const std::vector<uint32_t>& bodyTets, const std::function<bool(uint32_t)>& sameBody) const`: Splits a body's tets into groups that still hold together (joined by an unbroken border, or in the same piece). Groups are ordered by their smallest piece id: the same on every machine.
- `inline std::vector<size_t> splitsThisStep(const std::vector<int>& waited, int limit)`: G245: which of the parts due to split this step split now. `waited[i]`: steps part i already waited. The longest-waiting go first (ties keep their order, so the same world breaks the same way); at most `limit` of them, 0 = all. Returns their indices in split order; the rest wait another step.
