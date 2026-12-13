// khy::StressSolver: weight through bonds to anchors (structural collapse).
#include "khy/StressSolver.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr float kG = 9.81f;

khy::StressSolver::Bond bond(uint32_t a, uint32_t b, glm::vec3 centre, glm::vec3 normal, float area) {
    khy::StressSolver::Bond x;
    x.a = a;
    x.b = b;
    x.centre = centre;
    x.normal = normal;
    x.area = area;
    return x;
}

// A column: node 0 is the anchor (the ground), then `n` stone blocks of
// `mass` kg stacked 1 m apart, joined by 1 m^2 bonds.
khy::StressSolver column(int n, float mass) {
    khy::StressSolver s;
    s.nodes.push_back({ glm::vec3(0.0f), 0.0f, 1.0f, true });
    for (int i = 1; i <= n; ++i) s.nodes.push_back({ glm::vec3(0.0f, float(i), 0.0f), mass, 1.0f, false });
    for (int i = 0; i < n; ++i) s.bonds.push_back(bond(uint32_t(i), uint32_t(i + 1), glm::vec3(0.0f, float(i) + 0.5f, 0.0f), glm::vec3(0, 1, 0), 1.0f));
    s.prepare();
    return s;
}

// A beam sticking out sideways from an anchor (a balcony): n blocks along +x.
khy::StressSolver cantilever(int n, float mass, float area) {
    khy::StressSolver s;
    s.nodes.push_back({ glm::vec3(0.0f), 0.0f, 1.0f, true });
    for (int i = 1; i <= n; ++i) s.nodes.push_back({ glm::vec3(float(i), 0.0f, 0.0f), mass, 1.0f, false });
    for (int i = 0; i < n; ++i) s.bonds.push_back(bond(uint32_t(i), uint32_t(i + 1), glm::vec3(float(i) + 0.5f, 0.0f, 0.0f), glm::vec3(1, 0, 0), area));
    s.prepare();
    return s;
}

} // namespace

TEST(StressSolver, AColumnCarriesTheWeightAboveEachJoint) {
    khy::StressSolver s = column(10, 100.0f);
    const khy::StressSolver::Result r = s.solve(200);
    ASSERT_TRUE(r.converged) << "residual " << r.residual << " after " << r.iterations;
    for (int i = 0; i < 10; ++i) {
        // Bond i holds up the 10 - i blocks above it: pressed, nothing sideways, no bending.
        const float above = float(10 - i) * 100.0f * kG;
        EXPECT_NEAR(glm::dot(s.bonds[size_t(i)].force, glm::vec3(0, 1, 0)), above, above * 0.01f) << "bond " << i;
        const khy::StressSolver::Load l = s.load(uint32_t(i));
        EXPECT_NEAR(l.compression, above, above * 0.01f); // 1 m^2: Pa = N
        EXPECT_LT(l.tension, above * 0.01f);
        EXPECT_LT(l.shear, above * 0.01f);
    }
}

TEST(StressSolver, ABalconyBendsMostAtItsRoot) {
    khy::StressSolver s = cantilever(4, 100.0f, 0.25f);
    ASSERT_TRUE(s.solve(200).converged);
    // Root: holds all 4 blocks up (shear) and their moment about it, sum m g (x - 0.5).
    const float w = 100.0f * kG;
    EXPECT_NEAR(s.bonds[0].force.y, 4.0f * w, 4.0f * w * 0.01f);
    const float moment = w * (0.5f + 1.5f + 2.5f + 3.5f);
    EXPECT_NEAR(glm::length(s.bonds[0].torque), moment, moment * 0.02f);
    // The stretched side of the bend is worst at the root and least at the tip.
    float last = 1e30f;
    for (uint32_t i = 0; i < 4; ++i) {
        const float t = s.load(i).tension;
        EXPECT_LT(t, last) << "bond " << i;
        last = t;
    }
    // Real stone (1 MPa in tension) holds a 4 m balcony of 0.5 m blocks; at
    // a tenth of that it snaps at the root first.
    for (auto& b : s.bonds) b.limits.tension = 0.1e6f;
    const std::vector<uint32_t> over = s.overloaded(8);
    ASSERT_FALSE(over.empty());
    EXPECT_EQ(over.front(), 0u);
}

TEST(StressSolver, APartWithNoPathToAnAnchorCarriesNothing) {
    khy::StressSolver s = column(3, 50.0f);
    // Cut the column above the first block: the top two just fall together.
    s.bonds[1].broken = true;
    s.prepare();
    ASSERT_TRUE(s.solve(100).converged);
    EXPECT_NEAR(s.bonds[0].force.y, 50.0f * kG, 0.5f);
    EXPECT_NEAR(glm::length(s.bonds[2].force), 0.0f, 1e-3f);
    const std::vector<uint8_t> on = s.supported();
    EXPECT_EQ(on, (std::vector<uint8_t>{ 1, 1, 0, 0 }));
}

TEST(StressSolver, ASlabOnTwoPillarsSharesItsWeightAndShiftsItWhenOneGoes) {
    // Two pillars (anchored feet at x = -1 and x = 1), a slab of three
    // blocks on top: the middle one rests on the outer two.
    khy::StressSolver s;
    s.nodes = { { { -1, 0, 0 }, 0, 1, true }, { { 1, 0, 0 }, 0, 1, true }, { { -1, 1, 0 }, 200, 1, false }, { { 1, 1, 0 }, 200, 1, false },
                { { -1, 2, 0 }, 300, 1, false }, { { 0, 2, 0 }, 300, 1, false }, { { 1, 2, 0 }, 300, 1, false } };
    const glm::vec3 up(0, 1, 0), right(1, 0, 0);
    s.bonds = { bond(0, 2, { -1, 0.5f, 0 }, up, 0.25f), bond(1, 3, { 1, 0.5f, 0 }, up, 0.25f),     bond(2, 4, { -1, 1.5f, 0 }, up, 0.25f),
                bond(3, 6, { 1, 1.5f, 0 }, up, 0.25f), bond(4, 5, { -0.5f, 2, 0 }, right, 0.5f), bond(5, 6, { 0.5f, 2, 0 }, right, 0.5f) };
    s.prepare();
    ASSERT_TRUE(s.solve(300).converged);
    const float total = (2 * 200 + 3 * 300) * kG;
    // Symmetric: each pillar foot takes half.
    EXPECT_NEAR(s.bonds[0].force.y, total * 0.5f, total * 0.01f);
    EXPECT_NEAR(s.bonds[1].force.y, total * 0.5f, total * 0.01f);
    const float before = s.load(3).ratio;
    // The left pillar's top joint gives: everything now hangs off the right
    // pillar, whose top joint bends far more.
    s.bonds[2].broken = true;
    s.prepare();
    ASSERT_TRUE(s.solve(300).converged);
    EXPECT_NEAR(s.bonds[1].force.y, (200 + 3 * 300) * kG, total * 0.01f);
    EXPECT_NEAR(s.bonds[0].force.y, 200 * kG, total * 0.01f); // just its own block
    EXPECT_GT(s.load(3).ratio, before * 3.0f);
}

TEST(StressSolver, AWallSettlesAgainAfterAChange) {
    // A wall 12 blocks wide and 8 high on the ground, joined to its neighbours.
    khy::StressSolver s;
    const int w = 12, h = 8;
    auto id = [&](int x, int y) { return uint32_t(y * w + x); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) s.nodes.push_back({ glm::vec3(float(x), float(y), 0.0f), 100.0f, 1.0f, y == 0 });
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (x + 1 < w) s.bonds.push_back(bond(id(x, y), id(x + 1, y), glm::vec3(float(x) + 0.5f, float(y), 0.0f), glm::vec3(1, 0, 0), 1.0f));
            if (y + 1 < h) s.bonds.push_back(bond(id(x, y), id(x, y + 1), glm::vec3(float(x), float(y) + 0.5f, 0.0f), glm::vec3(0, 1, 0), 1.0f));
        }
    s.prepare();
    const khy::StressSolver::Result cold = s.solve(1000);
    ASSERT_TRUE(cold.converged);
    // One block near the top loses a little (something melted): the next
    // solve starts from the last forces and settles again.
    s.warmStart = true;
    s.nodes[id(5, 6)].mass = 90.0f;
    s.prepare();
    const khy::StressSolver::Result warm = s.solve(1000);
    ASSERT_TRUE(warm.converged);
    EXPECT_LT(warm.iterations, 50) << cold.iterations << " cold, " << warm.iterations << " warm";
    // The ground carries the whole wall but its bottom row.
    float ground = 0.0f;
    for (const auto& b : s.bonds)
        if (s.nodes[b.a].anchor && !s.nodes[b.b].anchor) ground += glm::dot(b.force, glm::vec3(0, 1, 0));
    const float weight = (float(w * (h - 1)) * 100.0f - 10.0f) * kG;
    EXPECT_NEAR(ground, weight, weight * 0.01f);
}

TEST(StressSolver, ABudgetSpreadOverFramesGetsThereToo) {
    khy::StressSolver s = column(40, 100.0f);
    int frames = 0;
    khy::StressSolver::Result r;
    while (!(r = s.solve(8)).converged && frames < 100) ++frames;
    EXPECT_TRUE(r.converged);
    // Each call carries on where the last stopped: about 40 iterations in all, as in one go.
    EXPECT_LE(frames, 6);
    EXPECT_NEAR(s.bonds[0].force.y, 40.0f * 100.0f * kG, 40.0f * 100.0f * kG * 0.01f);
}

TEST(StressSolver, OverloadedListsTheWorstFirstAndOnlyNearlyAsBadOnes) {
    khy::StressSolver s = column(4, 1000.0f);
    for (auto& b : s.bonds) b.limits.compression = 1.5f * 1000.0f * kG; // takes one and a half blocks
    ASSERT_TRUE(s.solve(100).converged);
    // Bonds 0..2 carry 4, 3 and 2 blocks: all over, but only 0 is within 0.9 of the worst.
    EXPECT_EQ(s.overloaded(8), (std::vector<uint32_t>{ 0 }));
    EXPECT_EQ(s.overloaded(8, 0.0f), (std::vector<uint32_t>{ 0, 1, 2 }));
    EXPECT_EQ(s.overloaded(2, 0.0f), (std::vector<uint32_t>{ 0, 1 }));
}

TEST(StressSolver, AStiffJointCarriesMoreThanASliver) {
    // A block held up by two joints in the same place, one nine times the
    // other: the big one takes nine tenths of the weight (as stiffness
    // shares it). (Side by side under a centred load they would share it
    // half and half whatever their size: that is statics, not stiffness.)
    khy::StressSolver s;
    s.nodes = { { { 0, 0, 0 }, 0, 1, true }, { { 0, 1, 0 }, 100, 1, false } };
    s.bonds = { bond(0, 1, { 0, 0.5f, 0 }, { 0, 1, 0 }, 0.09f), bond(0, 1, { 0, 0.5f, 0 }, { 0, 1, 0 }, 0.01f) };
    s.prepare();
    ASSERT_TRUE(s.solve(50).converged);
    const float w = 100.0f * kG;
    EXPECT_NEAR(s.bonds[0].force.y, 0.9f * w, 0.02f * w);
    EXPECT_NEAR(s.bonds[1].force.y, 0.1f * w, 0.02f * w);
    // So both are pressed equally hard (same Pa), neither gives first.
    EXPECT_NEAR(s.load(0).compression, s.load(1).compression, 0.05f * s.load(0).compression);
}

// Not run by default (it times, it asserts nothing about speed): the PC perf sheet runs it with
//   khy_tests --gtest_also_run_disabled_tests --gtest_filter=StressSolver.DISABLED_PrintsTheTimeOfABigSolve
// It prints the time of an iteration on a 24x24x24 block and a hash of every force and torque, so a speed-up
// can be shown to leave the answer as it was.
TEST(StressSolver, DISABLED_PrintsTheTimeOfABigSolve) {
    constexpr int kSide = 24;
    khy::StressSolver s;
    auto id = [&](int x, int y, int z) { return static_cast<uint32_t>((z * kSide + y) * kSide + x); };
    for (int z = 0; z < kSide; ++z)
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                khy::StressSolver::Node n;
                n.position = { static_cast<float>(x) * 0.1f, static_cast<float>(y) * 0.1f + 0.05f, static_cast<float>(z) * 0.1f };
                n.mass = 2.0f + static_cast<float>((x * 7 + y * 3 + z) % 5);
                n.size = 0.1f;
                n.anchor = y == 0;
                s.nodes.push_back(n);
            }
    const int steps[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    for (int z = 0; z < kSide; ++z)
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x)
                for (const auto& e : steps) {
                    if (x + e[0] >= kSide || y + e[1] >= kSide || z + e[2] >= kSide) continue;
                    khy::StressSolver::Bond b;
                    b.a = id(x, y, z);
                    b.b = id(x + e[0], y + e[1], z + e[2]);
                    b.centre = (s.nodes[b.a].position + s.nodes[b.b].position) * 0.5f;
                    b.normal = { static_cast<float>(e[0]), static_cast<float>(e[1]), static_cast<float>(e[2]) };
                    b.area = 0.01f * (1.0f + 0.1f * static_cast<float>((x + y + z) % 3));
                    s.bonds.push_back(b);
                }
    s.prepare();
    double best = 1e30;
    int iterations = 0;
    for (int rep = 0; rep < 7; ++rep) {
        s.resetForces();
        iterations = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 6; ++i) iterations += s.solve(50).iterations;
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    uint64_t hash = 1469598103934665603ull; // FNV-1a over the bits of every force and torque
    for (const auto& b : s.bonds)
        for (const glm::vec3& v : { b.force, b.torque })
            for (float f : { v.x, v.y, v.z }) {
                uint32_t bits = 0;
                std::memcpy(&bits, &f, sizeof bits);
                hash = (hash ^ bits) * 1099511628211ull;
            }
    std::printf("StressSolver big solve: %zu bonds, %d iterations, best of 7 %.2f ms = %.3f ms an iteration, forces hash %llx\n", s.bonds.size(), iterations, best,
                best / iterations, static_cast<unsigned long long>(hash));
}

// Bond::stiffness (task 27): a block held up by two posts of the same size carries half on each; make one twenty
// times stiffer (a steel column beside brick) and it takes nearly all of it.
TEST(StressSolver, AStifferJointTakesMoreOfTheLoad) {
    for (const float stiff : { 1.0f, 20.0f }) {
        khy::StressSolver s;
        s.nodes.push_back({ glm::vec3(-1.0f, 0.0f, 0.0f), 0.0f, 1.0f, true });
        s.nodes.push_back({ glm::vec3(1.0f, 0.0f, 0.0f), 0.0f, 1.0f, true });
        s.nodes.push_back({ glm::vec3(0.0f, 1.0f, 0.0f), 1000.0f, 1.0f, false });
        s.bonds.push_back(bond(0, 2, glm::vec3(-1.0f, 0.5f, 0.0f), glm::vec3(0, 1, 0), 0.25f));
        s.bonds.push_back(bond(1, 2, glm::vec3(1.0f, 0.5f, 0.0f), glm::vec3(0, 1, 0), 0.25f));
        s.bonds[0].stiffness = stiff;
        s.prepare();
        ASSERT_TRUE(s.solve(200).converged);
        const float left = glm::dot(s.bonds[0].force, glm::vec3(0, 1, 0)), right = glm::dot(s.bonds[1].force, glm::vec3(0, 1, 0));
        EXPECT_NEAR(left + right, 1000.0f * kG, 1000.0f * kG * 0.02f) << "all of it is carried";
        if (stiff == 1.0f) EXPECT_NEAR(left, right, 1000.0f * kG * 0.02f);
        else EXPECT_GT(left, 4.0f * right) << "the stiff one carries most";
    }
}

namespace {

// A brick wall 14 wide and 9 high on four footings, the bricks' masses and the joints' areas uneven: a redundant
// structure that can carry its weight many ways.
khy::StressSolver footedWall() {
    khy::StressSolver s;
    const int w = 14, h = 9;
    auto id = [&](int x, int y) { return uint32_t(y * w + x); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            s.nodes.push_back({ glm::vec3(float(x), float(y), 0.0f), 50.0f + float((x * 7 + y * 3) % 5) * 20.0f, 1.0f, y == 0 && (x % 4 == 0) });
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (x + 1 < w) s.bonds.push_back(bond(id(x, y), id(x + 1, y), glm::vec3(float(x) + 0.5f, float(y), 0.0f), glm::vec3(1, 0, 0), 0.5f + 0.1f * float((x + y) % 3)));
            if (y + 1 < h) s.bonds.push_back(bond(id(x, y), id(x, y + 1), glm::vec3(float(x), float(y) + 0.5f, 0.0f), glm::vec3(0, 1, 0), 0.6f));
        }
    return s;
}

float worstForceGap(const khy::StressSolver& a, const khy::StressSolver& b, float* biggest) {
    float worst = 0.0f, big = 0.0f;
    for (size_t k = 0; k < a.bonds.size(); ++k) {
        worst = std::max(worst, glm::length(a.bonds[k].force - b.bonds[k].force));
        big = std::max(big, glm::length(a.bonds[k].force));
    }
    *biggest = big;
    return worst;
}

} // namespace

// Coordinator 2026-11-26 (CB c4throw: 312 steps over 6 ms in the weight solve): the node form (the default) gives
// the bond form's forces, so a house breaks where it did.
TEST(StressSolver, TheNodeFormFindsTheSameForcesAsTheBondForm) {
    khy::StressSolver bonds = footedWall(), nodes = footedWall();
    bonds.nodeSpace = false;
    bonds.prepare();
    nodes.prepare();
    ASSERT_TRUE(bonds.solve(5000, 1e-5f).converged);
    const khy::StressSolver::Result r = nodes.solve(5000, 1e-5f);
    ASSERT_TRUE(r.converged);
    float big = 0.0f;
    const float gap = worstForceGap(bonds, nodes, &big);
    EXPECT_LT(gap, big * 0.002f) << "of " << big << " N";
}

// The node form starts each solve from the last one's moves: after a piece breaks off it settles in fewer iterations
// than a fresh solve, and on the same forces a fresh solve finds (a warm start in the bond form keeps forces that
// no longer belong, see warmStart).
TEST(StressSolver, TheNodeFormCarriesOnFromTheLastSolveAfterABreak) {
    khy::StressSolver s = footedWall();
    s.prepare();
    ASSERT_TRUE(s.solve(5000, 1e-5f).converged);
    s.bonds[228].broken = true; // the top right brick breaks off and falls
    s.bonds[215].broken = true;
    khy::StressSolver fresh = s;
    s.prepare();
    fresh.prepare();
    fresh.resetForces();
    const khy::StressSolver::Result warm = s.solve(5000, 1e-2f), cold = fresh.solve(5000, 1e-2f);
    ASSERT_TRUE(warm.converged);
    ASSERT_TRUE(cold.converged);
    EXPECT_LT(warm.iterations * 4, cold.iterations * 3) << "warm " << warm.iterations << ", fresh " << cold.iterations;
    ASSERT_TRUE(s.solve(5000, 1e-5f).converged);
    ASSERT_TRUE(fresh.solve(5000, 1e-5f).converged);
    float big = 0.0f;
    const float gap = worstForceGap(s, fresh, &big);
    EXPECT_LT(gap, big * 0.002f) << "of " << big << " N";
}

namespace {

// A long brick wall, 40 wide and 12 high, on footings every 5 bricks: enough pieces for coarseRegions to cut it up.
khy::StressSolver longWall() {
    khy::StressSolver s;
    const int w = 40, h = 12;
    auto id = [&](int x, int y) { return uint32_t(y * w + x); };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            s.nodes.push_back({ glm::vec3(float(x) * 0.25f, float(y) * 0.25f, 0.0f), 20.0f + float((x * 7 + y * 3) % 5) * 4.0f, 0.25f, y == 0 && (x % 5 == 0) });
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const glm::vec3 at(float(x) * 0.25f, float(y) * 0.25f, 0.0f);
            if (x + 1 < w) s.bonds.push_back(bond(id(x, y), id(x + 1, y), at + glm::vec3(0.125f, 0, 0), glm::vec3(1, 0, 0), 0.04f + 0.01f * float((x + y) % 3)));
            if (y + 1 < h) s.bonds.push_back(bond(id(x, y), id(x, y + 1), at + glm::vec3(0, 0.125f, 0), glm::vec3(0, 1, 0), 0.05f));
        }
    return s;
}

} // namespace

// G616 (the weight solve took 3.3 ms a step while houses fell): with coarseRegions each step of the solve first moves
// whole regions of the wall as one block, then each brick. The moves are unique, so the forces are the same; a wall
// leaning on its footings takes far fewer steps to find.
TEST(StressSolver, RegionsMovedAsOneFindTheSameForcesInFewerSteps) {
    khy::StressSolver plain = longWall(), regions = longWall();
    plain.coarseRegions = 0;
    regions.coarseRegions = 12;
    plain.prepare();
    regions.prepare();
    const khy::StressSolver::Result a = plain.solve(5000, 1e-5f), b = regions.solve(5000, 1e-5f);
    ASSERT_TRUE(a.converged);
    ASSERT_TRUE(b.converged);
    EXPECT_LT(b.iterations * 3, a.iterations * 2) << "with regions " << b.iterations << ", without " << a.iterations;
    float big = 0.0f;
    const float gap = worstForceGap(plain, regions, &big);
    EXPECT_LT(gap, big * 0.002f) << "of " << big << " N";
}

// G616: bonds' stiffness is measured against the mean joint. That mean is kept from the first solve, so after a
// broad joint breaks (the mean drops) the last solve's moves are still the answer for what is left: the solve after
// it takes a few steps. Taken afresh, every move was off by the change in the mean and it took nearly a fresh solve.
TEST(StressSolver, ABreakThatMovesTheMeanJointStillStartsFromTheLastMoves) {
    khy::StressSolver s = longWall();
    s.coarseRegions = 0;
    // A step hung under the first footing on a broad joint (a fifth of all the joints' area together).
    s.nodes.push_back({ glm::vec3(0.0f, -0.25f, 0.0f), 20.0f, 0.25f, false });
    s.bonds.push_back(bond(0, uint32_t(s.nodes.size() - 1), glm::vec3(0.0f, -0.125f, 0.0f), glm::vec3(0, -1, 0), 10.0f));
    s.prepare();
    ASSERT_TRUE(s.solve(5000, 1e-5f).converged);
    s.bonds.back().broken = true; // it falls off: the wall itself carries what it did
    khy::StressSolver fresh = s;
    s.prepare();
    fresh.prepare();
    fresh.resetForces();
    const khy::StressSolver::Result warm = s.solve(5000, 1e-4f), cold = fresh.solve(5000, 1e-4f);
    ASSERT_TRUE(warm.converged);
    ASSERT_TRUE(cold.converged);
    EXPECT_LT(warm.iterations * 4, cold.iterations) << "warm " << warm.iterations << ", fresh " << cold.iterations;
}
