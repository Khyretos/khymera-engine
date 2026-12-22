#include "khy/TopLevelSplit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <vector>

using khy::TopLevelSplit;

namespace {

// The keys each part holds, sorted (positions in the still part keep their own order: checked apart).
std::vector<uint64_t> keysOf(const std::vector<uint32_t>& indices, const std::vector<uint64_t>& keys) {
    std::vector<uint64_t> out;
    out.reserve(indices.size());
    for (uint32_t i : indices) out.push_back(keys[i]);
    std::sort(out.begin(), out.end());
    return out;
}

// Every instance in exactly one part.
void expectEachOnce(const TopLevelSplit::Result& r, size_t n) {
    std::vector<int> seen(n, 0);
    for (uint32_t i : r.still) {
        if (i == TopLevelSplit::kNone) continue; // a hole (126c)
        ASSERT_LT(i, n);
        ++seen[i];
    }
    for (uint32_t i : r.moving) {
        ASSERT_LT(i, n);
        ++seen[i];
    }
    for (size_t i = 0; i < n; ++i) EXPECT_EQ(seen[i], 1) << "instance " << i;
}

} // namespace

// G126: a town that stands still goes into the still part once, after it settled, and is not built again.
TEST(TopLevelSplit, AStillTownIsBuiltOnceAfterItSettles) {
    TopLevelSplit split;
    split.settleFrames = 3;
    std::vector<uint64_t> keys(100);
    std::iota(keys.begin(), keys.end(), 1000u);
    int built = 0;
    for (int frame = 0; frame < 10; ++frame) {
        const TopLevelSplit::Result& r = split.sort(keys);
        expectEachOnce(r, keys.size());
        if (r.stillChanged) ++built;
        if (frame < 3) {
            EXPECT_TRUE(r.still.empty()) << frame; // not settled yet: all moving
            EXPECT_EQ(r.moving.size(), 100u);
        } else {
            EXPECT_EQ(r.still.size(), 100u) << frame;
            EXPECT_TRUE(r.moving.empty());
        }
    }
    EXPECT_EQ(built, 1);
}

// Moving people beside still houses: only the people are in the moving part, every frame.
TEST(TopLevelSplit, MovingInstancesStayInTheMovingPart) {
    TopLevelSplit split;
    split.settleFrames = 2;
    split.promoteAt = 1;
    for (int frame = 0; frame < 8; ++frame) {
        std::vector<uint64_t> keys;
        keys.reserve(25);
        for (uint64_t h = 0; h < 20; ++h) keys.push_back(h);                               // houses
        for (uint64_t p = 0; p < 5; ++p) keys.push_back(1000000 + 1000 * p + uint64_t(frame)); // people: a new key each frame
        const TopLevelSplit::Result& r = split.sort(keys);
        expectEachOnce(r, keys.size());
        if (frame >= 2) {
            std::vector<uint64_t> houses(20);
            std::iota(houses.begin(), houses.end(), 0u);
            EXPECT_EQ(keysOf(r.still, keys), houses) << frame;
            EXPECT_EQ(r.moving.size(), 5u);
            EXPECT_EQ(r.stillChanged, frame == 2) << frame; // built when the houses settled, then kept
        }
    }
}

// A still instance that moves (or goes) makes the still part again from the ones left, in their old order.
TEST(TopLevelSplit, AStillInstanceThatMovesRebuildsTheStillPartWithoutIt) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 1;
    std::vector<uint64_t> keys = { 10, 20, 30, 40 };
    split.sort(keys);
    const TopLevelSplit::Result& settled = split.sort(keys);
    ASSERT_EQ(settled.still.size(), 4u);
    std::vector<uint64_t> order = { keys[settled.still[0]], keys[settled.still[1]], keys[settled.still[2]], keys[settled.still[3]] };
    // The third one moves: new key. Same frame order otherwise, shuffled to show positions follow keys, not indices.
    std::vector<uint64_t> next = { 40, 31, 10, 20 };
    const TopLevelSplit::Result& r = split.sort(next);
    expectEachOnce(r, next.size());
    EXPECT_TRUE(r.stillChanged);
    ASSERT_EQ(r.still.size(), 3u);
    std::vector<uint64_t> kept;
    for (uint64_t k : order)
        if (k != 30) kept.push_back(k);
    for (size_t p = 0; p < 3; ++p) EXPECT_EQ(next[r.still[p]], kept[p]) << p; // the old order, 30 left out
    ASSERT_EQ(r.moving.size(), 1u);
    EXPECT_EQ(next[r.moving[0]], 31u);
}

// Between rebuilds a still instance keeps its position, wherever it is in this frame's list.
TEST(TopLevelSplit, PositionsFollowTheKeysNotTheListOrder) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 1;
    std::vector<uint64_t> keys = { 1, 2, 3, 4, 5 };
    split.sort(keys);
    const TopLevelSplit::Result& first = split.sort(keys);
    ASSERT_TRUE(first.stillChanged);
    std::vector<uint64_t> byPosition;
    byPosition.reserve(first.still.size());
    for (uint32_t i : first.still) byPosition.push_back(keys[i]);
    std::vector<uint64_t> reversed(keys.rbegin(), keys.rend());
    const TopLevelSplit::Result& r = split.sort(reversed);
    EXPECT_FALSE(r.stillChanged);
    ASSERT_EQ(r.still.size(), 5u);
    for (size_t p = 0; p < 5; ++p) EXPECT_EQ(reversed[r.still[p]], byPosition[p]) << p;
    EXPECT_TRUE(r.moving.empty());
}

// Identical instances (same key twice) each take one place; a third copy is moving until it settles.
TEST(TopLevelSplit, IdenticalInstancesEachTakeAPlace) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 1;
    std::vector<uint64_t> keys = { 7, 7, 8 };
    split.sort(keys);
    const TopLevelSplit::Result& r1 = split.sort(keys);
    expectEachOnce(r1, keys.size());
    EXPECT_EQ(r1.still.size(), 3u);
    keys.push_back(7);
    const TopLevelSplit::Result& r2 = split.sort(keys);
    expectEachOnce(r2, keys.size());
    EXPECT_FALSE(r2.stillChanged);
    EXPECT_EQ(r2.still.size(), 3u);
    ASSERT_EQ(r2.moving.size(), 1u);
}

// A few settled newcomers wait until there are promoteAt of them (or an eighth of the still part).
TEST(TopLevelSplit, FewNewcomersDoNotRebuildABigStillPart) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 16;
    std::vector<uint64_t> keys(400);
    std::iota(keys.begin(), keys.end(), 0u);
    split.sort(keys);
    ASSERT_TRUE(split.sort(keys).stillChanged);
    for (uint64_t extra = 0; extra < 49; ++extra) keys.push_back(100000 + extra); // 49 < 400 / 8
    split.sort(keys);
    const TopLevelSplit::Result& r = split.sort(keys); // the 49 have settled
    EXPECT_FALSE(r.stillChanged);
    EXPECT_EQ(r.moving.size(), 49u);
    keys.push_back(200000); // 50 = 400 / 8: they join
    split.sort(keys);
    split.sort(keys);
    EXPECT_EQ(split.stillCount(), 450u);
}

// reset() forgets the still part.
TEST(TopLevelSplit, ResetStartsAgain) {
    TopLevelSplit split;
    split.settleFrames = 0;
    split.promoteAt = 1;
    const std::vector<uint64_t> keys = { 1, 2, 3 };
    EXPECT_TRUE(split.sort(keys).stillChanged);
    EXPECT_EQ(split.stillCount(), 3u);
    split.reset();
    EXPECT_EQ(split.stillCount(), 0u);
    const TopLevelSplit::Result& r = split.sort(keys);
    EXPECT_TRUE(r.stillChanged);
    EXPECT_EQ(r.still.size(), 3u);
}

// One instance added at the front moves every other one a place on: the still part keeps them all, unbuilt.
TEST(TopLevelSplit, AnInstanceAddedAtTheFrontKeepsTheRestStill) {
    TopLevelSplit split;
    split.settleFrames = 2;
    std::vector<uint64_t> keys(200);
    std::iota(keys.begin(), keys.end(), 5000u);
    for (int frame = 0; frame < 4; ++frame) split.sort(keys);
    ASSERT_EQ(split.stillCount(), 200u);
    keys.insert(keys.begin(), 1u);
    for (int frame = 0; frame < 3; ++frame) {
        const TopLevelSplit::Result& r = split.sort(keys);
        expectEachOnce(r, keys.size());
        EXPECT_FALSE(r.stillChanged) << frame; // 1 settled newcomer < promoteAt
        EXPECT_EQ(r.still.size(), 200u);
        ASSERT_EQ(r.moving.size(), 1u);
        EXPECT_EQ(r.moving[0], 0u);
    }
}

// Many moving instances taken out ahead of the still ones (further than the look-around): the still part's table
// still finds every still instance, so it is not built again.
TEST(TopLevelSplit, ManyInstancesTakenOutAheadDoNotRebuildTheStillPart) {
    TopLevelSplit split;
    split.settleFrames = 2;
    std::vector<uint64_t> still(300);
    std::iota(still.begin(), still.end(), 9000u);
    uint64_t next = 1;
    auto frameKeys = [&](size_t movers) {
        std::vector<uint64_t> keys;
        keys.reserve(movers + still.size());
        for (size_t m = 0; m < movers; ++m) keys.push_back(next++); // a new key every frame: moving
        keys.insert(keys.end(), still.begin(), still.end());
        return keys;
    };
    for (int frame = 0; frame < 4; ++frame) split.sort(frameKeys(40));
    ASSERT_EQ(split.stillCount(), 300u);
    const std::vector<uint64_t> keys = frameKeys(0);
    const TopLevelSplit::Result& r = split.sort(keys);
    expectEachOnce(r, keys.size());
    EXPECT_FALSE(r.stillChanged);
    EXPECT_EQ(r.still.size(), 300u);
    for (size_t p = 0; p < r.still.size(); ++p) EXPECT_EQ(keys[r.still[p]], 9000u + p) << p;
}

// A long shuffled run: every frame each instance is in one part, a still position always holds the key it was
// built with, and the still part is rebuilt only when one of its keys went missing or enough settled.
TEST(TopLevelSplit, ARandomRunKeepsTheStillPartExact) {
  for (const bool holes : { true, false }) {
    SCOPED_TRACE(holes ? "holes" : "no holes");
    TopLevelSplit split;
    split.holes = holes;
    split.settleFrames = 3;
    split.promoteAt = 4;
    uint64_t seed = 12345;
    auto random = [&] {
        seed ^= seed << 13;
        seed ^= seed >> 7;
        seed ^= seed << 17;
        return seed;
    };
    std::vector<uint64_t> keys(500);
    for (uint64_t& k : keys) k = random() % 2000; // some identical keys too
    std::vector<uint64_t> built; // the still part's keys by position, as last built
    std::vector<char> hole;      // positions hidden since then
    int refits = 0;
    for (int frame = 0; frame < 300; ++frame) {
        for (int c = 0; c < 6; ++c) keys[random() % keys.size()] = random() % 2000; // a few change
        if (frame % 50 == 25) keys.erase(keys.begin() + static_cast<std::ptrdiff_t>(random() % 20), keys.begin() + 20); // some leave at the front
        if (frame % 50 == 40) keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(random() % 100), 30, random() % 2000);
        const TopLevelSplit::Result& r = split.sort(keys);
        expectEachOnce(r, keys.size());
        if (r.stillChanged) {
            ASSERT_TRUE(r.hidden.empty());
            built.clear();
            for (uint32_t i : r.still) built.push_back(keys[i]);
            hole.assign(built.size(), 0);
        }
        for (uint32_t p : r.hidden) {
            ASSERT_LT(p, hole.size());
            ASSERT_FALSE(hole[p]) << "a hole is hidden once";
            hole[p] = 1;
        }
        refits += r.hidden.empty() ? 0 : 1;
        ASSERT_EQ(r.still.size(), built.size()) << frame;
        for (size_t p = 0; p < built.size(); ++p) {
            if (hole[p]) {
                ASSERT_EQ(r.still[p], TopLevelSplit::kNone) << "frame " << frame << " position " << p;
            } else {
                ASSERT_EQ(keys[r.still[p]], built[p]) << "frame " << frame << " position " << p;
            }
        }
        ASSERT_EQ(split.stillCount(), built.size());
        ASSERT_EQ(split.holeCount(), static_cast<uint32_t>(std::count(hole.begin(), hole.end(), 1)));
        ASSERT_LE(split.holeCount() * 8, split.stillCount());
    }
    EXPECT_GT(built.size(), 300u); // most of them settled
    if (holes) EXPECT_GT(refits, 50);
    else EXPECT_EQ(refits, 0);
  }
}

// 126c: a still instance that goes (a person who stood still walks off) leaves a hole: the still part is refitted
// with that position hidden, the rest keep their places, and the one that went is in the moving part.
TEST(TopLevelSplit, AStillInstanceThatGoesLeavesAHoleTheRestKeepTheirPlaces) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 1;
    std::vector<uint64_t> keys(100);
    std::iota(keys.begin(), keys.end(), 1000);
    split.sort(keys);
    const std::vector<uint32_t> before = split.sort(keys).still;
    ASSERT_EQ(before.size(), 100u);
    keys[37] = 5; // walks off
    const TopLevelSplit::Result& r = split.sort(keys);
    expectEachOnce(r, keys.size());
    EXPECT_FALSE(r.stillChanged);
    ASSERT_EQ(r.hidden.size(), 1u);
    const uint32_t p = r.hidden[0];
    EXPECT_EQ(before[p], 37u);
    EXPECT_EQ(r.still[p], TopLevelSplit::kNone);
    for (uint32_t q = 0; q < 100; ++q)
        if (q != p) {
            EXPECT_EQ(r.still[q], before[q]) << q;
        }
    ASSERT_EQ(r.moving.size(), 1u);
    EXPECT_EQ(r.moving[0], 37u);
    EXPECT_EQ(split.holeCount(), 1u);
    // The next frame the hole is still a hole, hidden already: nothing to do.
    const TopLevelSplit::Result& again = split.sort(keys);
    EXPECT_FALSE(again.stillChanged);
    EXPECT_TRUE(again.hidden.empty());
    EXPECT_EQ(again.still[p], TopLevelSplit::kNone);
}

// The one that went coming back exactly as it was does not slip into its hole: it is in the moving part until the
// still part is built again.
TEST(TopLevelSplit, AHoleIsNotFilledByTheSameInstanceComingBack) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 64; // all 64 at once, then no growth from one newcomer
    std::vector<uint64_t> keys(64);
    std::iota(keys.begin(), keys.end(), 1);
    split.sort(keys);
    split.sort(keys);
    ASSERT_EQ(split.stillCount(), 64u);
    keys[3] = 999;
    const uint32_t p = split.sort(keys).hidden.at(0);
    keys[3] = 4; // back where it stood
    const TopLevelSplit::Result& r = split.sort(keys);
    expectEachOnce(r, keys.size());
    EXPECT_FALSE(r.stillChanged);
    EXPECT_EQ(r.still[p], TopLevelSplit::kNone);
    EXPECT_NE(std::find(r.moving.begin(), r.moving.end(), 3u), r.moving.end());
}

// Holes are allowed up to an eighth of the still part; past that it is built again, without holes.
TEST(TopLevelSplit, HolesPastAnEighthBuildTheStillPartAgain) {
    TopLevelSplit split;
    split.settleFrames = 1;
    split.promoteAt = 16; // all 16 at once, then no growth from two newcomers
    std::vector<uint64_t> keys(16);
    std::iota(keys.begin(), keys.end(), 1);
    split.sort(keys);
    split.sort(keys);
    keys[0] = 100;
    keys[1] = 101;
    const TopLevelSplit::Result& two = split.sort(keys); // 2 of 16: an eighth
    EXPECT_FALSE(two.stillChanged);
    EXPECT_EQ(two.hidden.size(), 2u);
    keys[2] = 102;
    const TopLevelSplit::Result& three = split.sort(keys); // 3 of 16: past it
    expectEachOnce(three, keys.size());
    EXPECT_TRUE(three.stillChanged);
    EXPECT_TRUE(three.hidden.empty());
    EXPECT_EQ(three.still.size(), 15u); // the 13 left, then 100 and 101, settled by now (102 is new)
    EXPECT_EQ(split.holeCount(), 0u);
}

// holes = false (KHY_RAY_SPLIT_REFIT=0): a still instance that goes builds the still part again, as before 126c.
TEST(TopLevelSplit, WithoutHolesAnInstanceThatGoesBuildsItAgain) {
    TopLevelSplit split;
    split.holes = false;
    split.settleFrames = 1;
    split.promoteAt = 1;
    std::vector<uint64_t> keys(100);
    std::iota(keys.begin(), keys.end(), 1);
    split.sort(keys);
    split.sort(keys);
    keys[50] = 7;
    const TopLevelSplit::Result& r = split.sort(keys);
    EXPECT_TRUE(r.stillChanged);
    EXPECT_TRUE(r.hidden.empty());
    EXPECT_EQ(r.still.size(), 99u);
}
