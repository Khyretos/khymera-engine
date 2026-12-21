// What a big break costs on the main thread (G468, G469; RIL destruction D2/D3): a wall of ~700 pieces made, then
// broken all at once (shatter: every piece its own body, as a meteor strike or a C4 on a house does) and by a blast.
// Printed as "break cost:" lines (ms, bodies made, hulls built) so a before/after on the same build and scenario reads
// straight off the test log; the checks hold what must stay true whatever the speed.
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

// A 4 x 3 x 0.2 m wall cut into ~0.15 m pieces (the same cut every run).
const khy::RigidFracture& wallCut() {
    static const khy::RigidFracture cut = [] {
        const glm::vec3 size(4.0f, 3.0f, 0.2f);
        std::vector<glm::vec3> p;
        p.reserve(8);
        for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
        const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
        const khy::TetMeshData mesh = khy::voxelizeToTets(p, idx, 0.05f, 200000).mesh;
        khy::FractureSeedOptions o;
        o.chunkSize = 0.15f;
        o.seed = 7;
        o.maxPieces = 2000;
        const khy::BakedFracture baked = khy::bakeFracture(mesh, o);
        return khy::makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, 400.0f);
    }();
    return cut;
}

struct Scene {
    khy::RigidWorld w{ [] {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }() };
    khy::RigidBreakables br{ w };
    Scene() {
        br.maxDebris = 100000; // keep every piece: the cost of making them is what is measured
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
    }
};

} // namespace

// A piece on its own has the very hull it had in the whole (by key): the same mass and the same place, so a break looks
// and moves as it did when every piece built its own hull (G468).
TEST(BreakCost, APieceAloneHasTheHullItHadInTheWhole) {
    const khy::RigidFracture& cut = wallCut();
    khy::RigidBreakables::Options o;
    o.strength = 50.0f;
    // Reference: each piece's hull built from its points, no key.
    Scene ref;
    std::vector<float> mass;
    for (size_t c = 0; c < 40; ++c) {
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::ConvexHull;
        d.points = cut.chunks[c].hull;
        d.hullRadius = 0.005f;
        d.density = o.density;
        const auto b = ref.w.add(d);
        ASSERT_NE(b, khy::RigidWorld::kNoBody);
        mass.push_back(ref.w.mass(b));
    }
    Scene s;
    s.br.maxBodiesPerObject = 0; // every piece kept
    const auto wall = s.br.add(cut, glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
    ASSERT_NE(wall, 0u);
    s.br.shatter(wall, glm::vec3(0.0f), 0.0f);
    for (uint32_t c = 0; c < 40; ++c) {
        const auto b = s.br.bodyOf(wall, c);
        ASSERT_NE(b, khy::RigidWorld::kNoBody) << "piece " << c << " of " << s.br.bodyCount(wall) << " bodies";
        EXPECT_NEAR(s.w.mass(b), mass[c], mass[c] * 1e-5f) << "piece " << c;
    }
}

// A hull asked for by key twice is built once; a key with other corners' rounding or density is built again for them.
TEST(BreakCost, AHullByKeyIsBuiltOnce) {
    Scene s;
    std::vector<glm::vec3> box;
    box.reserve(8);
    for (int k = 0; k < 8; ++k) box.push_back(glm::vec3(float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1)) * 0.5f);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::ConvexHull;
    d.partRefs = { &box };
    d.hullKey = 42;
    const size_t before = s.w.hullBuildCount();
    ASSERT_NE(s.w.add(d), khy::RigidWorld::kNoBody);
    ASSERT_NE(s.w.add(d), khy::RigidWorld::kNoBody);
    EXPECT_EQ(s.w.hullBuildCount(), before + 1);
    d.density = 2000.0f;
    const auto heavy = s.w.add(d);
    ASSERT_NE(heavy, khy::RigidWorld::kNoBody);
    EXPECT_EQ(s.w.hullBuildCount(), before + 2);
    EXPECT_NEAR(s.w.mass(heavy), 2000.0f * 0.125f, 2.0f);
    // Prepared ahead: nothing left to build, and a part too small for a hull is skipped.
    std::vector<glm::vec3> tiny(box.begin(), box.begin() + 3);
    EXPECT_EQ(s.w.prepareHulls({ &box, &tiny }, { 42, 43 }, d.hullRadius, d.density), 0u);
    EXPECT_EQ(s.w.prepareHulls({ &box }, { 42, 43 }, d.hullRadius, d.density), 0u) << "keys and parts must pair up";
    // A key whose points are too few makes no body.
    khy::RigidWorld::BodyDesc bad = d;
    bad.partRefs = { &tiny };
    bad.hullKey = 44;
    EXPECT_EQ(s.w.add(bad), khy::RigidWorld::kNoBody);
    // Points given as points (not by reference) work the same.
    khy::RigidWorld::BodyDesc byPoints = d;
    byPoints.partRefs.clear();
    byPoints.points = box;
    byPoints.hullKey = 45;
    EXPECT_NE(s.w.add(byPoints), khy::RigidWorld::kNoBody);
    EXPECT_EQ(s.w.hullBuildCount(), before + 3);
    // Enough points but all in one spot: Jolt makes no hull, the key is forgotten and the body is refused.
    std::vector<glm::vec3> spot(8, glm::vec3(0.25f));
    EXPECT_EQ(s.w.prepareHulls({ &spot }, { 46 }, d.hullRadius, d.density), 0u);
    khy::RigidWorld::BodyDesc flat = d;
    flat.partRefs = { &spot };
    flat.hullKey = 46;
    EXPECT_EQ(s.w.add(flat), khy::RigidWorld::kNoBody);
    // A shared hull (by shareKey) still counts as a hull built.
    khy::RigidWorld::BodyDesc shared;
    shared.shape = khy::RigidWorld::Shape::ConvexHull;
    shared.points = box;
    shared.shareKey = "break-cost-box";
    const size_t beforeShared = s.w.hullBuildCount();
    ASSERT_NE(s.w.add(shared), khy::RigidWorld::kNoBody);
    ASSERT_NE(s.w.add(shared), khy::RigidWorld::kNoBody);
    EXPECT_EQ(s.w.hullBuildCount(), beforeShared + 1);
}

TEST(BreakCost, AWallBrokenIntoEveryPieceAtOnce) {
    const size_t pieces = wallCut().chunks.size();
    ASSERT_GT(pieces, 400u);
    double addMs = 1e9, shatterMs = 1e9, blastMs = 1e9;
    size_t shattered = 0, blasted = 0;
    for (int run = 0; run < 3; ++run) { // the fastest of three: the machine's noise out
        Scene s;
        khy::RigidBreakables::Options o;
        o.strength = 50.0f;
        auto t = Clock::now();
        const auto wall = s.br.add(wallCut(), glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
        addMs = std::min(addMs, msSince(t));
        ASSERT_NE(wall, 0u);
        const size_t hullsAtLoad = s.w.hullBuildCount();
        EXPECT_GE(hullsAtLoad, pieces) << "every piece's hull made while loading";
        t = Clock::now();
        shattered = s.br.shatter(wall, glm::vec3(0.0f, 0.0f, 1.0f), 2.0f);
        shatterMs = std::min(shatterMs, msSince(t));
        EXPECT_EQ(shattered, pieces) << "every piece its own body";
        EXPECT_EQ(s.w.hullBuildCount(), hullsAtLoad) << "a break makes bodies, not hulls (G468)";

        Scene b;
        const auto wall2 = b.br.add(wallCut(), glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
        ASSERT_NE(wall2, 0u);
        const size_t hulls = b.w.hullBuildCount();
        t = Clock::now();
        blasted = b.br.blast(glm::vec3(0.0f, 1.5f, -0.3f), 3.0e6f, 2.5f);
        blastMs = std::min(blastMs, msSince(t));
        EXPECT_GT(blasted, 0u);
        EXPECT_EQ(b.w.hullBuildCount(), hulls) << "no hull built in the blast";
    }
    std::printf("break cost: %zu pieces; add %.1f ms; shatter %.1f ms (%zu bodies, %.3f ms a body); blast %.1f ms (%zu broken)\n", pieces,
                addMs, shatterMs, shattered, shatterMs / double(std::max<size_t>(shattered, 1)), blastMs, blasted);
}

// The hulls a break still builds while playing (PC n128 KD meteor: 76 in frame 2, 95 in frame 3): only the pieces a hit
// cuts just then (Options::fracture, RigidBreakables::fractureAt: the meteor's crushes). Those shapes did not exist at
// load, so no load-time cache can hold them; every piece the break only parts from the rest (bonds) keeps its hull.
TEST(BreakCost, OnlyPiecesCutByAHitBuildHullsWhilePlaying) {
    Scene s;
    s.br.maxBodiesPerObject = 0;
    khy::RigidBreakables::Options o;
    o.strength = 50.0f;
    o.fracture.enabled = true;
    const auto wall = s.br.add(wallCut(), glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
    ASSERT_NE(wall, 0u);
    const size_t atLoad = s.w.hullBuildCount();
    const size_t cutBefore = s.br.fracturePieces();
    const size_t made = s.br.fractureAt(wall, glm::vec3(0.0f, 1.5f, -0.1f), glm::vec3(0.0f, 0.0f, 1.0f), 5.0e4f, 40.0f, 0.3f);
    ASSERT_GT(made, 0u) << "the hit cut pieces";
    EXPECT_EQ(s.br.fracturePieces() - cutBefore, made);
    const size_t built = s.w.hullBuildCount() - atLoad;
    EXPECT_EQ(built, made) << "one hull for each piece cut now, none for the rest";
    std::printf("break cost: a hit cut %zu pieces, %zu hulls built\n", made, built);
    // Breaking it apart afterwards (no cutting) builds none: every piece, the new ones too, has its hull by key.
    const size_t afterCut = s.w.hullBuildCount();
    s.br.shatter(wall, glm::vec3(0.0f), 0.0f);
    EXPECT_EQ(s.w.hullBuildCount(), afterCut);
}

// G450: the live-piece cap. A wall shattered into every piece, then left to fall: with the cap at the phone's 250 the
// loose pieces stay under it and the step is cheaper than with the engine default's room for all of them; the wall's
// chunks still all broke (money and house % count chunks, not bodies).
TEST(BreakCost, ThePhonesLivePieceCapKeepsFewerBodiesThanTheDefault) {
    struct Result { size_t shattered, bodies, debris; double ms; };
    auto run = [](size_t cap) {
        Scene s;
        s.br.maxBodiesPerObject = 0;
        s.br.maxDebris = cap;
        khy::RigidBreakables::Options o;
        o.strength = 50.0f;
        const auto wall = s.br.add(wallCut(), glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
        const size_t shattered = s.br.shatter(wall, glm::vec3(0.0f, 0.0f, 1.0f), 2.0f);
        const auto t = Clock::now();
        for (int i = 0; i < 90; ++i) {
            s.w.step(1.0f / 60.0f);
            s.br.step(1.0f / 60.0f, s.w.takeContacts());
        }
        return Result{ shattered, s.br.bodyCount(wall), s.br.debrisCount(), msSince(t) };
    };
    const Result all = run(100000), phone = run(250);
    EXPECT_EQ(all.shattered, phone.shattered) << "the same break";
    EXPECT_LE(phone.debris, 250u);
    EXPECT_GT(all.debris, 250u) << "the default keeps what the cap drops";
    EXPECT_LT(phone.bodies, all.bodies);
    std::printf("live-piece cap: %zu pieces broke; no cap %zu bodies %.1f ms for 90 steps; cap 250 %zu bodies %.1f ms\n", all.shattered, all.bodies, all.ms, phone.bodies, phone.ms);
}
