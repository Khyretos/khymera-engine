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
        t = Clock::now();
        shattered = s.br.shatter(wall, glm::vec3(0.0f, 0.0f, 1.0f), 2.0f);
        shatterMs = std::min(shatterMs, msSince(t));
        EXPECT_EQ(shattered, pieces) << "every piece its own body";

        Scene b;
        const auto wall2 = b.br.add(wallCut(), glm::vec3(0.0f, 1.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
        ASSERT_NE(wall2, 0u);
        t = Clock::now();
        blasted = b.br.blast(glm::vec3(0.0f, 1.5f, -0.3f), 3.0e6f, 2.5f);
        blastMs = std::min(blastMs, msSince(t));
        EXPECT_GT(blasted, 0u);
    }
    std::printf("break cost: %zu pieces; add %.1f ms; shatter %.1f ms (%zu bodies, %.3f ms a body); blast %.1f ms (%zu broken)\n", pieces,
                addMs, shatterMs, shattered, shatterMs / double(std::max<size_t>(shattered, 1)), blastMs, blasted);
}
