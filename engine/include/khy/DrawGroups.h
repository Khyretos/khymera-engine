#pragma once

// Draw groups kept between frames (docs/OPTIMIZATION.md #56). ModelModule draws
// copies of one model with one texture and overlay setting as one instanced
// draw. It used to sort every instance into a fresh std::map of groups for
// the camera and again for every shadow cascade, every frame: 10 ms a frame
// at 30,000 objects (a shooter map), 28 ms at 100,000 (an MMO zone). The
// groups only change when an instance is added, removed or re-textured, so
// they are kept here and each pass only walks them.
//
// Each group also keeps its members' world bounds side by side, so a pass
// tests what it can see without touching the (large) objects themselves:
// walking the objects group by group jumps all over memory, and that alone
// made keeping the groups slower than rebuilding them. The caller passes the
// bounds in and calls setBounds() when an object moves.
//
// Pure bookkeeping, no GPU: T is the caller's object, which must have a
// `DrawSlot drawSlot` member this class keeps up to date.

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

// What makes copies draw together: the model, texture and flags.
struct DrawGroupKey {
    uint64_t model = 0;
    uint64_t texture = 0; // a texture override's handle, or 0
    bool overlay = true;
    bool operator==(const DrawGroupKey& o) const { return model == o.model && texture == o.texture && overlay == o.overlay; }
};

// Where an object sits: its group and its place in that group's list.
struct DrawSlot {
    int32_t group = -1; // -1: in no group
    uint32_t index = 0;
};

// Keeps copies grouped between frames so they draw in few calls.
template <class T>
class DrawGroups {
// One group: its key and its members.
public:
    struct Group {
        DrawGroupKey key;
        std::vector<T*> members;   // in no particular order
        std::vector<glm::vec3> lo, hi; // members[i]'s world bounds
        std::vector<uint8_t> flags;    // members[i]'s caller-defined flags (setFlags)
    };

    // Adds `item` (its address must stay the same until erase) under `key`.
    void insert(T* item, const DrawGroupKey& key, const glm::vec3& lo, const glm::vec3& hi, uint8_t flags = 0) {
        auto [it, added] = m_byKey.try_emplace(key, static_cast<int32_t>(m_groups.size()));
        if (added) m_groups.push_back(Group{ key, {}, {}, {}, {} });
        Group& g = m_groups[static_cast<size_t>(it->second)];
        item->drawSlot = { it->second, static_cast<uint32_t>(g.members.size()) };
        g.members.push_back(item);
        g.lo.push_back(lo);
        g.hi.push_back(hi);
        g.flags.push_back(flags);
    }

    // Sets the flags of an item.
    void setFlags(T* item, uint8_t flags) {
        const DrawSlot& s = item->drawSlot;
        if (s.group >= 0) m_groups[static_cast<size_t>(s.group)].flags[s.index] = flags;
    }

    // It moved: its new world bounds.
    void setBounds(T* item, const glm::vec3& lo, const glm::vec3& hi) {
        const DrawSlot& s = item->drawSlot;
        if (s.group < 0) return;
        Group& g = m_groups[static_cast<size_t>(s.group)];
        g.lo[s.index] = lo;
        g.hi[s.index] = hi;
    }

    // Takes `item` out of its group (nothing when it is in none). The last
    // member takes its place. An emptied group stays, for the next copy.
    void erase(T* item) {
        DrawSlot& s = item->drawSlot;
        if (s.group < 0) return;
        Group& g = m_groups[static_cast<size_t>(s.group)];
        const uint32_t at = s.index;
        T* last = g.members.back();
        g.members[at] = last;
        g.lo[at] = g.lo.back();
        g.hi[at] = g.hi.back();
        g.flags[at] = g.flags.back();
        last->drawSlot.index = at;
        g.members.pop_back();
        g.lo.pop_back();
        g.hi.pop_back();
        g.flags.pop_back();
        item->drawSlot = DrawSlot{};
    }

    // Its key changed (a new texture override, the overlay turned off).
    void rekey(T* item, const DrawGroupKey& key) {
        const DrawSlot s = item->drawSlot;
        if (s.group < 0) return;
        const Group& g = m_groups[static_cast<size_t>(s.group)];
        if (g.key == key) return;
        const glm::vec3 lo = g.lo[s.index], hi = g.hi[s.index];
        const uint8_t flags = g.flags[s.index];
        erase(item);
        insert(item, key, lo, hi, flags);
    }

    // Drops the empty groups `drop(group)` picks (a model unloaded: no group may name it any more),
    // renumbering the rest and their members' slots. Groups keep their order. True when any went.
    template <class Drop>
    bool dropEmpty(Drop&& drop) {
        std::vector<Group> kept;
        kept.reserve(m_groups.size());
        for (Group& g : m_groups)
            if (!g.members.empty() || !drop(g)) kept.push_back(std::move(g));
        if (kept.size() == m_groups.size()) {
            m_groups = std::move(kept);
            return false;
        }
        m_groups = std::move(kept);
        m_byKey.clear();
        for (size_t i = 0; i < m_groups.size(); ++i) {
            m_byKey.emplace(m_groups[i].key, static_cast<int32_t>(i));
            for (T* item : m_groups[i].members) item->drawSlot.group = static_cast<int32_t>(i);
        }
        return true;
    }

    // Empties all groups.
    void clear() {
        for (Group& g : m_groups)
            for (T* item : g.members) item->drawSlot = DrawSlot{};
        m_groups.clear();
        m_byKey.clear();
    }

    // The groups.
    const std::vector<Group>& groups() const { return m_groups; }

    // Every group's members that pass `inBounds(lo, hi, flags)` and that
    // `accept` then takes, split by level of detail (`lodOf`, 0 to lods - 1):
    // emit(key, lod, list) for each list of 2 or more. `scratch` is reused
    // between calls so nothing is allocated once it has grown. Groups come in
    // the order their first member was added.
    template <class InBounds, class Accept, class LodOf, class Emit>
    void collect(int lods, InBounds&& inBounds, Accept&& accept, LodOf&& lodOf, Emit&& emit, std::vector<std::vector<T*>>& scratch) const {
        if (scratch.size() < static_cast<size_t>(lods)) scratch.resize(static_cast<size_t>(lods));
        for (const Group& g : m_groups) {
            if (g.members.size() < 2) continue;
            for (int l = 0; l < lods; ++l) scratch[static_cast<size_t>(l)].clear();
            for (size_t i = 0; i < g.members.size(); ++i) {
                if (!inBounds(g.lo[i], g.hi[i], g.flags[i])) continue;
                T* item = g.members[i];
                if (!accept(*item, g.key)) continue;
                int l = lodOf(*item);
                l = l < 0 ? 0 : (l >= lods ? lods - 1 : l);
                scratch[static_cast<size_t>(l)].push_back(item);
            }
            for (int l = 0; l < lods; ++l)
                if (scratch[static_cast<size_t>(l)].size() >= 2) emit(g.key, l, scratch[static_cast<size_t>(l)]);
        }
    }

private:
    // Hashes a DrawGroupKey (model, texture, overlay) for the group map.
    struct KeyHash {
        size_t operator()(const DrawGroupKey& k) const {
            uint64_t h = k.model * 0x9e3779b97f4a7c15ull;
            h ^= k.texture + 0x7f4a7c15ull + (h << 6) + (h >> 2);
            return static_cast<size_t>(h ^ (k.overlay ? 0x5bd1e995ull : 0ull));
        }
    };
    std::vector<Group> m_groups;
    std::unordered_map<DrawGroupKey, int32_t, KeyHash> m_byKey;
};

} // namespace khy
