#pragma once
// Credit: idea only (no code taken): the support graph of NVIDIA Blast (https://github.com/NVIDIAGameWorks/Blast, its own licence) and Unreal Chaos geometry collections.

#include "khy/TetMeshAsset.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <unordered_set>
#include <utility>
#include <vector>

namespace khy {

// The bookkeeping of a breakable object with pre-baked pieces (see
// khy/VoronoiFracture.h), with no physics engine in it: which tets touch
// which, where the piece borders are, how strong each border tet is,
// which borders have broken, and which pieces still hold together.
// PhysicsModule feeds it FEMFX stresses and spawns/removes bodies from
// its answers; tools/physics_lab does the same headlessly; the unit
// tests drive it with made-up stresses. (This is the "connection graph"
// of NVIDIA Blast / Chaos geometry collections.)
class BreakGraph {
public:
    BreakGraph() = default;
    // `strength`: per-tet multiplier on the threshold (empty = 1).
    BreakGraph(const TetMeshData& mesh, std::vector<uint32_t> chunkOfTet, std::vector<float> strength);

    // How many tets there are.
    size_t tetCount() const { return m_chunk.size(); }
    // Which chunk a tet is in.
    uint32_t chunkOf(uint32_t tet) const { return m_chunk[tet]; }
    uint32_t neighbour(uint32_t tet, int face) const { return m_neighbour[tet][static_cast<size_t>(face)]; } // UINT32_MAX = outside
    bool isBorderTet(uint32_t tet) const { return m_border[tet] != 0; } // has a face on another chunk
    // Bit f set: face f of the tet was on the outside of the whole object.
    uint8_t originalExterior(uint32_t tet) const { return m_exterior[tet]; }

    // Thresholds: base x strength, plus `restFactor` x the stress each
    // tet carried at rest (settle-then-arm, BUG-043). `rest` empty = 0.
    void arm(float baseThreshold, const std::vector<float>& rest = {}, float restFactor = 1.25f);
    float threshold(uint32_t tet) const { return m_threshold[tet]; } // the stress that breaks it when new (wear lowers it)

    // A tet reported `stress` this step. If over its threshold, every
    // border it has with a neighbour in the same body (`sameBody`) breaks.
    // Returns true if a border broke that wasn't broken before.
    bool report(uint32_t tet, float stress, const std::function<bool(uint32_t)>& sameBody);

    // Wear (task 188b: rounds add up): `amount` (a share of what the spot
    // takes, 1 = all) onto a border tet. Its threshold is x (1 - worn) in
    // report(); fully worn, its borders in the same body break now (true
    // if one broke that wasn't). Arming again keeps the wear.
    bool wear(uint32_t tet, float amount, const std::function<bool(uint32_t)>& sameBody);
    float worn(uint32_t tet) const { return tet < m_wear.size() ? m_wear[tet] : 0.0f; } // 0 new .. 1 worn through

    // True when the border between two chunks is broken.
    bool isBroken(uint32_t chunkA, uint32_t chunkB) const;
    // How many borders are broken.
    size_t brokenBorderCount() const { return m_broken.size(); }
    // Every broken border as (smaller, larger) piece ids, sorted: what a
    // multiplayer host sends (khy::net::BreakMsg).
    std::vector<std::pair<uint32_t, uint32_t>> brokenBorders() const;
    // Breaks the border between two pieces because someone else said so
    // (a network client following its host). False when the pieces don't
    // touch (not a border of this object) or it was already broken.
    bool breakBorder(uint32_t chunkA, uint32_t chunkB);

    // Splits a body's tets into groups that still hold together (joined
    // by an unbroken border, or in the same piece). Groups are ordered by
    // their smallest piece id: the same on every machine.
    std::vector<std::vector<uint32_t>> groups(const std::vector<uint32_t>& bodyTets, const std::function<bool(uint32_t)>& sameBody) const;

private:
    static uint64_t key(uint32_t a, uint32_t b); // one key for a chunk pair, either order
    // Breaks the borders between tet's chunk and its neighbours' in the same body; true if one was new.
    bool breakAround(uint32_t tet, const std::function<bool(uint32_t)>& sameBody);
    std::vector<uint32_t> m_chunk;
    std::vector<std::array<uint32_t, 4>> m_neighbour;
    std::vector<uint8_t> m_border, m_exterior;
    std::vector<float> m_strength, m_threshold, m_wear; // m_wear: 0..1 per tet
    std::unordered_set<uint64_t> m_broken;
    std::unordered_set<uint64_t> m_borders; // every pair of pieces that touch
};

// G245: which of the parts due to split this step split now. `waited[i]`: steps part i already waited. The longest-waiting
// go first (ties keep their order, so the same world breaks the same way); at most `limit` of them, 0 = all. Returns their
// indices in split order; the rest wait another step.
inline std::vector<size_t> splitsThisStep(const std::vector<int>& waited, int limit) {
    // Indices sorted by how long each has waited, longest first.
    std::vector<size_t> order(waited.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return waited[a] > waited[b]; });
    if (limit > 0 && order.size() > static_cast<size_t>(limit)) order.resize(static_cast<size_t>(limit));
    return order;
}

} // namespace khy
