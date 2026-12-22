// G543: StuckWatch (khy/ai/StuckWatch.h) and NavDebris (khy/ai/NavDebris.h): stuck walkers and resting rubble in the navmesh.

#include "khy/ai/NavDebris.h"
#include "khy/ai/NavMesh.h"
#include "khy/ai/StuckWatch.h"

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

using namespace khy::ai;

TEST(StuckWatch, TryingAndNotGettingAMetreInASecondIsStuck) {
    StuckWatch w;
    const StuckWatch::Settings s; // 1 m in 1 s
    bool stuck = false;
    for (int step = 0; step < 10; ++step) { // 0.0 to 0.9 s at 0.5 m/s: too slow
        const double t = step * 0.1;
        stuck = stuck || w.update({ float(t) * 0.5f, 0, 0 }, true, t, s);
    }
    EXPECT_FALSE(stuck) << "not a whole second yet";
    EXPECT_TRUE(w.update({ 0.55f, 0, 0 }, true, 1.1, s));
    EXPECT_EQ(w.times(), 1);
    int told = 0;
    for (int uStep = 0; 1.2 + double(uStep) * 0.1 < 2.05; ++uStep) {
        const double u = 1.2 + double(uStep) * 0.1;
        told += w.update({ 0.55f, 0, 0 }, true, u, s);
    }
    EXPECT_EQ(told, 0) << "starts over: told again a second later, not every frame";
    EXPECT_TRUE(w.update({ 0.55f, 0, 0 }, true, 2.15, s));
    EXPECT_EQ(w.times(), 2);
}

TEST(StuckWatch, WalkingOrStandingByChoiceIsNotStuck) {
    StuckWatch w;
    const StuckWatch::Settings s;
    for (int tStep = 0; double(tStep) * 0.1 < 5.0; ++tStep) {
        const double t = double(tStep) * 0.1;
        EXPECT_FALSE(w.update({ float(t) * 2.0f, 0, 0 }, true, t, s)) << "2 m/s walks on";
    }
    StuckWatch idle;
    for (int tStep = 0; double(tStep) * 0.1 < 5.0; ++tStep) {
        const double t = double(tStep) * 0.1;
        EXPECT_FALSE(idle.update({ 0, 0, 0 }, false, t, s)) << "not trying: waiting is fine";
    }
    // up and down (a hop in place) is not getting anywhere
    StuckWatch hop;
    bool stuck = false;
    for (int tStep = 0; double(tStep) * 0.1 < 1.5; ++tStep) {
        const double t = double(tStep) * 0.1;
        stuck = stuck || hop.update({ 0, float(t) * 3.0f, 0 }, true, t, s);
    }
    EXPECT_TRUE(stuck);
    // its own metres and seconds
    StuckWatch slow;
    const StuckWatch::Settings loose{ 0.2f, 2.0f };
    for (int tStep = 0; double(tStep) * 0.1 < 3.0; ++tStep) {
        const double t = double(tStep) * 0.1;
        EXPECT_FALSE(slow.update({ float(t) * 0.15f, 0, 0 }, true, t, loose)) << "0.15 m/s gets 0.2 m in 2 s";
    }
    // left alone (stunned, no path) and back 3 s later at the same spot: a new window, not stuck at once
    StuckWatch gap;
    EXPECT_FALSE(gap.update({ 0, 0, 0 }, true, 0.0, s));
    EXPECT_FALSE(gap.update({ 0, 0, 0 }, true, 3.0, s));
    bool later = false;
    for (int uStep = 0; 3.1 + double(uStep) * 0.1 < 3.95; ++uStep) {
        const double u = 3.1 + double(uStep) * 0.1;
        later = later || gap.update({ 0, 0, 0 }, true, u, s);
    }
    EXPECT_FALSE(later);
    EXPECT_TRUE(gap.update({ 0, 0, 0 }, true, 4.05, s)) << "then a whole second there is stuck";
}

namespace {
struct Level {
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    void floor(float x0, float z0, float x1, float z1) {
        const uint32_t b = uint32_t(v.size());
        v.insert(v.end(), { { x0, 0, z0 }, { x1, 0, z0 }, { x1, 0, z1 }, { x0, 0, z1 } });
        idx.insert(idx.end(), { b, b + 2, b + 1, b, b + 3, b + 2 });
    }
};
float pathLength(const NavMesh::Path& p) {
    float n = 0.0f;
    for (size_t i = 1; i < p.points.size(); ++i) n += glm::length(p.points[i] - p.points[i - 1]);
    return n;
}
// A 2 m wide corridor from x -10 to 10 (walls are the mesh's edges), a 4 x 4 m room at each end.
bool corridor(NavMesh& nav) {
    Level l;
    l.floor(-14, -2, -10, 2);
    l.floor(-10, -1, 10, 1);
    l.floor(10, -2, 14, 2);
    NavMeshSettings s;
    s.cellSize = 0.2f;
    s.agentRadius = 0.3f;
    DynamicNavSettings d;
    d.tileSize = 8.0f;
    std::string error;
    const bool ok = nav.buildDynamic(l.v, l.idx, s, d, &error);
    EXPECT_TRUE(ok) << error;
    return ok;
}
NavDebris::Piece slab(uint64_t key, glm::vec3 c, glm::vec3 half) { return { key, c - half, c + half }; }
} // namespace

TEST(NavDebris, ASlabAcrossTheCorridorShutsItUntilItWakes) {
    NavMesh nav;
    ASSERT_TRUE(corridor(nav));
    NavMesh::Path p;
    ASSERT_TRUE(nav.findPath({ -12, 0, 0 }, { 12, 0, 0 }, p));
    ASSERT_FALSE(p.partial);

    NavDebris debris;
    const NavDebris::Settings s;
    std::vector<NavDebris::Piece> resting = { slab(7, { 0, 0.4f, 0 }, { 0.4f, 0.4f, 1.6f }) }; // 0.8 x 0.8 x 3.2 m across
    debris.sync(nav, resting, s);
    EXPECT_EQ(debris.count(), 1u);
    ASSERT_TRUE(nav.updateAll());
    ASSERT_TRUE(nav.findPath({ -12, 0, 0 }, { 12, 0, 0 }, p));
    EXPECT_TRUE(p.partial) << "the slab fills the corridor: no way through";

    debris.sync(nav, resting, s); // the same piece, still there: nothing changes
    EXPECT_EQ(debris.count(), 1u);
    EXPECT_EQ(nav.obstacleCount(), 1u);

    resting[0].resting = false; // bumped awake, still where it was: stays in (no tile rebuilt for nothing)
    debris.sync(nav, resting, s);
    EXPECT_EQ(debris.count(), 1u);
    std::vector<NavDebris::Piece> awakeNew = { slab(8, { 5, 0.4f, 0 }, { 0.4f, 0.4f, 1.6f }) };
    awakeNew[0].resting = false;
    awakeNew.push_back(resting[0]);
    debris.sync(nav, awakeNew, s);
    EXPECT_EQ(debris.count(), 1u) << "a piece still moving does not go in";

    debris.sync(nav, {}, s); // it went (or rolled off: moved)
    EXPECT_EQ(debris.count(), 0u);
    ASSERT_TRUE(nav.updateAll());
    ASSERT_TRUE(nav.findPath({ -12, 0, 0 }, { 12, 0, 0 }, p));
    EXPECT_FALSE(p.partial) << "open again";
}

TEST(NavDebris, PathsGoRoundAHalfBlockAndSmallOrFlatBitsAreLeftOut) {
    NavMesh nav;
    ASSERT_TRUE(corridor(nav));
    NavDebris debris;
    const NavDebris::Settings s;
    NavMesh::Path open;
    ASSERT_TRUE(nav.findPath({ -12, 0, 0 }, { 12, 0, 0 }, open));
    std::vector<NavDebris::Piece> resting = {
        slab(1, { 0, 0.5f, -0.5f }, { 0.5f, 0.5f, 0.5f }), // blocks the corridor's -z half
        slab(2, { -5, 0.1f, 0 }, { 0.6f, 0.1f, 0.6f }),    // flat: 0.2 m high, stepped over
        slab(3, { 5, 0.3f, 0 }, { 0.2f, 0.3f, 0.2f }),     // small: 0.4 m wide, walked past or pushed
    };
    debris.sync(nav, resting, s);
    EXPECT_EQ(debris.count(), 1u) << "only the half block";
    ASSERT_TRUE(nav.updateAll());
    NavMesh::Path p;
    ASSERT_TRUE(nav.findPath({ -12, 0, 0 }, { 12, 0, 0 }, p));
    EXPECT_FALSE(p.partial);
    EXPECT_GT(p.points.size(), open.points.size()) << "corners round the block";
    for (const glm::vec3& c : p.points) {
        if (std::abs(c.x) < 0.5f) {
            EXPECT_GT(c.z, 0.0f) << "passes on the open +z side";
        }
    }
    EXPECT_GE(pathLength(p), pathLength(open));
}

TEST(NavDebris, MovedPiecesGoInAgainAndTheCountIsKept) {
    NavMesh nav;
    ASSERT_TRUE(corridor(nav));
    NavDebris debris;
    NavDebris::Settings s;
    s.count = 2;
    std::vector<NavDebris::Piece> resting = {
        slab(1, { -6, 0.5f, 0 }, { 0.3f, 0.5f, 0.3f }),
        slab(2, { 0, 0.5f, 0 }, { 0.5f, 0.5f, 0.5f }),
        slab(3, { 6, 0.5f, 0 }, { 0.4f, 0.5f, 0.4f }),
    };
    debris.sync(nav, resting, s);
    EXPECT_EQ(debris.count(), 2u);
    EXPECT_EQ(debris.left(), 1u) << "the smallest waits: biggest first";
    resting[1] = slab(2, { 2, 0.5f, 0 }, { 0.5f, 0.5f, 0.5f }); // knocked 2 m on and at rest again
    debris.sync(nav, resting, s);
    EXPECT_EQ(debris.count(), 2u);
    ASSERT_TRUE(nav.updateAll());
    EXPECT_EQ(nav.obstacleCount(), 2u) << "the old place's obstacle came out";
    debris.clear(&nav);
    EXPECT_EQ(debris.count(), 0u);
    EXPECT_EQ(nav.obstacleCount(), 0u);
}
