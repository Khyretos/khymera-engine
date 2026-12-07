#include "khy/GpuCulling.h"
#include "khy/Picking.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <utility>
#include <vector>

// docs/OPTIMIZATION.md #58. The GPU part runs in the demos (same picture as
// the CPU path, checked with the speed-bench scale scene); here: the slots'
// bookkeeping, and the layout engine/shaders/gpu_cull.comp writes by, run on the
// CPU step for step.

namespace {

using khy::GpuCullSlot;
using khy::GpuCullSlots;

TEST(GpuCulling, SlotsAreReusedWithANewSerial) {
    GpuCullSlots s;
    const uint32_t a = s.allocate(), b = s.allocate();
    EXPECT_EQ(a, 0u);
    EXPECT_EQ(b, 1u);
    const uint32_t serialA = s.at(a).info.z;
    EXPECT_NE(serialA, 0u); // 0 is what a zeroed GPU buffer holds
    s.at(a).info.y = khy::kGpuCullDrawn;
    s.release(a);
    EXPECT_EQ(s.at(a).info.y, 0u) << "a released slot is no longer drawn";
    const uint32_t c = s.allocate();
    EXPECT_EQ(c, a);
    EXPECT_NE(s.at(c).info.z, serialA) << "the new owner must not inherit the old one's level of detail";
    EXPECT_EQ(s.size(), 2u);
}

TEST(GpuCulling, EachChangedSlotIsSentOnce) {
    GpuCullSlots s;
    for (int i = 0; i < 5; ++i) s.allocate();
    EXPECT_EQ(s.dirty().size(), 5u);
    s.clearDirty();
    s.markDirty(3);
    s.markDirty(3);
    s.markDirty(1);
    s.markDirty(99); // not a slot
    EXPECT_EQ(s.dirty(), (std::vector<uint32_t>{ 3, 1 }));
    s.clearDirty();
    EXPECT_TRUE(s.dirty().empty());
    s.markAllDirty();
    EXPECT_EQ(s.dirty().size(), 5u);
}

// gpu_cull.comp on the CPU: count (mode 1), write (2) and commands (3).
struct Emulated {
    std::vector<uint32_t> counts;                      // pass, group, level
    std::vector<uint32_t> list;                        // instance list: slot per entry, ~0 unused
    std::vector<std::pair<uint32_t, uint32_t>> draws;  // per pass and draw: first, count
};

Emulated emulate(const GpuCullSlots& s, const std::vector<glm::uvec2>& groups, uint32_t levels, uint32_t capacity,
                 const std::vector<uint32_t>& drawGroupLevel, const std::vector<khy::Frustum>& passes, const std::vector<uint32_t>& lodOf) {
    const uint32_t G = static_cast<uint32_t>(groups.size()), P = static_cast<uint32_t>(passes.size());
    Emulated e;
    e.counts.assign(static_cast<size_t>(P) * G * levels, 0);
    e.list.assign(static_cast<size_t>(P) * capacity, ~0u);
    std::vector<uint32_t> cursors(e.counts.size(), 0);
    auto startOf = [&](uint32_t pass, uint32_t g, uint32_t level) {
        uint32_t at = pass * capacity + groups[g].x;
        for (uint32_t k = 0; k < level; ++k) at += e.counts[pass * G * levels + g * levels + k];
        return at;
    };
    for (int mode = 1; mode <= 2; ++mode)
        for (uint32_t p = 0; p < P; ++p)
            for (uint32_t i = 0; i < s.size(); ++i) {
                const GpuCullSlot& slot = s.at(i);
                if (!(slot.info.y & khy::kGpuCullDrawn)) continue;
                if (!passes[p].intersectsAabb(glm::vec3(slot.lo), glm::vec3(slot.hi))) continue;
                const uint32_t gl = slot.info.x * levels + lodOf[i];
                if (mode == 1) {
                    ++e.counts[p * G * levels + gl];
                } else {
                    const uint32_t at = startOf(p, slot.info.x, lodOf[i]) + cursors[p * G * levels + gl]++;
                    EXPECT_EQ(e.list[at], ~0u) << "two copies written to one place";
                    e.list[at] = i;
                }
            }
    for (uint32_t p = 0; p < P; ++p)
        for (uint32_t gl : drawGroupLevel) e.draws.push_back({ startOf(p, gl / levels, gl % levels), e.counts[p * G * levels + gl] });
    return e;
}

TEST(GpuCulling, EveryVisibleCopyIsDrawnOnceByItsGroupAndLevel) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> pos(-60.0f, 60.0f);
    constexpr uint32_t kGroups = 9, kLevels = 3;
    GpuCullSlots s;
    std::vector<uint32_t> groupOf, members(kGroups, 0), lodOf;
    for (int i = 0; i < 3000; ++i) {
        const uint32_t slot = s.allocate();
        GpuCullSlot& c = s.at(slot);
        const uint32_t g = rng() % kGroups;
        const glm::vec3 p(pos(rng), 0.0f, pos(rng));
        c.lo = glm::vec4(p - glm::vec3(0.5f), 0.0f);
        c.hi = glm::vec4(p + glm::vec3(0.5f), 0.0f);
        c.info = glm::uvec4(g, rng() % 5 ? khy::kGpuCullDrawn : 0u, c.info.z, 0u); // some hidden
        ++members[g];
        lodOf.push_back(rng() % kLevels);
    }
    // A few freed: their places stay, not drawn.
    for (uint32_t i = 0; i < 3000; i += 97) s.release(i);
    std::vector<glm::uvec2> groups(kGroups);
    uint32_t base = 0;
    for (uint32_t g = 0; g < kGroups; ++g) {
        groups[g] = glm::uvec2(base, kLevels);
        base += members[g];
    }
    std::vector<uint32_t> draws;
    for (uint32_t g = 0; g < kGroups; ++g)
        for (uint32_t l = 0; l < kLevels; ++l) draws.push_back(g * kLevels + l);
    const glm::mat4 proj = glm::perspective(glm::radians(60.0f), 1.6f, 0.1f, 200.0f);
    std::vector<khy::Frustum> passes = {
        khy::Frustum::fromViewProj(proj * glm::lookAt(glm::vec3(0, 20, 0), glm::vec3(30, 0, 10), glm::vec3(0, 1, 0))),
        khy::Frustum::fromViewProj(glm::ortho(-20.0f, 20.0f, -20.0f, 20.0f, -100.0f, 100.0f) *
                                   glm::lookAt(glm::vec3(0, 50, 0), glm::vec3(0), glm::vec3(0, 0, 1))),
    };
    const Emulated e = emulate(s, groups, kLevels, base, draws, passes, lodOf);
    for (uint32_t p = 0; p < passes.size(); ++p) {
        // What the CPU path would draw: shown copies in view, by group and level.
        std::map<uint32_t, std::set<uint32_t>> want, got;
        for (uint32_t i = 0; i < s.size(); ++i) {
            const GpuCullSlot& c = s.at(i);
            if ((c.info.y & khy::kGpuCullDrawn) && passes[p].intersectsAabb(glm::vec3(c.lo), glm::vec3(c.hi)))
                want[c.info.x * kLevels + lodOf[i]].insert(i);
        }
        size_t seen = 0;
        for (size_t d = 0; d < draws.size(); ++d) {
            const auto [first, count] = e.draws[p * draws.size() + d];
            // A draw stays inside its group's room in this pass.
            const uint32_t g = draws[d] / kLevels;
            EXPECT_GE(first, p * base + groups[g].x);
            EXPECT_LE(first + count, p * base + groups[g].x + members[g]);
            for (uint32_t k = 0; k < count; ++k) got[draws[d]].insert(e.list[first + k]);
            seen += count;
        }
        EXPECT_EQ(got, want) << "pass " << p;
        size_t total = 0;
        for (const auto& [gl, set] : want) total += set.size();
        EXPECT_EQ(seen, total) << "pass " << p << ": a copy drawn twice";
        EXPECT_GT(total, 50u) << "the test should see a good part of the field";
    }
}

// PF6: a far cascade's casters one or two levels coarser: the level a copy lands on is never past the group's last, and is always one
// the culling's skip test expects (else the draw would be skipped and the shadow vanish).
TEST(GpuCulling, ACoarserShadowLevelIsAlwaysAnExpectedOne) {
    for (uint32_t levels = 1; levels <= 8; ++levels)
        for (uint32_t bias = 0; bias <= 4; ++bias)
            for (uint32_t mask = 1; mask < (1u << levels); ++mask)
                for (uint32_t l = 0; l < levels; ++l) {
                    if (!((mask >> l) & 1u)) continue;
                    const uint32_t at = khy::gpuCullShadowLevel(l, bias, levels);
                    EXPECT_LT(at, levels);
                    EXPECT_GE(at, l);
                    EXPECT_LE(at, l + bias);
                    EXPECT_TRUE((khy::gpuCullPossibleLevels(mask, bias) >> at) & 1u) << "levels " << levels << " bias " << bias << " level " << l;
                }
    EXPECT_EQ(khy::gpuCullShadowLevel(0, 1, 1), 0u) << "a model without levels stays at 0";
    EXPECT_EQ(khy::gpuCullShadowLevel(2, 1, 4), 3u);
    EXPECT_EQ(khy::gpuCullShadowLevel(3, 1, 4), 3u);
}

} // namespace
