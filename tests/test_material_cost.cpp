// What materials and breaking cost (Kees 2026-11-28: "is it worth it? is the performance measured?").
// KHY_BENCH_MATERIALS=1 ./khy_tests --gtest_filter=MaterialCost.*  prints the numbers; without it only a quick check.
// Per material: making a 0.6 m box from a model (voxels, fracture bake), breaking it (a blast), its pieces, the
// physics step with 1, 10 and 50 of them broken and lying about, a dent and a fold on a whole cardboard box, and
// MaterialInfo::impact.
#include "TimingBudget.h"
#include "khy/Dents.h"
#include "khy/MaterialLibrary.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/net/ScriptSpawns.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

std::shared_ptr<khy::BreakableLook> boxModel(float size) {
    auto look = std::make_shared<khy::BreakableLook>();
    const khy::Dents fine = khy::Dents::box(glm::vec3(size), 12); // 12 squares a side: a game prop's few hundred triangles
    for (uint32_t i : fine.indices()) {
        khy::Vertex v{};
        v.position = fine.positions()[i];
        v.normal = fine.normals()[i];
        look->corners.push_back(v);
    }
    look->size = glm::vec3(size);
    return look;
}

struct Scene {
    khy::RigidWorld world;
    khy::ScriptBreakables sb{ world };
    Scene() {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
    }
    void step() {
        world.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, world.takeContacts());
    }
};

struct Row {
    std::string material;
    double makeMs = 0.0, breakMs = 0.0;
    size_t pieces = 0;
    double step1 = 0.0, step10 = 0.0, step50 = 0.0, worst50 = 0.0;
};

// N props of `material`, each broken by a blast, then 120 steps: the average and worst step.
void broken(const char* material, int n, double& avg, double& worst, Row* row) {
    Scene s;
    const auto look = boxModel(0.6f);
    std::vector<uint32_t> ids;
    double make = 0.0, brk = 0.0;
    for (int i = 0; i < n; ++i) {
        khy::script_net::RigidBoxSpawn d;
        d.size = glm::vec3(0.6f);
        d.position = glm::vec3(float(i % 10) * 1.5f - 7.0f, 0.31f, float(i / 10) * 1.5f - 4.0f);
        d.armSeconds = 0.0f;
        d.chunk = 0.15f;
        const auto t0 = Clock::now();
        ids.push_back(s.sb.make(d, "bench", false, look, material));
        make += msSince(t0);
    }
    for (int i = 0; i < 10; ++i) s.step();
    for (size_t i = 0; i < ids.size(); ++i) {
        const glm::vec3 at = s.world.position(s.sb.rigid().bodyOf(ids[i], 0));
        const auto t0 = Clock::now();
        s.sb.rigid().blast(at + glm::vec3(0.0f, 0.1f, 0.35f), 400.0f, 0.6f, 2.0f);
        brk += msSince(t0);
    }
    avg = worst = 0.0;
    for (int i = 0; i < 120; ++i) {
        const auto t0 = Clock::now();
        s.step();
        const double ms = msSince(t0);
        avg += ms / 120.0;
        worst = std::max(worst, ms);
    }
    if (row) {
        row->makeMs = make / double(n);
        row->breakMs = brk / double(n);
        size_t bodies = 0;
        for (uint32_t id : ids) bodies += s.sb.rigid().bodyCount(id);
        row->pieces = bodies / size_t(n);
    }
}

} // namespace

TEST(MaterialCost, Benchmark) {
    const bool full = std::getenv("KHY_BENCH_MATERIALS") != nullptr;
    const char* materials[] = { "cardboard", "plastic", "concrete", "stone", "wood", "glass" };
    std::vector<Row> rows;
    for (const char* m : materials) {
        Row r;
        r.material = m;
        double worst = 0.0;
        broken(m, 1, r.step1, worst, &r);
        if (full) {
            broken(m, 10, r.step10, worst, nullptr);
            broken(m, 50, r.step50, r.worst50, nullptr);
        }
        rows.push_back(r);
        if (!full) break;
    }
    std::printf("[ cost ] material   make ms  break ms  pieces  step ms: 1 broken  10 broken  50 broken (worst)\n");
    for (const Row& r : rows)
        std::printf("[ cost ] %-10s %7.2f  %8.2f  %6zu  %16.2f  %9.2f  %9.2f (%.2f)\n", r.material.c_str(), r.makeMs, r.breakMs, r.pieces, r.step1, r.step10,
                    r.step50, r.worst50);
    EXPECT_GT(rows.front().pieces, 1u);

    // A whole cardboard box caving in: a dent and a fold on its model (khy::Dents), and the rule itself.
    Scene s;
    khy::script_net::RigidBoxSpawn d;
    d.size = glm::vec3(0.6f);
    d.position = glm::vec3(0.0f, 0.31f, 0.0f);
    const uint32_t box = s.sb.make(d, "bench", false, boxModel(0.6f), "cardboard");
    const int hits = full ? 200 : 10;
    const auto t0 = Clock::now();
    for (int i = 0; i < hits; ++i)
        s.sb.dentBreakable(box, glm::vec3(float(i % 5) * 0.1f - 0.2f, 0.31f, 0.3f), glm::vec3(0.0f, 0.0f, -6.0f), 2.0f, 0.1f);
    const double dentUs = msSince(t0) * 1000.0 / hits;
    std::vector<khy::ScriptBreakables::BucketChange> changed;
    const auto t1 = Clock::now();
    s.sb.meshBuckets(changed);
    const double redrawUs = msSince(t1) * 1000.0;
    const khy::MaterialInfo* steel = khy::MaterialLibrary::shared().find("steel");
    khy::MaterialInfo::Impact blow;
    blow.mass = 0.16f;
    blow.radius = 0.036f;
    blow.speed = 30.0f;
    blow.thickness = 0.002f;
    float sink = 0.0f;
    const int calls = 100000;
    const auto t2 = Clock::now();
    for (int i = 0; i < calls; ++i) {
        blow.speed = 30.0f + float(i & 7);
        sink += steel->impact(blow).depth;
    }
    const double ruleNs = msSince(t2) * 1.0e6 / calls;
    std::printf("[ cost ] cardboard box (%zu corners): a dent + fold %.1f us, its model made again for drawing %.1f us; "
                "MaterialInfo::impact %.1f ns (%g)\n",
                boxModel(0.6f)->corners.size(), dentUs, redrawUs, ruleNs, double(sink > 0.0f));
    // 0.19 ms in an optimised build, 4.3 ms in an unoptimised one (kireserver, 22 December 2026).
    EXPECT_LT(dentUs, khy_test::timingLimitMs(1000.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs)); // room on a loaded machine
}
