// Cloth pass timing without a window (task 134b): the demo's Bed scene,
// laid out as ClothSettle.TheBedsLayersStayOnTopOfEachOther lays it out,
// stepped for 10 s on Jolt's threads. ClothBench.DISABLED_Bed measures, it
// doesn't check. Run:
//   khy_tests --gtest_also_run_disabled_tests --gtest_filter='ClothBench.*'
// and compare two builds, or one build with a switch (KHY_CLOTH_NARROW_LOOK=0).
// The hash at the end is of every vertex position: the same for two runs
// that simulated the same cloth.

#include "khy/Cloth.h"
#include "khy/Parse.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

uint64_t hashPositions(const std::vector<glm::vec3>& p, uint64_t h) {
    for (const glm::vec3& v : p) {
        uint32_t bits[3];
        std::memcpy(bits, &v, sizeof(bits));
        for (uint32_t b : bits) h = (h ^ b) * 1099511628211ull;
    }
    return h;
}

} // namespace

namespace {

void setVar(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

struct BedRun {
    uint64_t hash = 0;
    std::vector<double> pass;
    double narrow = 0.0, search = 0.0, broad = 0.0, wall = 0.0;
    int updates = 0;
};

BedRun runBed(int threads, int updates) {
    BedRun r;
    r.updates = updates;
    khy::RigidWorld::Settings st;
    st.threads = threads;
    khy::RigidWorld w(st);
    auto box = [&](const glm::vec3& c, const glm::vec3& h) {
        khy::RigidWorld::BodyDesc b;
        b.motion = khy::RigidWorld::Motion::Static;
        b.halfExtents = h;
        b.position = c;
        w.add(b);
    };
    box(glm::vec3(0.0f, 0.18f, 0.0f), glm::vec3(1.05f, 0.18f, 0.8f));
    box(glm::vec3(0.0f, 0.46f, 0.0f), glm::vec3(1.0f, 0.1f, 0.76f));
    box(glm::vec3(-1.1f, 0.6f, 0.0f), glm::vec3(0.05f, 0.6f, 0.82f));
    std::vector<khy::RigidWorld::ClothId> ids;
    for (float z : { -0.36f, 0.36f }) {
        khy::ClothDesc pillow;
        pillow.mesh = khy::clothPillow(glm::vec3(-0.74f, 0.6f, z), glm::vec3(0.17f, 0.02f, 0.29f), 0.035f);
        pillow.fabric = khy::clothFabric("cotton");
        pillow.fabric.density = 1.6f;
        pillow.fill = 300.0f;
        ids.push_back(w.addCloth(pillow));
    }
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0.15f, 1.1f, 0.0f), 2.1f, 2.1f, 46, 46, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    ids.push_back(w.addCloth(blanket));
    for (int i = 0; i < updates; ++i) {
        if (i == 150) {
            khy::ClothDesc sheet;
            sheet.mesh = khy::clothGrid(glm::vec3(0.25f, 1.3f, 0.05f), 1.5f, 1.5f, 32, 32, glm::normalize(glm::vec3(1, 0, 0.3f)), glm::normalize(glm::vec3(-0.3f, 0, 1)));
            sheet.fabric = khy::clothFabric("silk");
            ids.push_back(w.addCloth(sheet));
        }
        if (i == 300) {
            khy::ClothDesc throwCloth;
            throwCloth.mesh = khy::clothGrid(glm::vec3(0.3f, 1.4f, -0.1f), 1.0f, 1.0f, 22, 22, glm::normalize(glm::vec3(1, 0, -0.5f)), glm::normalize(glm::vec3(0.5f, 0, 1)));
            throwCloth.fabric = khy::clothFabric("denim");
            ids.push_back(w.addCloth(throwCloth));
        }
        const auto t0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        r.wall += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const khy::ClothStepParts parts = w.lastClothParts();
        if (w.lastClothPasses() == 0) continue;
        r.pass.push_back(w.lastClothMs());
        r.narrow += parts.narrow;
        r.search += parts.search;
        r.broad += parts.broad;
    }
    r.hash = 1469598103934665603ull;
    std::vector<glm::vec3> p;
    for (const auto id : ids) {
        w.clothPositions(id, p);
        r.hash = hashPositions(p, r.hash);
    }
    return r;
}

} // namespace

TEST(ClothBench, DISABLED_Bed) {
    const int threads = std::getenv("KHY_BENCH_THREADS") ? khy::toInt(std::getenv("KHY_BENCH_THREADS")) : -1;
    BedRun r = runBed(threads, std::getenv("KHY_BENCH_SECS") ? khy::toInt(std::getenv("KHY_BENCH_SECS")) * 60 : 600);
    std::vector<double>& pass = r.pass;
    const double narrow = r.narrow, search = r.search, broad = r.broad, wall = r.wall;
    const int total = r.updates;
    const uint64_t h = r.hash;
    std::sort(pass.begin(), pass.end());
    const size_t n = pass.size();
    double sum = 0.0;
    for (double x : pass) sum += x;
    std::printf("[ bench ] bed: %zu awake updates; pass mean %.2f p95 %.2f max %.2f ms; per awake update narrow %.2f search %.2f broad %.2f; step wall mean %.2f ms; hash %016llx\n",
                n, n ? sum / double(n) : 0.0, n ? pass[n * 95 / 100] : 0.0, n ? pass.back() : 0.0, n ? narrow / double(n) : 0.0, n ? search / double(n) : 0.0,
                n ? broad / double(n) : 0.0, wall / double(total), static_cast<unsigned long long>(h));
}

// Task 134b: the narrow passes after the first look on the threads first
// and test only what said yes, or what an earlier pair of the same pass
// moved. The same cloth, bit for bit, as every pair tested
// (KHY_CLOTH_NARROW_LOOK=0, read when the world gets its first cloth): the
// bed, through the sheet's and the throw's landings, on 4 threads.
TEST(Cloth, NarrowLookGivesTheSameBed) {
    setVar("KHY_CLOTH_NARROW_LOOK", "0");
    const BedRun all = runBed(4, 420);
    setVar("KHY_CLOTH_NARROW_LOOK", "");
    const BedRun looked = runBed(4, 420);
    EXPECT_GT(all.pass.size(), 200u) << "the bed hardly woke: the test no longer tests it";
    EXPECT_EQ(looked.hash, all.hash) << "the bed ended differently with the look than with every pair tested";
}

// Task 134c: the first narrow pass runs in tiles on the threads
// (ClothSystem::tiledPass): pairs of one colour of tiles share no vertex,
// so the order the threads take them in can't matter. The same bed, bit
// for bit, with no worker threads as with four.
TEST(Cloth, TiledPassGivesTheSameBedOnAnyThreads) {
    setVar("KHY_CLOTH_TILES", "1"); // (off by default: ClothSystem::tiledPass)
    const BedRun one = runBed(0, 420);
    const BedRun four = runBed(4, 420);
    setVar("KHY_CLOTH_TILES", "");
    EXPECT_GT(one.pass.size(), 200u) << "the bed hardly woke: the test no longer tests it";
    EXPECT_EQ(four.hash, one.hash) << "the bed ended differently on four threads than on none";
}
