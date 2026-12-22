// The Kontact bench (G806, SHAPE-4 of the Kontact report; tests/KontactHeap.h). The quick tests check the new box and capsule parts
// of a body (BodyDesc::primitives) and that each kind of tray holds or refuses a ball as it should; the bench (KHY_BENCH_KONTACT=1)
// drops 200 trays of each kind into a heap and prints ms per step, memory, how many are still awake and how many fell through.
// KHY_BENCH_KONTACT_COUNT (200), KHY_BENCH_KONTACT_THREADS (0 = one thread, as khy_bench and a phone's physics core; -1 = cores - 1).
#include "KontactHeap.h"
#include "khy/Parse.h"
#include "khy/Platform.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using namespace kontact_heap;

// A 0.2 m ball dropped into one tray of kind k standing on a floor: its height after 3 s.
float ballIn(Kind k) {
    khy::RigidWorld w;
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(10.0f, 0.5f, 10.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    const TriMesh m = tray();
    const khy::shapecook::Result cooked = k == Kind::Cooked ? khy::shapecook::cook(m.points, m.indices, {}) : khy::shapecook::Result{};
    khy::RigidWorld::BodyDesc d = shapeOf(m, k, cooked);
    d.motion = khy::RigidWorld::Motion::Static;
    if (w.add(d) == khy::RigidWorld::kNoBody) return -1.0f;
    khy::RigidWorld::BodyDesc b;
    b.shape = Shape::Sphere;
    b.radius = 0.1f;
    b.position = glm::vec3(0.1f, 1.2f, 0.05f);
    const auto ball = w.add(b);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    return w.position(ball).y;
}

int envInt(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return v && *v ? khy::toInt(v) : fallback;
}

} // namespace

TEST(KontactBench, BoxAndCapsulePartsMakeOneBody) {
    khy::RigidWorld w;
    khy::RigidWorld::BodyDesc d;
    d.shape = Shape::Compound;
    d.primitives = handBoxes();
    const auto boxes = w.add(d);
    EXPECT_NE(boxes, khy::RigidWorld::kNoBody);
    d.primitives = edgeCapsules();
    EXPECT_NE(w.add(d), khy::RigidWorld::kNoBody) << "capsules";
    d.primitives = {};
    EXPECT_EQ(w.add(d), khy::RigidWorld::kNoBody) << "a compound with no parts at all";
    d.parts = {{glm::vec3(0.0f), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1)}};
    d.primitives = {box(glm::vec3(2.0f, 0.0f, 0.0f), glm::vec3(0.2f))};
    EXPECT_NE(w.add(d), khy::RigidWorld::kNoBody) << "hulls and boxes in one body";
}

TEST(KontactBench, AHollowTrayHoldsABallOnlyWhenItsShapeKeepsTheHollow) {
    // One wrap is solid: the ball stays on the lid that isn't there (0.5 m up + its radius). Boxes, the map and the cooked parts keep
    // the hollow: it rolls in and lies on the floor (4 cm + 0.1).
    for (Kind k : kKinds) {
        const float y = ballIn(k);
        std::printf("[ kontact ] ball dropped into the tray, %s: rests at %.3f m\n", kindName(k), double(y));
        if (k == Kind::Capsules10 || k == Kind::Wraps5) continue; // a cage and coarse pieces: printed only
        if (k == Kind::Wrap1) EXPECT_GT(y, 0.55f) << kindName(k);
        else EXPECT_LT(y, 0.2f) << kindName(k);
    }
}

TEST(KontactBench, Heap) {
    if (!std::getenv("KHY_BENCH_KONTACT")) GTEST_SKIP() << "KHY_BENCH_KONTACT=1 runs the Kontact heap bench";
    const int count = std::max(1, envInt("KHY_BENCH_KONTACT_COUNT", 200));
    const int threads = envInt("KHY_BENCH_KONTACT_THREADS", 0);
    const int steps = 600; // 10 s at 60 Hz: falling, the heap forming, settling
    std::printf("[ kontact ] kind       | parts | add ms  | step ms (all) | falling 0-2 s | settling 8-10 s | worst ms | mem KB | awake | fell | threads %d, %d trays\n",
                threads, count);
    for (Kind k : kKinds) {
        const double mem0 = khy::platform::residentMemoryMb();
        const auto t0 = std::chrono::steady_clock::now();
        Heap h = heap(k, count, threads);
        const double addMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        double total = 0.0, early = 0.0, late = 0.0, worst = 0.0;
        for (int i = 0; i < steps; ++i) {
            const auto s0 = std::chrono::steady_clock::now();
            h.world->step(1.0f / 60.0f);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
            total += ms;
            if (i < 120) early += ms;
            if (i >= steps - 120) late += ms;
            worst = std::max(worst, ms);
        }
        const long memKb = long((khy::platform::residentMemoryMb() - mem0) * 1024.0);
        int fell = 0;
        for (auto id : h.trays)
            if (h.world->position(id).y < -0.5f) ++fell;
        std::printf("[ kontact ] %-10s | %5zu | %7.1f | %13.3f | %13.3f | %15.3f | %8.2f | %6ld | %5zu | %4d\n", kindName(k), h.parts, addMs,
                    total / steps, early / 120.0, late / 120.0, worst, memKb, h.world->activeBodyCount(), fell);
        EXPECT_EQ(fell, 0) << kindName(k);
    }
}
