// khy_bench: the engine's headless CPU benchmark suite (issue #18,
// docs/BENCHMARKS.md). No window, no GPU: each case builds a fixed,
// seeded workload from the engine's own pure-logic code (the same code
// the unit tests cover), times it, and the whole run is written as one
// khy::BenchmarkReport (.json + .txt).
//
//   khy_bench                     every case, default repeats
//   khy_bench --quick             fewer repeats (smoke run, CI on PRs)
//   khy_bench --filter rigid      only cases whose name contains "rigid"
//   khy_bench --list              print the cases and exit
//   khy_bench --out DIR           report directory (default: $KHY_BENCH_DIR, else runtime/benchmark/)
//
// Every case runs single-threaded on purpose: the numbers track the
// code, not the runner's core count, so a change in them means the code
// got faster or slower. (Thread scaling is tools/run_physics_benchmarks.cmake's job.)
//
// Each case reports the median and p95 of its timed repeats in ms, plus a
// checksum of what it computed. The checksum keeps the optimizer from
// deleting the work, and a changed checksum between two runs of the same
// commit means the workload isn't deterministic, which is itself a bug.

#include "khy/AudioMixer.h"
#include "khy/RoomAcoustics.h"
#if KHY_ENABLE_VOICE
#include "khy/voice/VoiceCleaner.h"
#include "khy/voice/VoiceCodec.h"
#endif
#if KHY_ENABLE_STEAM_AUDIO
#include "khy/SteamAudioSpatializer.h"
#endif
#include "khy/BenchmarkReport.h"
#include "khy/FracturePattern.h"
#include "khy/ImpactSynth.h"
#include "khy/JigglePhysics.h"
#include "khy/JiggleTissue.h"
#include "khy/LightProbes.h"
#include "khy/ProbeTransfer.h"
#include "khy/MpmWater.h"
#include "khy/ParticleFluid.h"
#include "khy/ResourceGovernor.h"
#include "khy/RuntimeFolder.h"
#include "khy/RigidWorld2D.h"
#include "khy/TaskPool.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"
#include "khy/net/BitStream.h"
#include "khy/net/BodyDeltas.h"
#if KHY_ENABLE_JOLT
#include "khy/RigidWorld.h"
#include "KontactHeap.h" // tests/: the Kontact heap (G806), shared with tests/test_kontact_bench.cpp
#endif
#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"
#endif

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <spdlog/async.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

// A benchmark case: `setup` builds the workload (not timed) and returns
// the timed body. One call of the body is one sample.
struct Case {
    const char* name;
    const char* what; // one line, for the report and --list
    int repeats;      // timed samples in a full run (--quick divides by 4)
    std::function<std::function<double()>()> setup;
};

// Deterministic random numbers (same crates, same seeds on every machine).
struct Lcg {
    uint32_t s;
    float next() {
        s = s * 1664525u + 1013904223u;
        return float(s >> 8) / 16777216.0f;
    }
};

khy::TetMeshData voxelBox(glm::vec3 size, float cell) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    return khy::voxelizeToTets(p, idx, cell, 1000000).mesh;
}

std::vector<Case> makeCases() {
    std::vector<Case> cases;

#if KHY_ENABLE_JOLT
    // 400 crates dropped in a heap on a floor: one sample = one 60 Hz step,
    // taken while they fall, collide and pile up (the stress test's crate
    // rain, without the renderer).
    cases.push_back({ "rigid_crates_400", "Jolt: one 60 Hz step of 400 falling, piling crates (1 thread)", 240, [] {
        auto w = std::make_shared<khy::RigidWorld>([] {
            khy::RigidWorld::Settings s;
            s.threads = 0;
            return s;
        }());
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w->add(g);
        Lcg r{ 12345u };
        for (int i = 0; i < 400; ++i) {
            khy::RigidWorld::BodyDesc d;
            d.halfExtents = glm::vec3(0.2f + 0.25f * r.next());
            d.density = 250.0f;
            d.position = glm::vec3((r.next() - 0.5f) * 6.0f, 1.0f + float(i) * 0.05f, (r.next() - 0.5f) * 6.0f);
            d.rotation = glm::angleAxis(r.next() * 6.2832f, glm::normalize(glm::vec3(r.next() - 0.5f, 1.0f, r.next() - 0.5f)));
            w->add(d);
        }
        return std::function<double()>([w] {
            w->step(1.0f / 60.0f);
            return double(w->activeBodyCount());
        });
    } });

    // The Kontact heap (G806, tests/KontactHeap.h): 200 open trays dropped into a heap, each tray one of six collision shapes (one
    // wrap, five wraps, ten boxes, ten capsules, the distance map, the shape cook's parts). One sample = one 60 Hz step; 600 samples
    // cover the fall, the heap forming and settling (the median is the heap's typical step, p95 its busiest). One thread, so the
    // same case on a phone (khy_bench built for Android, run by adb) says what one of its cores pays.
    struct KontactCase { const char* name; const char* what; kontact_heap::Kind kind; };
    static const KontactCase kKontact[] = {
        { "kontact_heap_wrap1_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each one convex wrap (1 thread)", kontact_heap::Kind::Wrap1 },
        { "kontact_heap_wraps5_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each five convex pieces (1 thread)", kontact_heap::Kind::Wraps5 },
        { "kontact_heap_boxes10_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each ten boxes (1 thread)", kontact_heap::Kind::Boxes10 },
        { "kontact_heap_capsules10_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each ten capsules (1 thread)", kontact_heap::Kind::Capsules10 },
        { "kontact_heap_map_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each its distance map (1 thread)", kontact_heap::Kind::Map },
        { "kontact_heap_cooked_200", "Kontact: one 60 Hz step of a heap of 200 open trays, each the shape cook's parts (1 thread)", kontact_heap::Kind::Cooked },
    };
    for (const KontactCase& kc : kKontact) {
        const kontact_heap::Kind k = kc.kind;
        cases.push_back({ kc.name, kc.what, 600, [k] {
            auto h = std::make_shared<kontact_heap::Heap>(kontact_heap::heap(k, 200, 0));
            return std::function<double()>([h] {
                h->world->step(1.0f / 60.0f);
                return double(h->world->activeBodyCount());
            });
        } });
    }

    // The Kontact bodies lane (G807, khy/net/BodyDeltas.h): one 30 Hz tick of 48 moving bodies written as deltas against the
    // client's ack and read back (what a host pays per client and a phone per packet). The checksum is the packet's bytes.
    cases.push_back({ "kontact_deltas_48", "Kontact: write and read one tick of 48 moving bodies as deltas (BodyDeltas)", 2000, [] {
        struct Lane {
            khy::net::BodyDeltaWriter w;
            khy::net::BodyDeltaReader r;
            std::vector<khy::net::NetBodyState> bodies;
            uint32_t tick = 0;
        };
        auto lane = std::make_shared<Lane>();
        Lcg rng{ 4242u };
        for (int i = 0; i < 48; ++i) {
            khy::net::NetBodyState b;
            b.id = static_cast<uint16_t>(10 + 2 * i);
            b.position = glm::vec3((rng.next() - 0.5f) * 20.0f, 1.0f + rng.next() * 3.0f, (rng.next() - 0.5f) * 20.0f);
            lane->bodies.push_back(b);
        }
        return std::function<double()>([lane] {
            ++lane->tick;
            for (size_t i = 0; i < lane->bodies.size(); ++i) {
                lane->bodies[i].position.x += 0.1f;
                lane->bodies[i].rotation = glm::angleAxis(0.03f * static_cast<float>(lane->tick + i), glm::vec3(0.0f, 1.0f, 0.0f));
            }
            const std::vector<uint8_t> p = lane->w.write(lane->tick, lane->bodies);
            lane->r.read(p.data(), p.size());
            lane->w.ack(lane->r.newestTick());
            return static_cast<double>(p.size());
        });
    } });

    // Jiggle tissue (G262 r2, khy/JiggleTissue.h): one jogging woman's breasts and buttocks (4 parts), each solver. One
    // sample = one 60 fps frame of the body bobbing 3.5 cm at 2.7 Hz and swaying 3 cm at half that, so the parts never
    // rest. One thread: the same case on a phone (khy_bench for Android, by adb) is what a phone core pays per woman.
    struct TissueCase { const char* name; const char* what; khy::TissueKind kind; };
    static const TissueCase kTissue[] = {
        { "jiggle_tissue_springs_4", "Jiggle: one 60 fps frame of a jogging woman's breasts and buttocks (4 parts), springs", khy::TissueKind::Springs },
        { "jiggle_tissue_jolt_4", "Jiggle: one 60 fps frame of a jogging woman's breasts and buttocks (4 parts), Jolt soft bodies", khy::TissueKind::Jolt },
        { "jiggle_tissue_femfx_4", "Jiggle: one 60 fps frame of a jogging woman's breasts and buttocks (4 parts), FEMFX finite elements", khy::TissueKind::Femfx },
    };
    for (const TissueCase& tc : kTissue) {
        const khy::TissueKind kind = tc.kind;
        std::vector<khy::TissueZone> zones(4);
        for (size_t i = 2; i < 4; ++i) {
            zones[i].half = glm::vec3(0.075f, 0.075f, 0.048f);
            zones[i].spring.hz = glm::vec3(3.8f, 3.2f, 4.2f);
        }
        if (!khy::makeTissueSolver(kind, zones)) continue; // FEMFX not in this build
        cases.push_back({ tc.name, tc.what, 600, [kind, zones] {
            struct Run {
                std::unique_ptr<khy::TissueSolver> solver;
                std::vector<glm::mat4> frames;
                std::vector<glm::vec3> offsets;
                int frame = 0;
            };
            auto run = std::make_shared<Run>();
            run->solver = khy::makeTissueSolver(kind, zones);
            run->frames.assign(zones.size(), glm::mat4(1.0f));
            return std::function<double()>([run] {
                const float t = static_cast<float>(run->frame++) / 60.0f;
                const glm::vec3 body(0.03f * std::sin(t * 8.48f), 1.0f + 0.035f * std::sin(t * 16.96f), 0.0f);
                static const glm::vec3 kAt[4] = { { 0.09f, 0.3f, 0.12f }, { -0.09f, 0.3f, 0.12f }, { 0.08f, -0.12f, -0.1f }, { -0.08f, -0.12f, -0.1f } };
                for (size_t i = 0; i < run->frames.size(); ++i) {
                    glm::mat4 f(1.0f);
                    if (i >= 2) f = glm::rotate(f, 3.14159265f, glm::vec3(0, 1, 0)); // the buttocks face back
                    f[3] = glm::vec4(body + kAt[i], 1.0f);
                    run->frames[i] = f;
                }
                run->solver->update(run->frames, {}, 1.0f / 60.0f, run->offsets);
                double sum = 0.0;
                for (const glm::vec3& o : run->offsets) sum += double(o.y);
                return std::round(sum * 1.0e4);
            });
        } });
    }

    // Cloth (khy/Cloth.h): sheets of cotton dropped over spheres on a
    // floor, re-dropped every 2 s so they never fall asleep. One sample =
    // one 60 Hz step of the whole world. The protection level is in the
    // name: full (self and cloth-vs-cloth collision), basic, off.
    struct ClothCase { const char* name; const char* what; int pieces, res; khy::ClothProtection level; };
    for (const ClothCase cc : { ClothCase{ "cloth_1x32_full", "Jolt cloth: one 32x32 sheet draping a sphere, Full protection", 1, 32, khy::ClothProtection::Full },
                                ClothCase{ "cloth_1x32_basic", "Jolt cloth: one 32x32 sheet draping a sphere, Basic protection", 1, 32, khy::ClothProtection::Basic },
                                ClothCase{ "cloth_1x32_off", "Jolt cloth: one 32x32 sheet draping a sphere, no protection", 1, 32, khy::ClothProtection::Off },
                                ClothCase{ "cloth_16x24_full", "Jolt cloth: 16 sheets of 24x24 draping spheres, Full protection", 16, 24, khy::ClothProtection::Full },
                                ClothCase{ "cloth_16x24_basic", "Jolt cloth: 16 sheets of 24x24 draping spheres, Basic protection", 16, 24, khy::ClothProtection::Basic },
                                ClothCase{ "cloth_1x64_full", "Jolt cloth: one 64x64 blanket draping a sphere, Full protection", 1, 64, khy::ClothProtection::Full },
                                ClothCase{ "cloth_1x64_basic", "Jolt cloth: one 64x64 blanket draping a sphere, Basic protection", 1, 64, khy::ClothProtection::Basic } }) {
        cases.push_back({ cc.name, cc.what, 240, [cc] {
            auto w = std::make_shared<khy::RigidWorld>([] {
                khy::RigidWorld::Settings s;
                s.threads = 0;
                return s;
            }());
            khy::RigidWorld::BodyDesc g;
            g.motion = khy::RigidWorld::Motion::Static;
            g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
            g.position = glm::vec3(0.0f, -0.5f, 0.0f);
            w->add(g);
            auto ids = std::make_shared<std::vector<khy::RigidWorld::ClothId>>();
            const int side = int(std::ceil(std::sqrt(float(cc.pieces))));
            for (int i = 0; i < cc.pieces; ++i) {
                const int column = i % side, row = i / side;
                const glm::vec3 at(float(column) * 2.5f, 0.0f, float(row) * 2.5f);
                khy::RigidWorld::BodyDesc ball;
                ball.shape = khy::RigidWorld::Shape::Sphere;
                ball.motion = khy::RigidWorld::Motion::Static;
                ball.radius = 0.4f;
                ball.position = at + glm::vec3(0.0f, 0.4f, 0.0f);
                w->add(ball);
                khy::ClothDesc d;
                d.mesh = khy::clothGrid(at + glm::vec3(0.0f, 1.2f, 0.0f), 1.6f, 1.6f, cc.res, cc.res, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
                d.fabric = khy::clothFabric("cotton");
                d.protection = cc.level;
                ids->push_back(w->addCloth(d));
            }
            auto steps = std::make_shared<int>(0);
            return std::function<double()>([w, ids, steps] {
                if (++*steps % 120 == 0)
                    for (auto id : *ids) w->resetCloth(id);
                w->step(1.0f / 60.0f);
                std::vector<glm::vec3> p;
                w->clothPositions(ids->front(), p);
                return double(p[p.size() / 2].y);
            });
        } });
    }

    // A cape: a 32x32 sheet of wool pinned along its top edge to shoulders
    // that swing round and back, in a gusting wind. Mostly gently curved,
    // as a character's clothes are: what the protection level costs there.
    for (const ClothCase cc : { ClothCase{ "cloth_cape_full", "Jolt cloth: a 32x32 cape on swinging shoulders in wind, Full protection", 1, 32, khy::ClothProtection::Full },
                                ClothCase{ "cloth_cape_basic", "Jolt cloth: a 32x32 cape on swinging shoulders in wind, Basic protection", 1, 32, khy::ClothProtection::Basic } }) {
        cases.push_back({ cc.name, cc.what, 240, [cc] {
            auto w = std::make_shared<khy::RigidWorld>([] {
                khy::RigidWorld::Settings s;
                s.threads = 0;
                return s;
            }());
            khy::RigidWorld::BodyDesc g;
            g.motion = khy::RigidWorld::Motion::Static;
            g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
            g.position = glm::vec3(0.0f, -0.5f, 0.0f);
            w->add(g);
            khy::ClothDesc d;
            d.mesh = khy::clothGrid(glm::vec3(0.0f, 1.0f, -0.15f), 0.8f, 1.0f, cc.res, cc.res, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
            for (int i = 0; i < cc.res; ++i) d.pinned.push_back(uint32_t(i)); // the top row
            d.fabric = khy::clothFabric("wool");
            d.protection = cc.level;
            const auto id = std::make_shared<khy::RigidWorld::ClothId>(w->addCloth(d));
            auto t = std::make_shared<float>(0.0f);
            return std::function<double()>([w, id, t] {
                *t += 1.0f / 60.0f;
                const float turn = 1.2f * std::sin(*t * 2.1f);
                w->setClothJoints(*id, { glm::rotate(glm::mat4(1.0f), turn, glm::vec3(0, 1, 0)) });
                w->setWind(glm::vec3(2.0f + 2.0f * std::sin(*t * 0.7f), 0.0f, -3.0f));
                w->step(1.0f / 60.0f);
                std::vector<glm::vec3> p;
                w->clothPositions(*id, p);
                return double(p.back().y);
            });
        } });
    }

    // A satin tablecloth on a little table, stirred by a breeze so it never
    // sleeps: Jolt, the protection pass and, as drawn, the lift off the
    // table's edges and corners (clothPositions()).
    cases.push_back({ "cloth_table_wind_full", "Jolt cloth: a 28x28 satin tablecloth on a table in a breeze, Full protection, as drawn", 240, [] {
        auto w = std::make_shared<khy::RigidWorld>([] {
            khy::RigidWorld::Settings s;
            s.threads = 0;
            return s;
        }());
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w->add(g);
        khy::RigidWorld::BodyDesc table;
        table.motion = khy::RigidWorld::Motion::Static;
        table.halfExtents = glm::vec3(0.3f, 0.025f, 0.3f);
        table.position = glm::vec3(0.0f, 1.0f, 0.0f);
        w->add(table);
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(glm::vec3(0.0f, 1.5f, 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = khy::clothFabric("satin");
        d.wind = 0.4f;
        const auto id = std::make_shared<khy::RigidWorld::ClothId>(w->addCloth(d));
        w->setWind(glm::vec3(1.4f, 0.0f, 3.8f));
        for (int i = 0; i < 120; ++i) w->step(1.0f / 60.0f); // on the table
        auto p = std::make_shared<std::vector<glm::vec3>>();
        return std::function<double()>([w, id, p] {
            w->step(1.0f / 60.0f);
            w->clothPositions(*id, *p);
            return double(p->back().y);
        });
    } });

    // A bed: a wool blanket and a cotton sheet dropped on a mattress, again
    // every 3 s: layers pressed together, the protection pass's hardest job.
    cases.push_back({ "cloth_bed_layers_full", "Jolt cloth: a 32x32 wool blanket and 32x32 cotton sheet dropped on a mattress, Full protection", 240, [] {
        auto w = std::make_shared<khy::RigidWorld>([] {
            khy::RigidWorld::Settings s;
            s.threads = 0;
            return s;
        }());
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w->add(g);
        khy::RigidWorld::BodyDesc mattress;
        mattress.motion = khy::RigidWorld::Motion::Static;
        mattress.halfExtents = glm::vec3(1.0f, 0.15f, 0.75f);
        mattress.position = glm::vec3(0.0f, 0.3f, 0.0f);
        w->add(mattress);
        auto ids = std::make_shared<std::vector<khy::RigidWorld::ClothId>>();
        const char* fabrics[] = { "wool", "cotton" };
        for (int i = 0; i < 2; ++i) {
            khy::ClothDesc d;
            d.mesh = khy::clothGrid(glm::vec3(0.1f * float(i), 0.8f + 0.15f * float(i), 0.0f), 1.8f, 1.6f, 32, 32, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
            d.fabric = khy::clothFabric(fabrics[i]);
            ids->push_back(w->addCloth(d));
        }
        auto steps = std::make_shared<int>(0);
        return std::function<double()>([w, ids, steps] {
            if (++*steps % 180 == 0)
                for (auto id : *ids) w->resetCloth(id);
            w->step(1.0f / 60.0f);
            std::vector<glm::vec3> p;
            w->clothPositions(ids->back(), p);
            return double(p[p.size() / 2].y);
        });
    } });

    // Hair (khy/Hair.h): guide strands on heads that turn and nod in a
    // gusting wind, never asleep. One sample = one 60 Hz step of the whole
    // world (Jolt's rod solve, head collision, wind). What's drawn around
    // each guide is built on the GPU and costs nothing here.
    struct HairCase { const char* name; const char* what; int heads, guides; const char* style; };
    for (const HairCase hc : { HairCase{ "hair_1x100_straight", "Jolt hair: one head, 100 guide strands, straight 30 cm", 1, 100, "straight" },
                               HairCase{ "hair_1x400_long", "Jolt hair: one head, 400 guide strands, long 55 cm", 1, 400, "long" },
                               HairCase{ "hair_1x400_curly", "Jolt hair: one head, 400 guide strands, curly", 1, 400, "curly" },
                               HairCase{ "hair_8x200_long", "Jolt hair: 8 heads of 200 long guide strands", 8, 200, "long" },
                               HairCase{ "hair_1x200_3b", "Jolt hair: one head, 200 guide strands, type 3B ringlets", 1, 200, "3b" },
                               HairCase{ "hair_1x200_4c", "Jolt hair: one head, 200 guide strands, type 4C coils", 1, 200, "4c" },
                               HairCase{ "hair_1x200_bantu", "Jolt hair: one head, 200 guide strands, bantu knots", 1, 200, "bantu knots" },
                               HairCase{ "hair_1x160_braids", "Jolt hair: one head, 160 box braids (50 cm)", 1, 160, "box braids" },
                               HairCase{ "hair_1x160_cornrows", "Jolt hair: one head, cornrows (10 rows)", 1, 160, "cornrows" } }) {
        cases.push_back({ hc.name, hc.what, 240, [hc] {
            auto w = std::make_shared<khy::RigidWorld>([] {
                khy::RigidWorld::Settings s;
                s.threads = 0;
                return s;
            }());
            struct Head { khy::RigidWorld::BodyId body; khy::RigidWorld::HairId hair; glm::vec3 neck; };
            auto heads = std::make_shared<std::vector<Head>>();
            for (int i = 0; i < hc.heads; ++i) {
                const glm::vec3 neck(float(i) * 1.0f, 1.5f, 0.0f), centre = neck + glm::vec3(0.0f, 0.12f, 0.0f);
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::Sphere;
                b.motion = khy::RigidWorld::Motion::Kinematic;
                b.clothOnly = true;
                b.radius = 0.1f;
                b.position = centre;
                khy::HairDesc d;
                khy::hairstyleOnHead(d, hc.style, centre, 0.1f, hc.guides);
                heads->push_back({ w->add(b), w->addHair(d), neck });
            }
            auto t = std::make_shared<float>(0.0f);
            return std::function<double()>([w, heads, t] {
                *t += 1.0f / 60.0f;
                w->setWind(glm::vec3(3.0f * (0.6f + 0.4f * std::sin(*t * 1.3f)), 0.0f, 0.0f));
                for (const Head& h : *heads) {
                    const glm::quat q = glm::angleAxis(0.7f * std::sin(*t * 2.0f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.2f * std::sin(*t * 1.3f), glm::vec3(1, 0, 0));
                    const glm::mat4 m = glm::translate(glm::mat4(1.0f), h.neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -h.neck);
                    w->moveKinematic(h.body, glm::vec3(m * glm::vec4(h.neck + glm::vec3(0.0f, 0.12f, 0.0f), 1.0f)), q, 1.0f / 60.0f);
                    w->setHairJoint(h.hair, m);
                }
                w->step(1.0f / 60.0f);
                std::vector<glm::vec3> p;
                w->hairPositions(heads->front().hair, p);
                return double(p.back().y);
            });
        } });
    }

    // Springiness: 4C coils and 3B ringlets on a head shaken hard (a quick
    // look round and back), where coils stretch and spring back.
    struct ShakeCase { const char* name; const char* what; const char* style; };
    for (const ShakeCase sc : { ShakeCase{ "hair_1x200_4c_shake", "Jolt hair: one head, 200 guide strands, type 4C coils, head shaken hard (springiness)", "4c" },
                                ShakeCase{ "hair_1x200_3b_shake", "Jolt hair: one head, 200 guide strands, type 3B ringlets, head shaken hard (springiness)", "3b" } }) {
        const char* style = sc.style;
        cases.push_back({ sc.name, sc.what, 240, [style] {
            auto w = std::make_shared<khy::RigidWorld>([] {
                khy::RigidWorld::Settings s;
                s.threads = 0;
                return s;
            }());
            const glm::vec3 neck(0.0f, 1.5f, 0.0f), centre = neck + glm::vec3(0.0f, 0.12f, 0.0f);
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::Sphere;
            b.motion = khy::RigidWorld::Motion::Kinematic;
            b.clothOnly = true;
            b.radius = 0.1f;
            b.position = centre;
            const auto body = w->add(b);
            khy::HairDesc d;
            khy::hairstyleOnHead(d, style, centre, 0.1f, 200);
            const auto hair = w->addHair(d);
            auto t = std::make_shared<float>(0.0f);
            return std::function<double()>([w, body, hair, neck, t] {
                *t += 1.0f / 60.0f;
                const glm::quat q = glm::angleAxis(1.1f * std::sin(*t * 7.0f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.35f * std::sin(*t * 5.0f), glm::vec3(1, 0, 0));
                const glm::mat4 m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
                w->moveKinematic(body, glm::vec3(m * glm::vec4(neck + glm::vec3(0.0f, 0.12f, 0.0f), 1.0f)), q, 1.0f / 60.0f);
                w->setHairJoint(hair, m);
                w->step(1.0f / 60.0f);
                std::vector<glm::vec3> p;
                w->hairPositions(hair, p);
                return double(p.back().y);
            });
        } });
    }

    // Hair physics Solid and back (the cloth demo's setting) every half a
    // second, in a gusting wind, the head turning: the switch, and solid
    // hair's cost (it follows the head without being simulated).
    cases.push_back({ "hair_1x400_long_solid_toggle", "Jolt hair: one head, 400 long guide strands, Solid and moving in turn every 0.5 s, in wind", 240, [] {
        auto w = std::make_shared<khy::RigidWorld>([] {
            khy::RigidWorld::Settings s;
            s.threads = 0;
            return s;
        }());
        const glm::vec3 neck(0.0f, 1.5f, 0.0f), centre = neck + glm::vec3(0.0f, 0.12f, 0.0f);
        khy::HairDesc d;
        khy::hairstyleOnHead(d, "long", centre, 0.1f, 400);
        const auto hair = w->addHair(d);
        auto t = std::make_shared<float>(0.0f);
        auto steps = std::make_shared<int>(0);
        return std::function<double()>([w, hair, neck, t, steps] {
            *t += 1.0f / 60.0f;
            if (++*steps % 30 == 0) w->setHairMotion(hair, (*steps / 30) % 2 == 0 ? 1.0f : 0.0f);
            w->setWind(glm::vec3(3.0f * (0.6f + 0.4f * std::sin(*t * 1.3f)), 0.0f, 0.0f));
            const glm::quat q = glm::angleAxis(0.7f * std::sin(*t * 2.0f), glm::vec3(0, 1, 0));
            w->setHairJoint(hair, glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck));
            w->step(1.0f / 60.0f);
            std::vector<glm::vec3> p;
            w->hairPositions(hair, p);
            return double(p.back().y);
        });
    } });

    // Raycasts into a settled pile: what picking, audio occlusion and the
    // camera spring arm pay per query.
    // Light probes in a two-storey house (8 rooms with doorways, 24 x 7 x 18 m, probes every
    // 1.25 m: 2000 of them), rays through the Jolt world as the engine traces them. Instant bounce
    // (khy/ProbeTransfer.h) against a live sweep: what one full relight of the grid costs each way.
    {
        struct House {
            std::shared_ptr<khy::RigidWorld> world;
            khy::ProbeScene scene;
            khy::ProbeBakeSettings settings;
        };
        auto house = [] {
            auto h = std::make_shared<House>();
            h->world = std::make_shared<khy::RigidWorld>([] {
                khy::RigidWorld::Settings s;
                s.threads = 0;
                return s;
            }());
            auto box = [&](glm::vec3 lo, glm::vec3 hi) {
                khy::RigidWorld::BodyDesc d;
                d.motion = khy::RigidWorld::Motion::Static;
                d.halfExtents = (hi - lo) * 0.5f;
                d.position = (hi + lo) * 0.5f;
                h->world->add(d);
            };
            box(glm::vec3(-20, -1, -20), glm::vec3(20, 0, 20)); // ground
            for (float y : { 3.5f, 7.0f }) box(glm::vec3(-12, y - 0.2f, -9), glm::vec3(12, y, 9)); // floor, roof
            for (float base : { 0.0f, 3.5f }) {
                const float top = base + 3.3f;
                box(glm::vec3(-12.3f, base, -9), glm::vec3(-12, top, 9)); // outer walls, a window gap each side
                box(glm::vec3(12, base, -9), glm::vec3(12.3f, top, 2));
                box(glm::vec3(-12, base, -9.3f), glm::vec3(12, top, -9));
                box(glm::vec3(-12, base, 9), glm::vec3(3, top, 9.3f));
                for (float x : { -6.0f, 0.0f, 6.0f }) { // inner walls with a doorway
                    box(glm::vec3(x - 0.1f, base, -9), glm::vec3(x + 0.1f, top, -1));
                    box(glm::vec3(x - 0.1f, base, 1), glm::vec3(x + 0.1f, top, 9));
                }
            }
            const khy::RigidWorld* w = h->world.get();
            h->scene.trace = [w](const glm::vec3& o, const glm::vec3& d, float m) {
                const khy::RigidWorld::RayHit r = w->raycast(o, d, m);
                khy::ProbeHit p;
                p.hit = r.hit;
                p.distance = r.distance;
                p.normal = r.normal;
                return p;
            };
            h->scene.sky = [](const glm::vec3& d) { return glm::vec3(0.3f, 0.4f, 0.6f) * (0.6f + 0.4f * d.y); };
            h->scene.sun = glm::vec3(3.0f);
            h->scene.toSun = glm::normalize(glm::vec3(0.4f, 0.6f, 0.5f));
            for (int i = 0; i < 8; ++i) // a lamp in each room
                h->scene.lamps.push_back({ glm::vec3(-9.0f + 6.0f * float(i % 4), 2.5f + 3.5f * float(i / 4), 0.0f), glm::vec3(4.0f), 8.0f });
            h->settings.min = glm::vec3(-11.5f, 0.5f, -8.5f);
            h->settings.max = glm::vec3(11.5f, 6.5f, 8.5f);
            h->settings.spacing = 1.25f;
            h->settings.rays = 256;
            return h;
        };
        cases.push_back({ "probes_live_sweep_house", "Light probes: one live sweep of 2000 probes x 256 rays through Jolt (what instant bounce replaces)", 8, [house] {
            auto h = house();
            auto grid = std::make_shared<khy::LightProbeGrid>(khy::LightProbeGrid::layout(h->settings));
            return std::function<double()>([h, grid] {
                grid->relightRange(h->scene, h->settings, 0, grid->probes().size(), 0.0f);
                return double(grid->probes()[grid->probes().size() / 2][0].g);
            });
        } });
        cases.push_back({ "probes_instant_build_house", "Light probes: instant bounce built for 2000 probes x 256 rays (once per level, spread over frames)", 8, [house] {
            auto h = house();
            auto grid = std::make_shared<khy::LightProbeGrid>(khy::LightProbeGrid::layout(h->settings));
            return std::function<double()>([h, grid] {
                const khy::ProbeTransfer t = khy::ProbeTransfer::build(*grid, h->scene, h->settings);
                return double(t.patches() + t.links());
            });
        } });
        // Steady: lights brighter or dimmer, the sun turning a little (no shadow rays); then a lamp carried about (its shadows each frame).
        for (const bool moving : { false, true }) {
            cases.push_back({ moving ? "probes_instant_update_moving_lamp" : "probes_instant_update",
                              moving ? "Light probes: instant bounce, one full relight of 2000 probes with 8 lamps, one of them moving"
                                     : "Light probes: instant bounce, one full relight of 2000 probes with 8 lamps and the sun (nothing moved)",
                              120, [house, moving] {
                auto h = house();
                auto grid = std::make_shared<khy::LightProbeGrid>(khy::LightProbeGrid::layout(h->settings));
                auto t = std::make_shared<khy::ProbeTransfer>(khy::ProbeTransfer::build(*grid, h->scene, h->settings));
                t->update(*grid, h->scene); // the shadows, once
                auto frame = std::make_shared<int>(0);
                return std::function<double()>([h, grid, t, moving, frame] {
                    ++*frame;
                    h->scene.lamps[0].light = glm::vec3(2.0f + float(*frame % 7));
                    if (moving) h->scene.lamps[1].position.x = -3.0f + 0.05f * float(*frame % 40);
                    t->update(*grid, h->scene);
                    return double(grid->probes()[grid->probes().size() / 2][0].g);
                });
            } });
        }
        // A torch in a walking hand (task 133g): 1.3 cm a frame (4 m/s at 300 fps), the hand bobbing. Traced
        // again on every move (lampMoveTolerance 0, as before 133g) or once it has gone 25 cm (the default).
        for (const float tolerance : { 0.0f, 0.25f }) {
            cases.push_back({ tolerance > 0.0f ? "probes_instant_update_carried_lamp" : "probes_instant_update_carried_lamp_exact",
                              tolerance > 0.0f ? "Light probes: instant bounce, 2000 probes, 8 lamps, one carried at a walk (shadows again every 25 cm)"
                                               : "Light probes: instant bounce, 2000 probes, 8 lamps, one carried at a walk (shadows again every frame)",
                              120, [house, tolerance] {
                auto h = house();
                auto grid = std::make_shared<khy::LightProbeGrid>(khy::LightProbeGrid::layout(h->settings));
                khy::ProbeTransferSettings ts;
                ts.lampMoveTolerance = tolerance;
                auto t = std::make_shared<khy::ProbeTransfer>(khy::ProbeTransfer::build(*grid, h->scene, h->settings, ts));
                t->update(*grid, h->scene);
                auto frame = std::make_shared<int>(0);
                return std::function<double()>([h, grid, t, frame] {
                    ++*frame;
                    const float f = float(*frame % 300);
                    h->scene.lamps[1].position.x = -3.0f + 0.013f * f;
                    h->scene.lamps[1].position.y = 1.6f + 0.03f * std::sin(f * 0.4f);
                    t->update(*grid, h->scene);
                    return double(grid->probes()[grid->probes().size() / 2][0].g);
                });
            } });
        }
    }
    cases.push_back({ "rigid_raycast_1000", "Jolt: 1000 raycasts into a settled pile of 400 crates", 200, [] {
        auto w = std::make_shared<khy::RigidWorld>([] {
            khy::RigidWorld::Settings s;
            s.threads = 0;
            return s;
        }());
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w->add(g);
        Lcg r{ 777u };
        for (int i = 0; i < 400; ++i) {
            khy::RigidWorld::BodyDesc d;
            d.halfExtents = glm::vec3(0.3f);
            d.position = glm::vec3((r.next() - 0.5f) * 8.0f, 0.5f + float(i) * 0.02f, (r.next() - 0.5f) * 8.0f);
            w->add(d);
        }
        for (int i = 0; i < 300; ++i) w->step(1.0f / 60.0f);
        return std::function<double()>([w] {
            Lcg q{ 99u };
            double sum = 0.0;
            for (int i = 0; i < 1000; ++i) {
                const glm::vec3 from((q.next() - 0.5f) * 12.0f, 8.0f, (q.next() - 0.5f) * 12.0f);
                const glm::vec3 dir = glm::normalize(glm::vec3((q.next() - 0.5f) * 0.6f, -1.0f, (q.next() - 0.5f) * 0.6f));
                const auto hit = w->raycast(from, dir, 50.0f);
                if (hit.hit) sum += static_cast<double>(hit.distance);
            }
            return sum;
        });
    } });
#endif

    // 2D rigid bodies (khy/RigidWorld2D.h on Box2D): the numbers to compare when Box2D is updated.
    // 400 crates and balls dropped into a pit: one sample = one 60 Hz step while they fall and pile up.
    auto pit2d = [](int count, uint32_t seed) {
        auto w = std::make_shared<khy::RigidWorld2D>();
        auto wall = [&](glm::vec2 centre, glm::vec2 size) {
            khy::RigidWorld2D::BodyDef b;
            b.kind = khy::RigidWorld2D::Kind::Static;
            b.position = centre;
            khy::RigidWorld2D::ShapeDef s;
            s.size = size;
            w->add(b, s);
        };
        wall({ 0.0f, -0.5f }, { 40.0f, 1.0f });
        wall({ -10.5f, 20.0f }, { 1.0f, 40.0f });
        wall({ 10.5f, 20.0f }, { 1.0f, 40.0f });
        Lcg r{ seed };
        for (int i = 0; i < count; ++i) {
            khy::RigidWorld2D::BodyDef b;
            b.position = glm::vec2((r.next() - 0.5f) * 18.0f, 1.0f + float(i) * 0.12f);
            b.angle = r.next() * 6.2832f;
            khy::RigidWorld2D::ShapeDef s;
            if (i % 3 == 0) {
                s.type = khy::RigidWorld2D::ShapeDef::Type::Circle;
                s.radius = 0.2f + 0.15f * r.next();
            } else {
                s.size = glm::vec2(0.4f + 0.4f * r.next(), 0.4f + 0.4f * r.next());
            }
            w->add(b, s);
        }
        return w;
    };
    cases.push_back({ "rigid2d_crates_400", "Box2D: one 60 Hz step of 400 falling, piling crates and balls", 240, [pit2d] {
        auto w = pit2d(400, 2468u);
        return std::function<double()>([w] {
            w->step(1.0f / 60.0f);
            return double(w->count());
        });
    } });
    // Joints: a rope bridge of 120 hinged planks with 40 crates dropped on it, and 10 carts on
    // sprung wheels with motors driving under it.
    cases.push_back({ "rigid2d_bridge_and_carts", "Box2D: one 60 Hz step of a 120-plank hinged bridge under 40 crates and 10 motor carts", 240, [] {
        auto w = std::make_shared<khy::RigidWorld2D>();
        khy::RigidWorld2D::BodyDef ground;
        ground.kind = khy::RigidWorld2D::Kind::Static;
        ground.position = glm::vec2(0.0f, -0.5f);
        khy::RigidWorld2D::ShapeDef slab;
        slab.size = glm::vec2(200.0f, 1.0f);
        w->add(ground, slab);
        int previous = 0;
        for (int i = 0; i < 120; ++i) {
            khy::RigidWorld2D::BodyDef b;
            b.position = glm::vec2(-29.75f + 0.5f * float(i), 12.0f);
            khy::RigidWorld2D::ShapeDef plank;
            plank.size = glm::vec2(0.5f, 0.12f);
            plank.density = 4.0f;
            const int id = w->add(b, plank);
            khy::RigidWorld2D::JointDef hinge;
            hinge.a = previous;
            hinge.b = id;
            hinge.anchor = glm::vec2(-30.0f + 0.5f * float(i), 12.0f);
            w->joint(hinge);
            previous = id;
        }
        khy::RigidWorld2D::JointDef last;
        last.a = previous;
        last.b = 0;
        last.anchor = glm::vec2(30.0f, 12.0f);
        w->joint(last);
        Lcg r{ 1357u };
        for (int i = 0; i < 40; ++i) {
            khy::RigidWorld2D::BodyDef b;
            b.position = glm::vec2((r.next() - 0.5f) * 40.0f, 14.0f + float(i) * 0.3f);
            khy::RigidWorld2D::ShapeDef s;
            s.size = glm::vec2(0.5f);
            w->add(b, s);
        }
        for (int i = 0; i < 10; ++i) {
            const float x = -27.0f + 6.0f * float(i);
            khy::RigidWorld2D::BodyDef b;
            b.position = glm::vec2(x, 1.0f);
            khy::RigidWorld2D::ShapeDef body;
            body.size = glm::vec2(2.0f, 0.5f);
            const int chassis = w->add(b, body);
            for (const float dx : { -0.7f, 0.7f }) {
                khy::RigidWorld2D::BodyDef wb;
                wb.position = glm::vec2(x + dx, 0.45f);
                khy::RigidWorld2D::ShapeDef disc;
                disc.type = khy::RigidWorld2D::ShapeDef::Type::Circle;
                disc.radius = 0.4f;
                disc.friction = 1.0f;
                const int wheel = w->add(wb, disc);
                khy::RigidWorld2D::JointDef axle;
                axle.type = khy::RigidWorld2D::JointType::Wheel;
                axle.a = chassis;
                axle.b = wheel;
                axle.anchor = wb.position;
                axle.axis = glm::vec2(0.0f, 1.0f);
                axle.motor = true;
                axle.motorSpeed = i % 2 == 0 ? -4.0f : 4.0f;
                axle.maxMotor = 20.0f;
                w->joint(axle);
            }
        }
        return std::function<double()>([w] {
            w->step(1.0f / 60.0f);
            return double(w->count());
        });
    } });
    cases.push_back({ "rigid2d_raycast_1000", "Box2D: 1000 raycasts into a settled pile of 400 crates and balls", 200, [pit2d] {
        auto w = pit2d(400, 8642u);
        for (int i = 0; i < 400; ++i) w->step(1.0f / 60.0f);
        return std::function<double()>([w] {
            Lcg q{ 99u };
            double sum = 0.0;
            for (int i = 0; i < 1000; ++i) {
                const glm::vec2 from((q.next() - 0.5f) * 20.0f, 30.0f);
                khy::RigidWorld2D::RayHit hit;
                if (w->raycast(from, from + glm::vec2((q.next() - 0.5f) * 12.0f, -32.0f), hit)) sum += double(hit.fraction);
            }
            return sum;
        });
    } });

    // Pre-fracturing a 1 m cube (10 cm voxel tets) into Voronoi pieces:
    // what a breakable prop costs when it's spawned.
    cases.push_back({ "fracture_bake_cube", "Voxelize a 1 m cube at 10 cm and bake a Voronoi fracture (~30 pieces)", 40, [] {
        return std::function<double()>([] {
            const khy::TetMeshData m = voxelBox(glm::vec3(1.0f), 0.1f);
            khy::FractureSeedOptions o;
            o.pattern = khy::FracturePattern::Voronoi;
            o.chunkSize = 0.3f;
            o.seed = 42;
            const khy::BakedFracture b = khy::bakeFracture(m, o);
            return double(b.pieces) * 1000.0 + double(m.tets.size());
        });
    } });

    // 2000 fluid particles (the melt/lava demos' budget) sloshing in a box.
    cases.push_back({ "particle_fluid_2000", "Position Based Fluids: one 60 Hz step of 2000 particles in a box", 120, [] {
        khy::ParticleFluid::Params p;
        p.radius = 0.04f;
        p.boundsMin = glm::vec3(-0.6f, -1.0f, -0.6f);
        p.boundsMax = glm::vec3(0.6f, 10.0f, 0.6f);
        auto f = std::make_shared<khy::ParticleFluid>(p, 2000);
        for (int x = 0; x < 10; ++x)
            for (int y = 0; y < 20; ++y)
                for (int z = 0; z < 10; ++z) f->add(glm::vec3(static_cast<float>(x) - 4.5f, static_cast<float>(y) + 2.0f, static_cast<float>(z) - 4.5f) * 0.08f, glm::vec3(0.0f), 20.0f);
        for (int i = 0; i < 30; ++i) f->step(1.0f / 60.0f); // past the first free fall
        return std::function<double()>([f] {
            f->step(1.0f / 60.0f);
            return double(f->positions()[0].y);
        });
    } });

    // A big liquid: 8,000 particles, where the neighbour search and the
    // cache misses dominate (docs/OPTIMIZATION.md #44). One thread, as
    // every case here.
    cases.push_back({ "particle_fluid_8000", "Position Based Fluids: one 60 Hz step of 8000 particles in a box", 30, [] {
        khy::ParticleFluid::Params p;
        p.radius = 0.04f;
        p.boundsMin = glm::vec3(-1.0f, -1.0f, -1.0f);
        p.boundsMax = glm::vec3(1.0f, 10.0f, 1.0f);
        auto f = std::make_shared<khy::ParticleFluid>(p, 8000);
        for (int x = 0; x < 20; ++x)
            for (int y = 0; y < 20; ++y)
                for (int z = 0; z < 20; ++z) f->add(glm::vec3(static_cast<float>(x) - 9.5f, static_cast<float>(y) + 2.0f, static_cast<float>(z) - 9.5f) * 0.08f, glm::vec3(0.0f), 20.0f);
        for (int i = 0; i < 30; ++i) f->step(1.0f / 60.0f);
        return std::function<double()>([f] {
            f->step(1.0f / 60.0f);
            return double(f->positions()[0].y);
        });
    } });

    // MLS-MPM water (khy::MpmWater, docs/OPTIMIZATION.md #46): the water
    // demo's tank on the CPU at 7 cm cells, ~28,000 particles a second
    // after the dam broke (one 60 Hz step: its substeps, one thread).
    cases.push_back({ "mpm_water_28k", "MLS-MPM water: one 60 Hz step of ~28,000 particles (dam break in a 3 m tank)", 20, [] {
        khy::MpmWater::Params p;
        p.boundsMin = glm::vec3(-1.5f, 0.0f, -0.75f);
        p.boundsMax = glm::vec3(1.5f, 2.0f, 0.75f);
        p.cellSize = 0.07f;
        auto w = std::make_shared<khy::MpmWater>(p);
        w->fill(glm::vec3(-1.5f, 0.0f, -0.75f), glm::vec3(-0.5f, 0.8f, 0.75f));
        for (int i = 0; i < 60; ++i) w->step(1.0f / 60.0f);
        return std::function<double()>([w] {
            w->step(1.0f / 60.0f);
            return double(w->positions()[0].y);
        });
    } });

    // The same step on every core (the water demo's TaskPool): the grid
    // writes go in four colours of blocks, the other passes split by
    // particle (PF2: grid -> particles walks them in block order).
    cases.push_back({ "mpm_water_28k_pool", "MLS-MPM water: the same 60 Hz step of ~28,000 particles on a TaskPool of every core", 20, [] {
        khy::MpmWater::Params p;
        p.boundsMin = glm::vec3(-1.5f, 0.0f, -0.75f);
        p.boundsMax = glm::vec3(1.5f, 2.0f, 0.75f);
        p.cellSize = 0.07f;
        auto pool = std::make_shared<khy::TaskPool>(static_cast<int>(std::max(1u, std::thread::hardware_concurrency())));
        auto w = std::make_shared<khy::MpmWater>(p);
        w->setTaskPool(pool.get());
        w->fill(glm::vec3(-1.5f, 0.0f, -0.75f), glm::vec3(-0.5f, 0.8f, 0.75f));
        for (int i = 0; i < 60; ++i) w->step(1.0f / 60.0f);
        return std::function<double()>([w, pool] {
            w->step(1.0f / 60.0f);
            return double(w->positions()[0].y);
        });
    } });

    // The mixer at its voice budget: 32 spatial voices, reverb on. One
    // sample = 10 ms of output, so a median under 10 ms is real time and
    // (10 / median) is the headroom.
    cases.push_back({ "audio_mix_32_voices", "Audio mixer: 10 ms of stereo output with 32 spatial voices and room reverb", 400, [] {
        auto m = std::make_shared<khy::AudioMixer>(48000, 32);
        m->setRoom(1.2f, 0.4f, 0.3f, 0.02f);
        const khy::AudioMaterialTable table;
        Lcg r{ 5u };
        for (int i = 0; i < 32; ++i) {
            khy::ImpactParams ip;
            ip.intensity = 0.5f + 0.5f * r.next();
            ip.seed = uint32_t(i + 1);
            auto buf = std::make_shared<khy::SoundBuffer>(khy::synthesizeImpact(table.get(uint32_t(1 + i % 7)), ip));
            khy::VoiceDesc v;
            v.sound = buf;
            v.loop = true;
            v.position = glm::vec3((r.next() - 0.5f) * 20.0f, r.next() * 3.0f, (r.next() - 0.5f) * 20.0f);
            m->play(v);
        }
        auto out = std::make_shared<std::vector<float>>(480 * 2);
        return std::function<double()>([m, out] {
            m->mix(out->data(), 480);
            return double((*out)[0]);
        });
    } });

    // The same 32 voices with everything the realistic path adds: binaural
    // ears, 8 wall echoes, every voice behind a wall (low-passed) and air
    // absorption. The difference to audio_mix_32_voices is their cost.
    cases.push_back({ "audio_mix_32_voices_full", "Audio mixer: 32 voices, binaural, 8 echoes, occlusion and air absorption, 10 ms", 400, [] {
        auto m = std::make_shared<khy::AudioMixer>(48000, 32);
        m->setRoom(1.2f, 0.4f, 0.3f, 0.02f);
        m->setSpatialMode(khy::SpatialMode::Binaural);
        std::vector<khy::EchoTap> taps;
        for (int i = 0; i < khy::AudioMixer::kMaxEchoes; ++i) {
            const float a = 0.8f * float(i);
            taps.push_back({ glm::vec3(std::sin(a), 0.0f, std::cos(a)), 0.01f + 0.015f * float(i), 0.2f });
        }
        m->setEchoes(taps);
        const khy::AudioMaterialTable table;
        Lcg r{ 5u };
        for (int i = 0; i < 32; ++i) {
            khy::ImpactParams ip;
            ip.intensity = 0.5f + 0.5f * r.next();
            ip.seed = uint32_t(i + 1);
            auto buf = std::make_shared<khy::SoundBuffer>(khy::synthesizeImpact(table.get(uint32_t(1 + i % 7)), ip));
            khy::VoiceDesc v;
            v.sound = buf;
            v.loop = true;
            v.position = glm::vec3((r.next() - 0.5f) * 20.0f, r.next() * 3.0f, (r.next() - 0.5f) * 20.0f);
            v.transmission = 0.2f + 0.6f * r.next();
            m->play(v);
        }
        auto out = std::make_shared<std::vector<float>>(480 * 2);
        return std::function<double()>([m, out] {
            m->mix(out->data(), 480);
            return double((*out)[0]);
        });
    } });

#if KHY_ENABLE_VOICE
    // The microphone cleaner's noise suppression alone (RNNoise): one 20 ms
    // microphone frame, a fan's hum with a tone on top half of the time.
    // Under 20 ms is real time; there is one microphone per player.
    cases.push_back({ "voice_clean_noise_20ms", "Voice chat: noise suppression (RNNoise) on one 20 ms microphone frame", 400, [] {
        khy::voice::VoiceCleaner::Settings settings;
        settings.echoCancellation = false;
        auto cleaner = std::make_shared<khy::voice::VoiceCleaner>(settings);
        auto frame = std::make_shared<std::vector<float>>(size_t(khy::voice::kFrameSamples));
        auto state = std::make_shared<std::pair<Lcg, int>>(Lcg{ 11u }, 0);
        auto hum = std::make_shared<float>(0.0f);
        return std::function<double()>([cleaner, frame, state, hum] {
            const bool tone = (state->second++ / 50) % 2 == 1; // 1 s without, 1 s with
            for (size_t i = 0; i < frame->size(); ++i) {
                *hum = 0.9f * *hum + 0.03f * (state->first.next() * 2.0f - 1.0f);
                (*frame)[i] = 0.25f * *hum + (tone ? 0.2f * std::sin(float(i) * 0.03f) : 0.0f);
            }
            return double(cleaner->process(frame->data(), nullptr));
        });
    } });
#endif

#if KHY_ENABLE_STEAM_AUDIO
    // The full path with Steam Audio's HRTF in place of the built-in
    // binaural model: 32 IPLBinauralEffects, 256-sample frames.
    cases.push_back({ "audio_mix_32_voices_steam_audio", "Audio mixer: the full case with Steam Audio's HRTF on every voice, 10 ms", 400, [] {
        auto m = std::make_shared<khy::AudioMixer>(48000, 32);
        m->setRoom(1.2f, 0.4f, 0.3f, 0.02f);
        std::string err;
        auto sa = khy::SteamAudioSpatializer::create({}, &err);
        if (!sa) throw std::runtime_error("Steam Audio: " + err);
        m->setSpatializer(sa);
        m->setSpatialMode(khy::SpatialMode::Hrtf);
        const khy::AudioMaterialTable table;
        Lcg r{ 5u };
        for (int i = 0; i < 32; ++i) {
            khy::ImpactParams ip;
            ip.intensity = 0.5f + 0.5f * r.next();
            ip.seed = uint32_t(i + 1);
            auto buf = std::make_shared<khy::SoundBuffer>(khy::synthesizeImpact(table.get(uint32_t(1 + i % 7)), ip));
            khy::VoiceDesc v;
            v.sound = buf;
            v.loop = true;
            v.position = glm::vec3((r.next() - 0.5f) * 20.0f, r.next() * 3.0f, (r.next() - 0.5f) * 20.0f);
            v.transmission = 0.2f + 0.6f * r.next();
            m->play(v);
        }
        auto out = std::make_shared<std::vector<float>>(480 * 2);
        return std::function<double()>([m, out] {
            m->mix(out->data(), 480);
            return double((*out)[0]);
        });
    } });
#endif

    // Synthesizing impact sounds (modal synthesis) for every material:
    // the first hit of a new material/intensity pays this, later hits
    // come from the cache.
    cases.push_back({ "impact_synth_8_materials", "Modal synthesis: one impact sound for each of the 8 default materials", 60, [] {
        auto table = std::make_shared<khy::AudioMaterialTable>();
        return std::function<double()>([table] {
            double sum = 0.0;
            for (uint32_t id = 0; id < 8; ++id) {
                khy::ImpactParams ip;
                ip.intensity = 0.8f;
                ip.seed = id + 1;
                sum += double(khy::synthesizeImpact(table->get(id), ip).samples.size());
            }
            return sum;
        });
    } });

#if KHY_ENABLE_LUA
    // Gameplay scripting overhead: 50 scripts' Think hooks doing a little
    // math, run once per frame.
    cases.push_back({ "lua_think_50_hooks", "Lua: one Think hook call fanned out to 50 scripted handlers", 400, [] {
        auto vm = std::make_shared<khy::ScriptVM>();
        vm->runString(R"(
            total = 0
            for i = 1, 50 do
                hook.Add("Think", "bench" .. i, function(dt)
                    local x = 0
                    for k = 1, 20 do x = x + math.sin(k * dt) end
                    total = total + x
                end)
            end
        )",
                      "bench");
        return std::function<double()>([vm] {
            vm->callHook("Think", 1.0 / 60.0);
            return double(vm->errors().size());
        });
    } });

    // The interpreter itself, on what gameplay scripts do all day: tables
    // of things with fields, a method call each, a sort, a little text.
    // This is the number to watch when Lua is updated.
    cases.push_back({ "lua_script_work", "Lua: 300 scripted things updated, sorted and summed up in one hook", 400, [] {
        auto vm = std::make_shared<khy::ScriptVM>();
        vm->runString(R"(
            local Thing = {}
            Thing.__index = Thing
            function Thing:step(dt)
                self.x = self.x + self.vx * dt
                self.y = self.y + self.vy * dt
                if self.x < 0 or self.x > 100 then self.vx = -self.vx end
                if self.y < 0 or self.y > 100 then self.vy = -self.vy end
            end
            local things = {}
            for i = 1, 300 do
                things[i] = setmetatable({ x = (i * 37) % 100, y = (i * 61) % 100, vx = (i % 7) - 3, vy = (i % 5) - 2,
                                           name = "thing" .. i }, Thing)
            end
            local function byX(a, b) return a.x < b.x end
            hook.Add("Think", "work", function(dt)
                for _, t in ipairs(things) do t:step(dt) end
                table.sort(things, byX)
                local near, names = 0, {}
                for i, t in ipairs(things) do
                    if t.x * t.x + t.y * t.y < 2500 then near = near + 1 end
                    if i <= 10 then names[#names + 1] = t.name end
                end
                label = string.format("%d near: %s", near, table.concat(names, ","))
            end)
        )",
                      "bench");
        return std::function<double()>([vm] {
            vm->callHook("Think", 1.0 / 60.0);
            return double(vm->errors().size());
        });
    } });
#endif

    // Logging (spdlog with its bundled fmt): the numbers to compare when spdlog is updated.
    // What the calling thread pays for 1000 log lines the way khy::log sets loggers up (async,
    // the oldest line dropped when the queue is full), into a sink that throws them away...
    cases.push_back({ "log_1000_lines", "spdlog: 1000 formatted log lines pushed to the async queue (the caller's cost)", 400, [] {
        auto pool = std::make_shared<spdlog::details::thread_pool>(8192, 1);
        auto logger = std::make_shared<spdlog::async_logger>("bench", std::make_shared<spdlog::sinks::null_sink_mt>(), pool,
                                                             spdlog::async_overflow_policy::overrun_oldest);
        logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e][engine][%n][bench][%^%l%$]: %v");
        return std::function<double()>([pool, logger] {
            for (int i = 0; i < 1000; ++i)
                logger->info("body {} at {:.3f}, {:.3f} speed {:.2f} ({})", i, 1.5f * float(i), 0.25f * float(i), 3.75, "crate");
            return 1000.0;
        });
    } });
    // ...and the formatting alone, without the queue or the second thread (steadier).
    cases.push_back({ "fmt_format_1000", "fmt: 1000 lines formatted (an int, three floats, a string each)", 400, [] {
        return std::function<double()>([] {
            size_t total = 0;
            for (int i = 0; i < 1000; ++i)
                total += fmt::format("body {} at {:.3f}, {:.3f} speed {:.2f} ({})", i, 1.5f * float(i), 0.25f * float(i), 3.75, "crate").size();
            return double(total);
        });
    } });

    // A network snapshot of 256 bodies (position, rotation, velocity),
    // written and read back: the host pays the write per client per tick.
    cases.push_back({ "net_snapshot_256_bodies", "Net protocol: bit-pack and unpack a 256-body snapshot", 400, [] {
        struct Body { glm::vec3 p, v; glm::quat q; };
        auto bodies = std::make_shared<std::vector<Body>>();
        Lcg r{ 31u };
        for (int i = 0; i < 256; ++i)
            bodies->push_back({ glm::vec3(r.next(), r.next(), r.next()) * 200.0f - 100.0f, glm::vec3(r.next(), r.next(), r.next()) * 10.0f - 5.0f,
                                glm::normalize(glm::quat(r.next() - 0.5f, r.next() - 0.5f, r.next() - 0.5f, r.next() - 0.5f)) });
        auto buf = std::make_shared<std::vector<uint8_t>>();
        return std::function<double()>([bodies, buf] {
            buf->clear();
            {
                khy::net::WriteStream w(*buf);
                for (Body b : *bodies) {
                    w.vec3(b.p, 4096.0f, 1.0f / 512.0f);
                    w.vec3(b.v, 64.0f, 1.0f / 256.0f);
                    w.quat(b.q);
                }
            }
            khy::net::ReadStream rd(buf->data(), buf->size());
            double sum = 0.0;
            for (size_t i = 0; i < bodies->size(); ++i) {
                Body b{};
                rd.vec3(b.p, 4096.0f, 1.0f / 512.0f);
                rd.vec3(b.v, 64.0f, 1.0f / 256.0f);
                rd.quat(b.q);
                sum += double(b.p.x);
            }
            return sum + double(buf->size());
        });
    } });

    return cases;
}

double ms(Clock::duration d) { return std::chrono::duration<double, std::milli>(d).count(); }

} // namespace

int main(int argc, char** argv) {
    bool quick = false, list = false;
    std::string filter, outDir;
    if (const char* e = std::getenv("KHY_BENCH_DIR"); e && *e) outDir = e;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--quick") quick = true;
        else if (a == "--list") list = true;
        else if (a == "--filter" && i + 1 < argc) filter = argv[++i];
        else if (a == "--out" && i + 1 < argc) outDir = argv[++i];
        else {
            std::fprintf(stderr, "usage: khy_bench [--quick] [--list] [--filter TEXT] [--out DIR]\n");
            return 2;
        }
    }
    // With the games' reports in the runtime folder (bin/runtime/benchmark/),
    // not in bin/benchmark/, which is khy_benchmark's own folder and ships.
    if (outDir.empty()) {
        const char* base = khy::runtimeBasePath();
        outDir = base ? (std::filesystem::path(reinterpret_cast<const char8_t*>(base)) / "benchmark").string() : std::string("benchmark");
    }

    const std::vector<Case> cases = makeCases();
    if (list) {
        for (const Case& c : cases) std::printf("%-26s %s\n", c.name, c.what);
        return 0;
    }

    khy::BenchmarkReport report;
    report.name = "suite";
    report.system = khy::collectSystemInfo();
    report.config = {
        { "suite", "khy_bench (benchmarks/khy_bench/main.cpp): headless CPU cases, single-threaded, seeded workloads" },
        { "mode", quick ? "quick (a quarter of the repeats)" : "full" },
        { "filter", filter.empty() ? "(all)" : filter },
        { "usable_cores", std::to_string(khy::usableCpuCount()) },
    };
    report.sampleColumns = { "case", "median_ms", "p95_ms", "min_ms", "repeats", "checksum" };
    report.notes.push_back("One row per case in `samples`; the case is its index in the results list. Lower ms is better.");

    int ran = 0;
    const auto start = Clock::now();
    for (const Case& c : cases) {
        if (!filter.empty() && std::strstr(c.name, filter.c_str()) == nullptr) continue;
        const int repeats = std::max(3, quick ? c.repeats / 4 : c.repeats);
        std::function<double()> body = c.setup();
        body(); // warm-up: first-touch allocations, caches
        std::vector<double> times;
        times.reserve(size_t(repeats));
        double checksum = 0.0;
        for (int i = 0; i < repeats; ++i) {
            const auto t0 = Clock::now();
            checksum += body();
            times.push_back(ms(Clock::now() - t0));
        }
        const double median = khy::percentile(times, 50.0), p95 = khy::percentile(times, 95.0);
        const double best = *std::min_element(times.begin(), times.end());
        report.results.emplace_back(std::string(c.name) + "_ms", median);
        report.results.emplace_back(std::string(c.name) + "_p95_ms", p95);
        report.samples.push_back({ double(ran), median, p95, best, double(repeats), checksum });
        report.notes.push_back(std::string("case ") + std::to_string(ran) + " = " + c.name + ": " + c.what);
        std::printf("%-26s median %9.4f ms   p95 %9.4f ms   min %9.4f ms   (%d runs)\n", c.name, median, p95, best, repeats);
        std::fflush(stdout);
        ++ran;
    }
    if (ran == 0) {
        std::fprintf(stderr, "khy_bench: no case matches '%s' (see --list)\n", filter.c_str());
        return 2;
    }
    report.results.emplace_back("total_wall_s", ms(Clock::now() - start) / 1000.0);
    report.results.emplace_back("peak_rss_mb", khy::peakResidentMemoryMb());

    const std::string path = report.writeFiles(outDir, khy::timestampForFileName(), khy::hostNameForFileName());
    if (path.empty()) {
        std::fprintf(stderr, "khy_bench: could not write the report to '%s'\n", outDir.c_str());
        return 1;
    }
    std::printf("report: %s.json and .txt\n", path.c_str());
    return 0;
}
