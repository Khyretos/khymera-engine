#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace khy {

// Task 126: which of a frame's ray-tracing instances go into the top level's still part, built only when it
// changes, and which into its moving part, built every frame (khy::RayScene). Each instance comes as a key: a
// hash of what it is, where it stands and how it looks (geometry, transform, mask, material). An instance whose key
// was there for `settleFrames` frames in a row joins the still part; the still part is kept, positions and all,
// until one of its instances is missing (moved, changed or gone), then made again from the instances still there
// plus the settled ones. Settled instances not in it yet join when there are at least `promoteAt` of them (or an
// eighth of the still part), so one settling box doesn't rebuild a town every frame.
// Task 126c: with `holes` on, a still instance that goes (a person who stood still walks off) leaves a hole at its
// position instead: the still part keeps its positions, the hole is hidden (mask 0) and the part is refitted, not
// built again. It is built again, without holes, when it grows or when holes pass an eighth of it.
//
//     khy::TopLevelSplit split;
//     const auto& r = split.sort(keys);   // each frame
//     r.still[p]: this frame's instance at still position p (kNone at a hole);  r.moving: the rest;
//     r.stillChanged: build it again;  r.hidden: positions that became holes this frame (refit it)
//
// Pure bookkeeping, no GPU, linear in the instances (a 30,000-instance town: about 0.12 ms a frame on the cloud
// machine, where sorting the keys took 4.2): unit-tested in tests/test_top_level_split.cpp.
class TopLevelSplit {
public:
    struct Result {
        std::vector<uint32_t> still;  // instance index at each still position
        std::vector<uint32_t> moving; // instance indices of the moving part, in the order given
        bool stillChanged = false;    // the still part is not the one of the frame before: build it again
        std::vector<uint32_t> hidden; // still positions that became holes this frame (only when !stillChanged)
    };
    static constexpr uint32_t kNone = ~0u;

    uint32_t settleFrames = 30; // frames unchanged before an instance counts as still (KHY_RAY_SPLIT_SETTLE)
    uint32_t promoteAt = 16;    // settled instances that make the still part grow
    bool holes = true;          // a still instance that goes leaves a hole (refit); false: build again (KHY_RAY_SPLIT_REFIT=0)

    // Splits this frame's instances, given as keys in list order (the result lives until the next call).
    const Result& sort(std::span<const uint64_t> keys) {
        const uint32_t n = static_cast<uint32_t>(keys.size());
        // How long each key has been there. Instances come in nearly the same order each frame, so instance i is
        // looked for at i + shift in last frame's list, then a few places either side (one added or taken out
        // earlier in the list moves the shift). One not found there counts as new: it may wait longer to settle,
        // never sits in the still part wrongly. The still position comes the same way, and from the still part's
        // table when that fails, so the still part is exact.
        m_age.assign(n, 0);
        m_pos.assign(n, kNone);
        m_at.assign(m_still.size(), kNone);
        m_taken.assign(n, 0);
        const uint32_t before = static_cast<uint32_t>(m_lastKeys.size());
        m_lastUsed.assign(before, 0);
        int64_t shift = 0;
        uint32_t found = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const uint64_t key = keys[i];
            int64_t j = static_cast<int64_t>(i) + shift;
            // Each of last frame's instances answers once (identical instances pair up one to one).
            auto was = [&](int64_t at) {
                return at >= 0 && at < before && !m_lastUsed[static_cast<size_t>(at)] && m_lastKeys[static_cast<size_t>(at)] == key;
            };
            bool seen = was(j);
            for (int64_t t = 1; !seen && t <= kLookAround; ++t) {
                if (was(j + t)) {
                    j += t;
                    seen = true;
                } else if (was(j - t)) {
                    j -= t;
                    seen = true;
                }
            }
            uint32_t p = kNone;
            if (seen) {
                shift = j - static_cast<int64_t>(i);
                m_lastUsed[static_cast<size_t>(j)] = 1;
                m_age[i] = m_lastAge[static_cast<size_t>(j)] + 1;
                p = m_lastPos[static_cast<size_t>(j)];
                if (p >= m_still.size() || m_at[p] != kNone || m_hole[p] || m_still[p] != key) p = kNone;
            }
            if (p == kNone && !m_still.empty()) {
                const uint32_t* first = m_stillAt.find(key);
                for (uint32_t q = first ? *first : kNone; q != kNone; q = m_nextSame[q])
                    if (m_at[q] == kNone && !m_hole[q]) {
                        p = q;
                        break;
                    }
            }
            if (p != kNone) {
                m_at[p] = i;
                m_pos[i] = p;
                m_taken[i] = 1;
                ++found;
            }
        }
        const uint32_t gone = static_cast<uint32_t>(m_still.size()) - m_holes - found; // positions left this frame
        uint32_t settled = 0;
        for (uint32_t i = 0; i < n; ++i)
            if (!m_taken[i] && m_age[i] >= settleFrames) ++settled;
        const bool grow = settled > 0 && settled >= std::max<uint32_t>(promoteAt, static_cast<uint32_t>(m_still.size() / 8));

        m_result.still.clear();
        m_result.moving.clear();
        m_result.hidden.clear();
        const bool refit = holes && gone > 0 && !grow && (m_holes + gone) * 8 <= m_still.size();
        m_result.stillChanged = (gone > 0 && !refit) || grow;
        if (m_result.stillChanged) {
            // Again: the ones still there, in their old order, then the newly settled ones.
            for (uint32_t i : m_at)
                if (i != kNone) m_result.still.push_back(i);
            for (uint32_t i = 0; i < n; ++i)
                if (!m_taken[i] && m_age[i] >= settleFrames) {
                    m_result.still.push_back(i);
                    m_taken[i] = 1;
                }
            const uint32_t count = static_cast<uint32_t>(m_result.still.size());
            m_still.resize(count);
            m_hole.assign(count, 0);
            m_holes = 0;
            m_nextSame.assign(count, kNone);
            m_stillAt.clear(count);
            for (uint32_t p = count; p-- > 0;) { // backwards: a key's chain starts at its first position
                m_still[p] = keys[m_result.still[p]];
                m_pos[m_result.still[p]] = p;
                auto [first, fresh] = m_stillAt.insert(m_still[p]);
                if (!fresh) m_nextSame[p] = *first;
                *first = p;
            }
        } else {
            for (uint32_t p = 0; refit && p < m_at.size(); ++p)
                if (m_at[p] == kNone && !m_hole[p]) {
                    m_hole[p] = 1;
                    ++m_holes;
                    m_result.hidden.push_back(p);
                }
            m_result.still = m_at;
        }
        for (uint32_t i = 0; i < n; ++i)
            if (!m_taken[i]) m_result.moving.push_back(i);
        m_lastKeys.assign(keys.begin(), keys.end());
        m_lastAge.swap(m_age);
        m_lastPos.swap(m_pos);
        return m_result;
    }

    // Forgets everything (the next frame starts with nothing still).
    void reset() {
        m_still.clear();
        m_hole.clear();
        m_holes = 0;
        m_nextSame.clear();
        m_stillAt.clear(0);
        m_lastKeys.clear();
        m_lastAge.clear();
        m_lastPos.clear();
    }
    // Instances in the still part as last built.
    size_t stillCount() const { return m_still.size(); }
    // Holes in it (hidden positions) since it was last built.
    uint32_t holeCount() const { return m_holes; }

private:
    // Key -> number, open addressing. The keys are hashes already, so their low bits pick the slot. clear() is a
    // stamp bump, not a pass over the slots.
    class Table {
    public:
        // Empties the table, sized for about `count` keys.
        void clear(size_t count) {
            size_t want = 16;
            while (want < count * 2) want *= 2;
            if (want > m_slots.size() || want * 8 < m_slots.size()) {
                m_slots.assign(want, Slot{});
                m_stamp = 0;
            }
            if (++m_stamp == 0) { // wrapped: every old stamp could read as current
                for (Slot& s : m_slots) s.stamp = 0;
                m_stamp = 1;
            }
        }
        // The key's value, or nullptr when the key is not there.
        const uint32_t* find(uint64_t key) const {
            if (m_slots.empty()) return nullptr;
            const size_t mask = m_slots.size() - 1;
            for (size_t i = static_cast<size_t>(key) & mask;; i = (i + 1) & mask) {
                const Slot& s = m_slots[i];
                if (s.stamp != m_stamp) return nullptr;
                if (s.key == key) return &s.value;
            }
        }
        // The key's value and whether it was just added (value 0 then).
        std::pair<uint32_t*, bool> insert(uint64_t key) {
            const size_t mask = m_slots.size() - 1;
            for (size_t i = static_cast<size_t>(key) & mask;; i = (i + 1) & mask) {
                Slot& s = m_slots[i];
                if (s.stamp != m_stamp) {
                    s = { key, 0, m_stamp };
                    return { &s.value, true };
                }
                if (s.key == key) return { &s.value, false };
            }
        }

    private:
        struct Slot { // one 16-byte slot: a probe touches one cache line
            uint64_t key = 0;
            uint32_t value = 0;
            uint32_t stamp = 0;
        };
        std::vector<Slot> m_slots;
        uint32_t m_stamp = 0;
    };

    std::vector<uint64_t> m_still;    // the still part's keys by position
    std::vector<uint32_t> m_nextSame; // the next still position with the same key (identical instances), or kNone
    std::vector<uint8_t> m_hole;      // 1 at a still position whose instance went (hidden until the next build)
    uint32_t m_holes = 0;
    Table m_stillAt;                  // key -> its first still position
    static constexpr int64_t kLookAround = 8; // places either side of the expected one an instance is looked for
    std::vector<uint64_t> m_lastKeys;           // last frame's keys, in its order
    std::vector<uint32_t> m_lastAge, m_lastPos; // last frame's frames unchanged and still position, per instance
    std::vector<uint32_t> m_age, m_pos, m_at;   // this frame's, per instance; the instance at each still position
    std::vector<uint8_t> m_taken, m_lastUsed;
    Result m_result;
};

} // namespace khy
