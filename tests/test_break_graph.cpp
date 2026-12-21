#include "khy/BreakGraph.h"
#include "khy/VoxelTets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace {
// 3 x 1 x 1 cells (18 tets); piece = cell x index: pieces 0 | 1 | 2.
khy::TetMeshData bar(std::vector<uint32_t>& chunk) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * glm::vec3(3, 1, 1));
    std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    khy::TetMeshData m = khy::voxelizeToTets(p, idx, 1.0f, 100).mesh;
    chunk.clear();
    for (const auto& t : m.tets) {
        glm::vec3 c = (m.vertices[t[0]] + m.vertices[t[1]] + m.vertices[t[2]] + m.vertices[t[3]]) * 0.25f;
        chunk.push_back(static_cast<uint32_t>(c.x));
    }
    return m;
}
auto all = [](uint32_t) { return true; };
} // namespace

TEST(BreakGraph, FindsBordersAndOutside) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    size_t border = 0, outside = 0;
    for (uint32_t t = 0; t < g.tetCount(); ++t) {
        border += g.isBorderTet(t);
        outside += g.originalExterior(t) != 0;
    }
    EXPECT_GT(border, 0u);
    EXPECT_LT(border, g.tetCount());
    EXPECT_GT(outside, 0u);
}

TEST(BreakGraph, OnlyOverloadedBordersBreak) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    g.arm(100.0f);
    std::vector<uint32_t> tets(g.tetCount());
    for (uint32_t t = 0; t < tets.size(); ++t) tets[t] = t;
    // Below the threshold: nothing.
    for (uint32_t t : tets) EXPECT_FALSE(g.report(t, 99.0f, all));
    EXPECT_EQ(g.groups(tets, all).size(), 1u);
    // Overload one tet on the 0|1 border only.
    uint32_t hit = UINT32_MAX;
    for (uint32_t t : tets) {
        if (chunk[t] != 0 || !g.isBorderTet(t)) continue;
        hit = t;
        break;
    }
    ASSERT_NE(hit, UINT32_MAX);
    EXPECT_TRUE(g.report(hit, 150.0f, all));
    EXPECT_FALSE(g.report(hit, 150.0f, all)); // already broken: nothing new
    EXPECT_TRUE(g.isBroken(0, 1));
    EXPECT_FALSE(g.isBroken(1, 2));
    auto groups = g.groups(tets, all);
    ASSERT_EQ(groups.size(), 2u); // piece 0 | pieces 1+2 still together
    EXPECT_EQ(chunk[groups[0][0]], 0u);
    EXPECT_EQ(groups[0].size(), 6u);
    EXPECT_EQ(groups[1].size(), 12u);
}

TEST(BreakGraph, StrengthAndRestStressRaiseThresholds) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    std::vector<float> strength(m.tets.size(), 3.0f);
    khy::BreakGraph g(m, chunk, strength);
    std::vector<float> rest(m.tets.size(), 40.0f);
    g.arm(100.0f, rest, 1.25f);
    EXPECT_FLOAT_EQ(g.threshold(0), 350.0f);
}

TEST(BreakGraph, BordersToOtherBodiesAreIgnored) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    g.arm(1.0f);
    // Body = piece 0 alone (already split off): its border tets see no
    // neighbour in the same body, so nothing new breaks.
    auto onlyPiece0 = [&](uint32_t t) { return chunk[t] == 0; };
    for (uint32_t t = 0; t < g.tetCount(); ++t)
        if (chunk[t] == 0) {
            EXPECT_FALSE(g.report(t, 1e9f, onlyPiece0));
        }
    EXPECT_EQ(g.brokenBorderCount(), 0u);
}

// Multiplayer (docs/NETWORKING.md "Breakables"): a host's broken borders,
// applied to a second copy that never saw a stress, give the same pieces.
TEST(BreakGraph, AFollowerGivenTheHostsBordersBreaksTheSame) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph host(m, chunk, {}), client(m, chunk, {});
    host.arm(100.0f);
    std::vector<uint32_t> tets(host.tetCount());
    for (uint32_t t = 0; t < tets.size(); ++t) tets[t] = t;
    for (uint32_t t : tets)
        if (chunk[t] == 2 && host.isBorderTet(t)) host.report(t, 500.0f, all); // the 1|2 border
    const auto borders = host.brokenBorders();
    ASSERT_EQ(borders.size(), 1u);
    EXPECT_EQ(borders[0], std::make_pair(1u, 2u));

    for (const auto& [a, b] : borders) EXPECT_TRUE(client.breakBorder(b, a)); // either order
    EXPECT_FALSE(client.breakBorder(1, 2)) << "already broken";
    EXPECT_EQ(client.brokenBorders(), borders);
    EXPECT_EQ(client.groups(tets, all), host.groups(tets, all));
}

TEST(BreakGraph, BordersThatDontExistCantBeBroken) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    EXPECT_FALSE(g.breakBorder(0, 2)) << "pieces 0 and 2 don't touch";
    EXPECT_FALSE(g.breakBorder(1, 1));
    EXPECT_FALSE(g.breakBorder(7, 9000)) << "no such pieces (a message from a stranger)";
    EXPECT_EQ(g.brokenBorderCount(), 0u);
    EXPECT_TRUE(g.breakBorder(0, 1));
    EXPECT_EQ(g.brokenBorderCount(), 1u);
}

// Task 188b: hits add up. A round that doesn't overload a border still
// leaves it weaker; enough rounds on the spot break it on their own.
TEST(BreakGraph, WearAddsUpBetweenHits) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    g.arm(100.0f);
    uint32_t hit = UINT32_MAX, inner = UINT32_MAX;
    for (uint32_t t = 0; t < g.tetCount(); ++t) {
        if (chunk[t] == 0 && g.isBorderTet(t) && hit == UINT32_MAX) hit = t;
        if (!g.isBorderTet(t) && inner == UINT32_MAX) inner = t;
    }
    ASSERT_NE(hit, UINT32_MAX);
    // A stress under the threshold: nothing, as new.
    EXPECT_FALSE(g.report(hit, 70.0f, all));
    // Two hits of 0.35 each: worn 0.7, the same stress now breaks it.
    EXPECT_FALSE(g.wear(hit, 0.35f, all));
    EXPECT_FALSE(g.wear(hit, 0.35f, all));
    EXPECT_NEAR(g.worn(hit), 0.7f, 1e-6f);
    EXPECT_FALSE(g.isBroken(0, 1));
    EXPECT_TRUE(g.report(hit, 70.0f, all));
    EXPECT_TRUE(g.isBroken(0, 1));
    EXPECT_FALSE(g.isBroken(1, 2));
    // Arming again (settle-then-arm) keeps the wear.
    g.arm(100.0f);
    EXPECT_NEAR(g.worn(hit), 0.7f, 1e-6f);
    // A tet inside a piece has no border to wear.
    if (inner != UINT32_MAX) {
        EXPECT_FALSE(g.wear(inner, 1.0f, all));
        EXPECT_EQ(g.worn(inner), 0.0f);
    }
}

TEST(BreakGraph, FullyWornBreaksWithNoStressAtAll) {
    std::vector<uint32_t> chunk;
    khy::TetMeshData m = bar(chunk);
    khy::BreakGraph g(m, chunk, {});
    g.arm(1e9f); // nothing a load could reach
    uint32_t hit = UINT32_MAX;
    for (uint32_t t = 0; t < g.tetCount(); ++t)
        if (chunk[t] == 2 && g.isBorderTet(t)) { hit = t; break; }
    ASSERT_NE(hit, UINT32_MAX);
    EXPECT_FALSE(g.wear(hit, 0.6f, all));
    EXPECT_TRUE(g.wear(hit, 0.6f, all)); // the 2nd round wears it through
    EXPECT_EQ(g.worn(hit), 1.0f);        // capped
    EXPECT_TRUE(g.isBroken(1, 2));
    EXPECT_FALSE(g.wear(hit, 0.6f, all)); // already broken: nothing new
}

// G245: a step splits at most `limit` parts, the longest-waiting first; a part that waited gets in before a new one, so a
// big break spreads over a few steps and nothing waits for ever.
TEST(BreakGraph, SplitsThisStepTakesTheLongestWaitingFirstUpToTheLimit) {
    EXPECT_EQ(khy::splitsThisStep({ 0, 0, 0, 0, 0 }, 2), (std::vector<size_t>{ 0, 1 }));
    EXPECT_EQ(khy::splitsThisStep({ 0, 0, 0, 0, 0 }, 0), (std::vector<size_t>{ 0, 1, 2, 3, 4 })); // no limit
    EXPECT_EQ(khy::splitsThisStep({ 0, 2, 1, 2 }, 3), (std::vector<size_t>{ 1, 3, 2 }));          // ties keep their order
    EXPECT_TRUE(khy::splitsThisStep({}, 2).empty());
    // Five panes breaking in the same step, two a step: every one has split by the third step.
    std::vector<int> waited(5, 0);
    std::vector<bool> done(5, false);
    int steps = 0;
    while (std::find(done.begin(), done.end(), false) != done.end()) {
        ++steps;
        std::vector<int> due;
        std::vector<size_t> who;
        for (size_t i = 0; i < done.size(); ++i)
            if (!done[i]) due.push_back(waited[i]), who.push_back(i);
        std::vector<bool> now(due.size(), false);
        for (size_t k : khy::splitsThisStep(due, 2)) { now[k] = true; done[who[k]] = true; }
        for (size_t k = 0; k < due.size(); ++k)
            if (!now[k]) ++waited[who[k]];
        ASSERT_LE(steps, 5);
    }
    EXPECT_EQ(steps, 3);
}
