// Wave Function Collapse (khy/Wfc.h, khy/WfcModels.h, task 162).
#include "khy/BackgroundJobs.h"
#include "khy/Index.h"
#include "khy/Wfc.h"
#include "khy/WfcModels.h"

#include <gtest/gtest.h>

#include <map>
#include <queue>
#include <set>
#include <string>

using namespace khy::wfc;

namespace {

// Every pair of neighbours in a finished grid is allowed by the rules.
void expectValid(const Topology& g, const Rules& r, const std::vector<int>& tiles) {
    ASSERT_EQ(tiles.size(), static_cast<size_t>(g.cellCount()));
    for (int c = 0; c < g.cellCount(); ++c) {
        if (!g.active(c)) {
            EXPECT_EQ(tiles[static_cast<size_t>(c)], -1);
            continue;
        }
        ASSERT_GE(tiles[static_cast<size_t>(c)], 0) << "cell " << c << " undecided";
        for (int d = 0; d < g.dirCount(); ++d) {
            const int n = g.neighbor(c, d);
            if (n < 0) continue;
            EXPECT_TRUE(r.allowed(tiles[static_cast<size_t>(c)], d, tiles[static_cast<size_t>(n)]))
                << "cell " << c << " dir " << d << ": " << tiles[static_cast<size_t>(c)] << " next to " << tiles[static_cast<size_t>(n)];
        }
    }
}

// Edge-coloured (Wang) tiles, three colours, a random subset: hard for plain
// WFC (it often paints itself into a corner), fine with backtracking.
Rules wangRules(uint64_t subsetSeed, int& count) {
    khy::Rng rng(subsetSeed);
    std::vector<int> keep;
    for (int t = 0; t < 81; ++t)
        if (rng.chance(0.18f)) keep.push_back(t);
    count = static_cast<int>(keep.size());
    auto colour = [&](int t, int side) {
        int v = keep[static_cast<size_t>(t)];
        for (int i = 0; i < side; ++i) v /= 3;
        return v % 3;
    }; // side 0 +x, 1 +y, 2 -x, 3 -y
    Rules r(count, 4);
    for (int a = 0; a < count; ++a)
        for (int b = 0; b < count; ++b) {
            if (colour(a, 0) == colour(b, 2)) r.allow(a, 0, b);
            if (colour(a, 1) == colour(b, 3)) r.allow(a, 2, b);
        }
    return r;
}

// Floor and wall, anything next to anything; floor is the path.
Rules floorWall(double floorWeight = 1.0) {
    Rules r(2, 4);
    for (int t = 0; t < 2; ++t)
        for (int d = 0; d < 4; ++d) r.allowAll(t, d);
    r.setName(0, "floor");
    r.setName(1, "wall");
    r.setWeight(0, floorWeight);
    return r;
}

bool connected(const Topology& g, const std::vector<int>& tiles, int pathTile) {
    int start = -1, total = 0;
    for (int c = 0; c < g.cellCount(); ++c)
        if (tiles[static_cast<size_t>(c)] == pathTile) {
            ++total;
            if (start < 0) start = c;
        }
    if (start < 0) return true;
    std::vector<uint8_t> seen(static_cast<size_t>(g.cellCount()), 0);
    std::queue<int> q;
    q.push(start);
    seen[static_cast<size_t>(start)] = 1;
    int reached = 0;
    while (!q.empty()) {
        const int c = q.front();
        q.pop();
        ++reached;
        for (int d = 0; d < g.dirCount(); ++d) {
            const int n = g.neighbor(c, d);
            if (n >= 0 && !seen[static_cast<size_t>(n)] && tiles[static_cast<size_t>(n)] == pathTile) {
                seen[static_cast<size_t>(n)] = 1;
                q.push(n);
            }
        }
    }
    return reached == total;
}

} // namespace

TEST(Wfc, TopologyNeighboursArePairs) {
    for (const Topology& g : { Topology::square(5, 4), Topology::square(5, 4, true, true), Topology::hex(5, 4), Topology::hex(4, 4, true, true),
                               Topology::cube(3, 4, 5), Topology::cube(3, 3, 3, true, false, true) }) {
        for (int c = 0; c < g.cellCount(); ++c)
            for (int d = 0; d < g.dirCount(); ++d) {
                const int n = g.neighbor(c, d);
                if (n >= 0) {
                    EXPECT_EQ(g.neighbor(n, Topology::opposite(d)), c);
                }
            }
    }
    const Topology sq = Topology::square(4, 3);
    EXPECT_EQ(sq.neighbor(sq.index(3, 0), 0), -1);                      // past the edge
    EXPECT_EQ(Topology::square(4, 3, true).neighbor(sq.index(3, 0), 0), sq.index(0, 0)); // wraps
    const Topology hx = Topology::hex(4, 4);
    EXPECT_EQ(hx.neighbor(hx.index(1, 1), 4), hx.index(2, 0)); // (+q, -r)
    EXPECT_EQ(hx.dirCount(), 6);
    const Topology cb = Topology::cube(2, 2, 2);
    EXPECT_EQ(cb.neighbor(cb.index(0, 0, 0), 2), cb.index(0, 1, 0)); // +y is up
    EXPECT_EQ(cb.neighbor(cb.index(0, 0, 0), 4), cb.index(0, 0, 1));
    EXPECT_EQ(Topology::dirFromName(Grid::Cube, "-z"), 5);
}

TEST(Wfc, SameSeedSameResultAndOtherSeedsDiffer) {
    int n = 0;
    const Rules r = wangRules(33, n);
    const Topology g = Topology::square(16, 16);
    Solver a(g, r, { .seed = 42 }), b(g, r, { .seed = 42 }), c(g, r, { .seed = 43 });
    ASSERT_EQ(a.run(), Status::Done);
    ASSERT_EQ(b.run(), Status::Done);
    ASSERT_EQ(c.run(), Status::Done);
    EXPECT_EQ(a.result(), b.result());
    EXPECT_EQ(a.order(), b.order());
    EXPECT_NE(a.result(), c.result());
    expectValid(g, r, a.result());
    expectValid(g, r, c.result());
}

TEST(Wfc, BacktrackingSolvesWhatPlainWfcCannot) {
    int n = 0;
    const Rules r = wangRules(33, n);
    const Topology g = Topology::square(12, 12);
    int plainFailed = 0, backtrackFailed = 0, backtracks = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        Solver plain(g, r, { .seed = seed, .backtrack = false, .maxTries = 1 });
        if (plain.run() != Status::Done) ++plainFailed;
        Solver smart(g, r, { .seed = seed, .backtrack = true, .maxBacktracks = 20000, .maxTries = 1 });
        if (smart.run() != Status::Done) {
            ++backtrackFailed;
        } else {
            expectValid(g, r, smart.result());
            backtracks += smart.stats().backtracks;
        }
    }
    EXPECT_GE(plainFailed, 15) << "this tile set should trap plain WFC";
    EXPECT_EQ(backtrackFailed, 0);
    EXPECT_GT(backtracks, 0);
}

TEST(Wfc, RestartsWithAFreshSeedWhenBacktrackingIsOff) {
    int n = 0;
    const Rules r = wangRules(13, n); // traps plain WFC about 60% of the time
    const Topology g = Topology::square(8, 8);
    int done = 0, restarted = 0;
    for (uint64_t seed = 1; seed <= 10; ++seed) {
        Solver s(g, r, { .seed = seed, .backtrack = false, .maxTries = 40 });
        if (s.run() == Status::Done) {
            ++done;
            expectValid(g, r, s.result());
        }
        if (s.stats().tries > 1) ++restarted;
    }
    EXPECT_EQ(done, 10);
    EXPECT_GT(restarted, 0);
}

TEST(Wfc, HexAndCubeGridsSolve) {
    // Three colours that may not touch themselves: a proper colouring.
    for (const Topology& g : { Topology::hex(9, 9), Topology::cube(5, 4, 5), Topology::square(9, 9, true, true) }) {
        const int dirs = g.dirCount();
        Rules r(4, dirs);
        for (int a = 0; a < 4; ++a)
            for (int b = 0; b < 4; ++b)
                if (a != b)
                    for (int d = 0; d < dirs; ++d) r.allow(a, d, b);
        Solver s(g, r, { .seed = 5 });
        ASSERT_EQ(s.run(), Status::Done) << s.failure();
        expectValid(g, r, s.result());
    }
}

TEST(Wfc, FixedCellsBordersAndMasksHold) {
    Rules r = floorWall();
    Topology g = Topology::square(10, 8);
    std::vector<uint8_t> mask(static_cast<size_t>(g.cellCount()), 1);
    mask[static_cast<size_t>(g.index(5, 5))] = 0;
    g.setMask(mask);
    Solver s(g, r, { .seed = 9 });
    ASSERT_TRUE(s.restrictBorder({ 1 })); // walls round the edge
    ASSERT_TRUE(s.fix(g.index(3, 3), 0));
    ASSERT_TRUE(s.fix(g.index(4, 3), 1));
    ASSERT_EQ(s.run(), Status::Done);
    const auto t = s.result();
    EXPECT_EQ(t[static_cast<size_t>(g.index(3, 3))], 0);
    EXPECT_EQ(t[static_cast<size_t>(g.index(4, 3))], 1);
    EXPECT_EQ(t[static_cast<size_t>(g.index(5, 5))], -1);
    for (int c = 0; c < g.cellCount(); ++c)
        if (g.active(c) && g.onBorder(c)) {
            EXPECT_EQ(t[static_cast<size_t>(c)], 1);
        }
    EXPECT_EQ(s.order().size(), static_cast<size_t>(g.cellCount() - 1));
}

TEST(Wfc, ImpossibleSetupFailsWithAReason) {
    Rules r(2, 4);
    r.allow(0, 0, 1); // 1 may only be right of 0, nothing else touches
    Topology g = Topology::square(3, 1);
    Solver s(g, r, { .seed = 1 });
    s.fix(0, 0);
    s.fix(1, 0);
    EXPECT_EQ(s.run(), Status::Failed);
    EXPECT_FALSE(s.failure().empty());
}

TEST(Wfc, CountConstraintHolds) {
    Rules r(3, 4);
    for (int t = 0; t < 3; ++t)
        for (int d = 0; d < 4; ++d) r.allowAll(t, d);
    r.setWeight(2, 5.0); // chests would be everywhere without the limit
    for (uint64_t seed = 1; seed <= 10; ++seed) {
        const Topology g = Topology::square(8, 8);
        Solver s(g, r, { .seed = seed });
        s.addConstraint(std::make_shared<CountConstraint>(std::vector<int>{ 2 }, 1, 3));
        ASSERT_EQ(s.run(), Status::Done) << s.failure();
        int chests = 0;
        for (int t : s.result()) chests += t == 2;
        EXPECT_GE(chests, 1);
        EXPECT_LE(chests, 3);
    }
}

TEST(Wfc, PathConstraintConnectsTheFloorAndItsEnds) {
    const Rules r = floorWall(0.6);
    const Topology g = Topology::square(14, 10);
    int plainSplit = 0;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        Solver plain(g, r, { .seed = seed });
        ASSERT_EQ(plain.run(), Status::Done);
        if (!connected(g, plain.result(), 0)) ++plainSplit;

        Solver s(g, r, { .seed = seed });
        const int a = g.index(0, 0), b = g.index(13, 9);
        s.addConstraint(std::make_shared<PathConstraint>(std::vector<int>{ 0 }, std::vector<int>{ a, b }));
        ASSERT_EQ(s.run(), Status::Done) << s.failure();
        const auto t = s.result();
        EXPECT_EQ(t[static_cast<size_t>(a)], 0);
        EXPECT_EQ(t[static_cast<size_t>(b)], 0);
        EXPECT_TRUE(connected(g, t, 0)) << "seed " << seed;
    }
    EXPECT_GT(plainSplit, 6) << "without the constraint the floor falls apart";
}

TEST(Wfc, StepModeFillsOneChoiceAtATime) {
    const Rules r = floorWall();
    const Topology g = Topology::square(6, 6);
    Solver s(g, r, { .seed = 3 });
    EXPECT_EQ(s.step(), Status::Running); // the first step only propagates the setup
    int steps = 1, before = 0;
    for (int c = 0; c < g.cellCount(); ++c) before += s.decided(c) >= 0;
    EXPECT_EQ(before, 0);
    while (s.step() == Status::Running) ++steps;
    EXPECT_EQ(s.status(), Status::Done);
    EXPECT_EQ(s.stats().decisions, g.cellCount()); // no propagation shortcuts with free rules
    EXPECT_GE(steps, g.cellCount());
    Solver t(g, r, { .seed = 3 });
    EXPECT_EQ(t.runFor(1000.0), Status::Done); // a big budget finishes it
    EXPECT_EQ(t.result(), s.result());
}

TEST(Wfc, TileSetTurnsAndMatchesSides) {
    // A corridor kit: "f" floor edges, "w" wall edges.
    TileSet set(Grid::Square);
    set.add({ "solid", 2.0, Symmetry::X, { "w" } });
    set.add({ "straight", 1.0, Symmetry::Half, { "f", "w", "f", "w" } }); // open +x and -x
    set.add({ "corner", 1.0, Symmetry::Rotate, { "f", "f", "w", "w" } }); // open +x and +y
    set.add({ "cross", 0.5, Symmetry::X, { "f" } });
    EXPECT_EQ(set.variants().size(), 1u + 2u + 4u + 1u);
    const int straight1 = set.findVariant("straight@1");
    ASSERT_GE(straight1, 0);
    EXPECT_EQ(set.sideOf(straight1, 2), "f"); // turned: open along y
    EXPECT_EQ(set.sideOf(straight1, 0), "w");
    EXPECT_EQ(set.variantName(set.variantOf(2, 3)), "corner@3");
    const Rules r = set.build();
    EXPECT_NEAR(r.weight(set.findVariant("corner@2")), 0.25, 1e-9);
    const int straight0 = set.findVariant("straight");
    EXPECT_TRUE(r.allowed(straight0, 0, straight0));
    EXPECT_TRUE(r.allowed(straight0, 2, straight0)); // wall side against wall side
    EXPECT_FALSE(r.allowed(straight0, 0, set.findVariant("solid"))); // open side against a wall
    const Topology g = Topology::square(12, 12);
    Solver s(g, r, { .seed = 11 });
    ASSERT_EQ(s.run(), Status::Done) << s.failure();
    expectValid(g, r, s.result());
}

TEST(Wfc, AsymmetricSidesFitReadBackwards) {
    TileSet set(Grid::Square);
    set.add({ "ramp", 1.0, Symmetry::RotateFlip, { "ab", "aa", "ba", "bb" } });
    EXPECT_EQ(set.variants().size(), 8u);
    const int f = set.findVariant("ramp@0f");
    ASSERT_GE(f, 0);
    EXPECT_EQ(set.sideOf(f, 0), "ba"); // mirrored: +x keeps its place, read backwards
    EXPECT_EQ(set.sideOf(f, 2), "bb"); // +y and -y swap
    const Rules r = set.build();
    const int a = set.findVariant("ramp");
    EXPECT_TRUE(r.allowed(a, 0, a)); // +x "ab" against -x "ba" read backwards
}

TEST(Wfc, CubeTilesStackByTopAndBottom) {
    TileSet set(Grid::Cube);
    set.add({ "air", 1.0, Symmetry::X, { "a", "a", "a", "a", "s", "s" } });
    set.add({ "ground", 1.0, Symmetry::X, { "g", "g", "g", "g", "s", "b" } });
    const Rules r = set.build();
    EXPECT_TRUE(r.allowed(1, 2, 0));  // air on the ground
    EXPECT_FALSE(r.allowed(0, 2, 1)); // ground on air
    EXPECT_FALSE(r.allowed(0, 0, 1)); // air beside ground
    Topology g = Topology::cube(4, 3, 4);
    Solver s(g, r, { .seed = 2 });
    ASSERT_EQ(s.run(), Status::Done);
    expectValid(g, r, s.result());
}

TEST(Wfc, OverlapModelOnlyMakesPatchesFromTheSample) {
    // A sample of rooms: walls (#) round floors (.).
    const char* rows[] = { "########", "#..#...#", "#..#...#", "##.###.#", "#......#", "#..##..#", "#..##..#", "########" };
    std::vector<uint32_t> sample;
    for (const char* row : rows)
        for (const char* c = row; *c; ++c) sample.push_back(static_cast<uint32_t>(*c));
    OverlapModel m(8, 8, sample, { .n = 3, .periodicInput = true, .symmetry = 8 });
    ASSERT_GT(m.patternCount(), 4);
    const int W = 24, H = 16;
    const Topology g = m.topology(W, H);
    Solver s(g, m.rules(), { .seed = 4 });
    ASSERT_TRUE(m.fixColour(s, W, H, false, 0, 0, '#'));
    ASSERT_EQ(s.run(), Status::Done) << s.failure();
    const auto out = m.decode(s, W, H);
    EXPECT_EQ(out[0], static_cast<uint32_t>('#'));
    // Every 3x3 patch of the output is one of the sample's patterns.
    std::set<std::vector<uint32_t>> known;
    for (int p = 0; p < m.patternCount(); ++p) {
        std::vector<uint32_t> v;
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x) v.push_back(m.colourAt(p, x, y));
        known.insert(v);
    }
    for (int y = 0; y + 3 <= H; ++y)
        for (int x = 0; x + 3 <= W; ++x) {
            std::vector<uint32_t> v;
            for (int dy = 0; dy < 3; ++dy)
                for (int dx = 0; dx < 3; ++dx) v.push_back(out[khy::toIndex(x + dx + (y + dy) * W)]);
            EXPECT_TRUE(known.count(v)) << "patch at " << x << "," << y;
        }
}

TEST(Wfc, SolveRunsOnAWorkerThread) {
    int n = 0;
    Problem p;
    p.topology = Topology::square(20, 20);
    p.rules = wangRules(33, n);
    p.options.seed = 77;
    khy::BackgroundJobs jobs(1);
    auto ticket = jobs.submit([p] { return solve(p); });
    ticket->wait();
    const Outcome out = ticket->take();
    ASSERT_EQ(out.status, Status::Done) << out.failure;
    expectValid(p.topology, p.rules, out.tiles);
    EXPECT_EQ(out.tiles, solve(p).tiles); // the same on the main thread
}
