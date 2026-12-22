// The destruction demo's implosion (demos/destruction_demo/Demolition.h) with
// no window: the same four-floor frame building and the same charges, on a
// plain ground, run for a few seconds. A building brought down well ends in
// a pile on its footprint, not standing a storey lower.
#include "Demolition.h"

#include "khy/Parse.h"
#include "khy/BulletDamage.h"
#include "khy/Profiler.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Implosion {
    khy::RigidWorld world;
    khy::ScriptBreakables breakables;
    khy_destruct::FrameBuilding building;
    std::vector<khy_destruct::Charge> charges;
    uint32_t id = 0;
    float time = 0.0f;
    static khy::RigidWorld::Settings settings(int threads) {
        khy::RigidWorld::Settings s;
        s.threads = threads;
        return s;
    }
    explicit Implosion(int chargedFloors, int threads = 0, float outerDelay = 0.15f) : world(settings(threads)), breakables(world) {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        building = khy_destruct::frameBuilding(4, 3, 3.0f, 1, 1.0f, false); // the demo's Implosion scene
        khy::RigidFracture f = khy::makeStructure(building.parts, building.materials, building.structureOptions);
        std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.5f));
        id = breakables.makeStructure(std::move(f), glm::vec3(0.0f), building.options, std::move(colours), "test");
        charges = khy_destruct::implosionCharges(building, glm::vec3(0.0f), chargedFloors, outerDelay);
    }
    void step() {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
        time += 1.0f / 60.0f;
    }
};

} // namespace

TEST(Demolition, TheImplosionBringsTheBuildingDownOntoItsFootprint) {
    Implosion s(2);
    ASSERT_NE(s.id, 0u);
    while (s.time < 1.3f) s.step(); // it settles and carries its weight (armAfterSeconds 1 s)
    const float before = khy_destruct::highestPiece(s.breakables.rigid(), s.id);
    EXPECT_GT(before, 12.0f); // four storeys of 3.25 m
    float since = 0.0f;
    const bool trace = std::getenv("KHY_DEMOLITION_TRACE") != nullptr;
    for (int i = 0; i < 60 * 8; ++i) {
        khy_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
        s.step();
        since += 1.0f / 60.0f;
        if (trace && i % 15 == 0) {
            const khy::RigidBreakables& rb = s.breakables.rigid();
            std::printf("t %.2f s: top %.2f m, %zu bodies\n", double(since), double(khy_destruct::highestPiece(rb, s.id)), rb.bodyCount(s.id));
            const khy::RigidFracture* f = rb.fracture(s.id);
            std::map<khy::RigidWorld::BodyId, std::pair<int, float>> per; // pieces, lowest y
            std::map<khy::RigidWorld::BodyId, bool> fixed;
            for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                if (!rb.chunkPresent(s.id, c)) continue;
                const khy::RigidWorld::BodyId b = rb.bodyOf(s.id, c);
                const float y = glm::vec3(rb.chunkTransform(s.id, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y;
                auto& e = per.try_emplace(b, 0, 1e9f).first->second;
                ++e.first;
                e.second = std::min(e.second, y);
                fixed[b] = rb.anchored(s.id, c);
            }
            for (const auto& [b, e] : per)
                if (e.first > 4)
                    std::printf("   body %u: %d pieces, lowest %.2f m, %s, vy %.2f\n", unsigned(b), e.first, double(e.second), fixed[b] ? "fixed" : "moving",
                                double(s.world.velocity(b).y));
        }
    }
    const float after = khy_destruct::highestPiece(s.breakables.rigid(), s.id);
    // The soucouyant stills of 2026-11-08: about one storey down, still standing (~10 m).
    EXPECT_LT(after, 2.0f * s.building.storey) << "a pile at most two storeys high, from " << before << " m";
}

namespace {

// The widest side of piece `c` of `object` (object space).
float pieceWidth(const khy::RigidBreakables& rb, uint32_t object, uint32_t c) {
    const khy::RigidFracture* f = rb.fracture(object);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : f->chunks[c].hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
}


// Kees 2026-11-21 (218-14): the demo's slab scene, one concrete block with chain explosions all over it. Thousands of
// pieces and shards; run under address checking this is the stress that looks for the heap error (218-1).
TEST(Demolition, ASlabUnderChainedExplosionsStaysWithinItsCaps) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld world(settings);
    khy::ScriptBreakables breakables(world);
    khy::PieceWear wear(breakables);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    std::vector<khy::RigidFracture::Material> mats(2);
    khy::structureMaterial("concrete", mats[0]);
    khy::structureMaterial("stone", mats[1]);
    mats[1].name = "soil";
    mats[1].density = 1600.0f;
    const float side = 20.0f, thick = 1.2f, soil = 0.1f;
    std::vector<khy::StructurePart> parts;
    khy::StructurePart slab;
    slab.centre = glm::vec3(0.0f, soil + thick * 0.5f, 0.0f);
    slab.size = glm::vec3(side, thick, side);
    slab.chunk = 0.6f;
    slab.seed = 71;
    parts.push_back(slab);
    khy::StructurePart base;
    base.centre = glm::vec3(0.0f, soil * 0.5f, 0.0f);
    base.size = glm::vec3(side, soil, side);
    base.material = 1;
    base.anchor = true;
    parts.push_back(base);
    khy::StructureOptions so;
    so.maxPiecesPerPart = 2600;
    khy::RigidBreakables::Options o;
    o.fracture.enabled = true;
    o.fracture.blasts = true;
    o.fracture.smallest = 0.04f;
    o.fracture.dust = 0.018f;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = -1.0f;
    o.mixedGrip = 1.0f;
    khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
    ASSERT_GT(fr.chunks.size(), 500u);
    std::vector<glm::vec3> colours(fr.chunks.size(), glm::vec3(0.5f));
    const uint32_t id0 = breakables.makeStructure(std::move(fr), glm::vec3(0.0f, 0.0f, 0.0f), o, std::move(colours), "slab");
    ASSERT_NE(id0, 0u);
    khy::RigidBreakables& rb = breakables.rigid();
    rb.debrisKeepSize = 0.0f; // the cap itself: with G1029's rule pieces 1 m long stay over it (this slab is 1.2 m thick; test_debris_trim.cpp)
    uint32_t rng = 11;
    auto next = [&rng](float lo, float hi) {
        rng = rng * 1664525u + 1013904223u;
        return lo + (hi - lo) * float(rng >> 8) / float(1u << 24);
    };
    std::vector<uint32_t> objects{ id0 };
    size_t mostBodies = 0, mostObjects = 0;
    auto step = [&] {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
        const std::vector<khy::Vertex>*a, *b, *c, *e;
        breakables.meshLists(a, b, c, e);
        for (uint32_t id : breakables.ids()) mostBodies = std::max(mostBodies, rb.bodyCount(id));
        mostObjects = std::max(mostObjects, breakables.ids().size());
    };
    for (int i = 0; i < 60; ++i) step();
    const float top = soil + thick;
    for (int n = 0; n < 40; ++n) {
        const glm::vec3 at(next(-9.0f, 9.0f), top + 0.05f, next(-9.0f, 9.0f));
        rb.blast(at, 700.0f, 1.8f, 5.0f);
        std::vector<std::pair<uint32_t, uint32_t>> close;
        for (uint32_t id : std::vector<uint32_t>(objects)) {
            const khy::RigidFracture* f = rb.fracture(id);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (rb.chunkPresent(id, c) && glm::length(glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)) - at) < 0.7f) close.emplace_back(id, c);
        }
        if (close.size() > 10) close.resize(10);
        for (const auto& [id, c] : close)
            if (const uint32_t made = wear.crumble(id, c, 3.0f, glm::vec3(0.0f, 6.0f, 0.0f))) objects.push_back(made);
        for (int k = 0; k < 48; ++k) {
            const uint32_t id = objects[static_cast<size_t>(next(0.0f, float(objects.size()) - 0.01f))];
            const khy::RigidFracture* f = rb.fracture(id);
            if (!f || f->chunks.empty()) continue;
            const uint32_t c = uint32_t(next(0.0f, float(f->chunks.size()) - 0.01f));
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 pt = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            const glm::vec3 dir = glm::normalize(glm::vec3(next(-1.0f, 1.0f), next(-1.0f, 1.0f), next(-1.0f, 1.0f)) + glm::vec3(0.01f));
            rb.strike(id, pt, dir * 0.7f, 0.0f, 650.0f);
            if (rb.chunkPresent(id, c)) wear.add(id, c, 630.0f, pt, dir, -dir);
        }
        for (int i = 0; i < 4; ++i) step();
    }
    for (int i = 0; i < 300; ++i) step();
    EXPECT_LE(mostBodies, rb.maxBodiesPerObject) << "an object grew past its piece cap";
    std::printf("slab stress: most bodies in one object %zu, most objects %zu\n", mostBodies, mostObjects);
}

} // namespace

// Kees 2026-11-13: "In the jackhammer scene, some stones will just not
// break." The jackhammer scene's street, hammered straight down the way
// the demo's breaker does, over a 0.8 x 0.8 m patch, spot by spot: no
// stone (asphalt, gravel) bigger than 5 cm is left lying in the patch.
// Loose lumps are single pieces on the debris layer, which plain rays
// don't see: the chisel has to (raycastWithDebris), or it goes through
// them and they never break.
TEST(Demolition, TheJackhammerBreaksEveryStoneItSitsOn) {
    khy::RigidWorld::Settings ws;
    ws.threads = 0;
    khy::RigidWorld world(ws);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    khy::ScriptBreakables breakables(world);
    khy_destruct::Street st = khy_destruct::street();
    std::vector<glm::vec3> colours(st.fracture.chunks.size(), glm::vec3(0.5f));
    const uint32_t id = breakables.makeStructure(std::move(st.fracture), glm::vec3(0.0f), st.options, std::move(colours), "test");
    ASSERT_NE(id, 0u);
    khy_destruct::Wear wear(breakables);
    breakables.crumbleSpeed = 7.0f; // as the demo
    auto step = [&] {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
    };
    for (int i = 0; i < 40; ++i) step(); // armed (armAfterSeconds 0.5 s)

    const glm::vec2 lo(-0.4f, -0.4f), hi(0.4f, 0.4f);
    auto stonesLeft = [&](bool print) {
        int left = 0;
        const khy::RigidBreakables& rb = breakables.rigid();
        for (uint32_t obj : breakables.ids()) {
            const khy::RigidFracture* f = rb.fracture(obj);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
                if (!rb.chunkPresent(obj, c)) continue;
                const std::string m = wear.materialOf(obj, c);
                if (m != "asphalt" && m != "gravel") continue;
                const glm::vec3 at = glm::vec3(rb.chunkTransform(obj, c) * glm::vec4(f->chunks[c].centre, 1.0f));
                if (at.x < lo.x || at.x > hi.x || at.z < lo.y || at.z > hi.y) continue;
                const float w = pieceWidth(rb, obj, c);
                if (w <= 0.05f) continue;
                // A bit pressed all the way into the ground (top under 5 mm)
                // can't be seen or reached: not a stone left lying there.
                float top = -1e9f;
                for (const glm::vec3& q : f->chunks[c].hull) top = std::max(top, (rb.chunkTransform(obj, c) * glm::vec4(q, 1.0f)).y);
                if (top < 0.005f) continue;
                ++left;
                if (print)
                    std::printf("left: %s %.3f m at %.2f %.2f %.2f, %s, worn %.0f J\n", m.c_str(), double(w), double(at.x), double(at.y), double(at.z),
                                rb.fracture(obj)->chunks.size() == 1 || rb.bodyCount(obj) > 1 ? "loose" : "in the road", double(wear.worn(obj, c)));
            }
        }
        return left;
    };
    const int before = stonesLeft(false);
    ASSERT_GT(before, 10);
    // A player works the patch: 5 x 5 spots, 12 cm apart, three passes,
    // 30 blows a spot a pass (2 s at the demo's 15 a second), a physics
    // step between blows (the demo: one or two a frame).
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < 5; ++i)
            for (int j = 0; j < 5; ++j) {
                const glm::vec3 above(lo.x + 0.08f + float(i) * 0.16f, 0.9f, lo.y + 0.08f + float(j) * 0.16f);
                for (int b = 0; b < 30; ++b) {
                    khy_destruct::hammerBlow(world, breakables, wear, above, glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, 1.0f);
                    step();
                }
            }
    for (int i = 0; i < 60; ++i) step();
    // Then onto each stone still lying there, as a player walks the breaker
    // onto what is left: every one the chisel sits on has to break. Until
    // none is left: a blow can break new stones off one, and the last of six
    // rounds left two of those, never hit, in an optimised build (CB, n90).
    for (int round = 0; round < 20; ++round) {
        std::vector<glm::vec3> targets;
        const khy::RigidBreakables& rb = breakables.rigid();
        for (uint32_t obj : breakables.ids()) {
            const khy::RigidFracture* f = rb.fracture(obj);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
                if (!rb.chunkPresent(obj, c)) continue;
                const std::string m = wear.materialOf(obj, c);
                if ((m != "asphalt" && m != "gravel") || pieceWidth(rb, obj, c) <= 0.05f) continue;
                const glm::vec3 at = glm::vec3(rb.chunkTransform(obj, c) * glm::vec4(f->chunks[c].centre, 1.0f));
                if (at.x >= lo.x && at.x <= hi.x && at.z >= lo.y && at.z <= hi.y) targets.push_back(at);
            }
        }
        if (targets.empty()) break;
        for (const glm::vec3& t : targets)
            for (int b = 0; b < 30; ++b) {
                khy_destruct::hammerBlow(world, breakables, wear, glm::vec3(t.x, 0.9f, t.z), glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, 1.0f);
                step();
            }
        for (int i = 0; i < 30; ++i) step();
    }
    const int left = stonesLeft(true);
    EXPECT_EQ(left, 0) << "of " << before << " stones bigger than 5 cm in the patch at the start";
}

// Kees 2026-11-13: an idle scene played 2840 impact sounds in two minutes
// (1357 voices stolen). The implosion's rubble never went to sleep: 378
// bodies still awake 30 s after the blast (50 lumps pressed 2-10 cm into
// the ground under tonnes of slab, the pile shaking and creeping a few cm a
// second), reporting new contacts (sounds) every second. Once it has come
// down, the rubble sleeps (RigidBreakables::Options::settleAfter) and goes
// quiet.
TEST(Demolition, TheRubbleGoesQuietAfterTheImplosion) {
    Implosion s(2);
    ASSERT_NE(s.id, 0u);
    s.breakables.crumbleSpeed = 7.0f; // as the demo
    while (s.time < 1.3f) s.step();
    float since = 0.0f;
    const bool trace = std::getenv("KHY_DEMOLITION_TRACE") != nullptr;
    size_t loud = 0;
    std::vector<float> sleptAt; // s after the charges, each time the rubble was put to sleep
    for (int i = 0; i < 60 * 30; ++i) {
        const size_t settled = s.breakables.rigid().settles();
        khy_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
        s.world.step(1.0f / 60.0f);
        const std::vector<khy::RigidWorld::Contact> contacts = s.world.takeContacts();
        if (i >= 60 * 29)
            for (const khy::RigidWorld::Contact& c : contacts)
                if (c.speed > 0.8f) ++loud; // what khy::AudioModule would play (impactThreshold)
        s.breakables.update(1.0f / 60.0f, contacts);
        s.time += 1.0f / 60.0f;
        since += 1.0f / 60.0f;
        if (s.breakables.rigid().settles() > settled) sleptAt.push_back(since);
        if (trace && i % 120 == 0) {
            std::printf("t %.0f s: %zu awake, %zu bodies, %zu objects, rubble speed %.3f m/s\n", double(since), s.world.lastStepParts().awakeBodies, s.breakables.rigid().bodyCount(s.id),
                        s.breakables.ids().size(), double(s.breakables.rigid().rubbleSpeed()));
        }
    }
    const size_t awake = s.world.lastStepParts().awakeBodies;
    std::printf("30 s after the blast: %zu bodies awake, %zu loud contacts in the last second, put to sleep %zu times (at", awake, loud, s.breakables.rigid().settles());
    for (float t : sleptAt) std::printf(" %.1f", double(t));
    std::printf(" s)\n");
    EXPECT_LT(awake, 20u);
    EXPECT_LT(loud, 3u);
    // Task 132d: how many times it is put to sleep is no fixed number. After
    // the heap sleeps, what was still sliding lands and wakes a few
    // neighbours, and those sleep again a moment later: once in the cloud
    // (GCC 13), three times on soucouyant (GCC 16, the same scene, quiet at
    // 30 s). What matters: it slept, and then stayed asleep. A heap that
    // keeps waking (the idle sounds of task 132) sleeps again and again, so
    // a few times at most, and none in the last 10 s.
    ASSERT_FALSE(sleptAt.empty()) << "the rubble was never put to sleep";
    EXPECT_LE(sleptAt.size(), 5u) << "the rubble keeps waking up";
    EXPECT_LE(sleptAt.back(), 20.0f) << "the rubble was still waking up and going back to sleep after 20 s";
    const size_t sleepsBefore = s.breakables.rigid().settles();
    // A blast in it wakes it: the pieces round it fly, then it settles again.
    s.breakables.rigid().blast(glm::vec3(0.0f, 0.5f, 0.0f), 700.0f, 2.0f, 5.0f);
    float flew = 0.0f;
    size_t woke = 0;
    float sleptAgainAt = -1.0f; // s after the blast, the last time it was put to sleep
    for (int i = 0; i < 60 * 12; ++i) {
        const size_t settled = s.breakables.rigid().settles();
        s.step();
        if (s.breakables.rigid().settles() > settled) sleptAgainAt = float(i + 1) / 60.0f;
        if (i == 5) {
            flew = s.breakables.rigid().rubbleSpeed();
            woke = s.world.lastStepParts().awakeBodies;
        }
    }
    EXPECT_GT(woke, 20u) << "the blast woke nothing";
    EXPECT_GT(flew, 0.1f) << "the blast moved nothing";
    EXPECT_LT(s.world.lastStepParts().awakeBodies, 20u) << "it never settled again";
    const size_t sleepsAfter = s.breakables.rigid().settles() - sleepsBefore;
    std::printf("after the second blast: put to sleep %zu times, the last %.1f s after it\n", sleepsAfter, double(sleptAgainAt));
    EXPECT_GE(sleepsAfter, 1u) << "it never went back to sleep after the blast";
    EXPECT_LE(sleepsAfter, 4u) << "after the blast it keeps waking up";
    EXPECT_LE(sleptAgainAt, 8.0f) << "after the blast it was still waking up and going back to sleep 8 s later";
}

// Task 132b: on soucouyant the same implosion's heap rocked for 83 s (370
// bodies awake at 0.2-0.4 m/s, 20-60 loud contacts a second: 12 t slabs
// rocking on 200 kg lumps) where the cloud's slept after 6 s. A heap of
// hulls is chaotic: another compiler, another thread count or a charge a
// few ms later and it comes down another way. So the heap is brought down
// several ways here (the outer charges' delay; 0 or 3 worker threads),
// and every one must be quiet (under 20 bodies awake, under 3 loud contacts
// a second, from then on) within 10 s of the charges: the heap is down about
// 4.5 s after them, so that is within about 5 s of it lying there (the
// cloud: 7 s each way). Task
// 132c: the 3-thread ways went quiet just after 9 s in one soucouyant run
// of four: the threads reported contacts in a different order each run.
// RigidWorld::takeContacts sorts them now, and a thread count gives the
// same heap as none, every run (the test checks it).
TEST(Demolition, TheRubbleGoesQuietWhicheverWayItFalls) {
    struct Way {
        int threads;
        float delay;
    };
    const std::vector<Way> ways = { { 0, 0.15f }, { 3, 0.15f }, { 0, 0.11f }, { 0, 0.19f }, { 3, 0.23f } };
    float worst = 0.0f;
    std::vector<std::pair<float, size_t>> results; // (quiet from, loudest second) per way
    for (const Way& way : ways) {
        Implosion s(2, way.threads, way.delay);
        ASSERT_NE(s.id, 0u);
        s.breakables.crumbleSpeed = 7.0f; // as the demo
        while (s.time < 1.3f) s.step();
        float since = 0.0f, quietFrom = 0.0f;
        size_t loud = 0, loudest = 0;
        constexpr int kSeconds = 16;
        for (int i = 0; i < 60 * kSeconds; ++i) {
            khy_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
            s.world.step(1.0f / 60.0f);
            const std::vector<khy::RigidWorld::Contact> contacts = s.world.takeContacts();
            for (const khy::RigidWorld::Contact& c : contacts)
                if (c.speed > 0.8f) ++loud; // what khy::AudioModule would play (impactThreshold)
            s.breakables.update(1.0f / 60.0f, contacts);
            s.time += 1.0f / 60.0f;
            since += 1.0f / 60.0f;
            if (std::getenv("KHY_DEMOLITION_TRACE") && (i + 1) % 30 == 0)
                std::printf("  %.1f s: %zu awake, speed %.3f m/s%s, %zu loud\n", double(since), s.world.lastStepParts().awakeBodies,
                            double(s.breakables.rigid().rubbleSpeed()), s.breakables.rigid().calming() ? " (calming)" : "", loud);
            if ((i + 1) % 60 == 0) { // each second: still noisy or awake? then it is quiet from the next one at the earliest
                if (loud >= 3 || s.world.lastStepParts().awakeBodies >= 20) quietFrom = since;
                if (since > 2.0f) loudest = std::max(loudest, loud);
                loud = 0;
            }
        }
        std::printf("threads %d, outer charges %.2f s later: quiet %.0f s after the charges (loudest second after 2 s: %zu contacts; %zu settles, %zu forced), %zu bodies awake at the end\n",
                    way.threads, double(way.delay), double(quietFrom), loudest, s.breakables.rigid().settles(), s.breakables.rigid().forcedSettles(), s.world.lastStepParts().awakeBodies);
        // Whole seconds, added up in floats: 10 s reads 10.00002.
        EXPECT_LE(quietFrom, 10.5f) << "threads " << way.threads << ", outer delay " << way.delay;
        EXPECT_LT(s.world.lastStepParts().awakeBodies, 20u);
        worst = std::max(worst, quietFrom);
        results.emplace_back(quietFrom, loudest);
    }
    std::printf("the slowest heap went quiet %.0f s after the charges\n", double(worst));
    // The first two ways differ only in the worker threads: the same heap.
    EXPECT_EQ(results[0], results[1]) << "3 worker threads brought the heap down another way than none";
}

// Task 132c: on soucouyant the jackhammer street ran at 47-56 fps (18-21 ms
// a frame) for the second half of its 40 s run. 17 s in, the chisel reached
// the soil: the street's one anchored piece, under every gravel piece. The
// rule that lifts a broken lump out of the road (most of its joints gone:
// break the rest) took the soil for a lump and broke its last joints, so
// all 113 pieces still held came loose at once as one body lying on the
// yard, and every blow from then on rocked and woke it. The soil is no
// lump: it never lifts out and never crumbles. The breaker walks the whole
// street the way the demo's AUTOFIRE does (7 spots a row, 5 rows), five
// ways (the order of the spots, how hard it hits: a heap of hulls is
// chaos, one way proves little). Every way: the street comes up
// lump by lump (no loose body of more than 30 pieces; before: 113), and
// once the breaker stops the loose lumps go to sleep.
TEST(Demolition, TheStreetStaysHeldWhereverTheChiselDigs) {
    struct Way {
        int threads;
        bool backwards; // the rows from the far side
        bool columns;   // column by column instead of row by row
        float power;
    };
    // (The worker threads no longer change the outcome: RigidWorld::takeContacts sorts.)
    const std::vector<Way> ways = { { 0, false, false, 1.0f }, { 3, false, false, 1.15f }, { 0, true, false, 1.0f }, { 0, false, true, 1.3f }, { 3, true, true, 0.8f } };
    for (const Way& way : ways) {
        khy::RigidWorld::Settings ws;
        ws.threads = way.threads;
        khy::RigidWorld world(ws);
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        khy::ScriptBreakables breakables(world);
        // The hold and the awake count were measured on the breakable's own friction and bounce; G542's rubble feel (concrete
        // grips, barely bounces) moves the lumps in the dug hole differently (gate 0fd09d89e: 122.3 awake vs under 120 on one
        // way) and is tested on its own (MaterialLibrary.RubbleMovesAsItsMaterialSays).
        breakables.rigid().rubbleFeel = 0;
        khy_destruct::Street st = khy_destruct::street();
        std::vector<glm::vec3> colours(st.fracture.chunks.size(), glm::vec3(0.5f));
        const uint32_t id = breakables.makeStructure(std::move(st.fracture), glm::vec3(0.0f), st.options, std::move(colours), "test");
        ASSERT_NE(id, 0u);
        khy_destruct::Wear wear(breakables);
        breakables.crumbleSpeed = 7.0f; // as the demo
        breakables.rigid().maxDebris = khy_destruct::kStreetDebris;
        breakables.rigid().restAfter = khy_destruct::kStreetRestAfter;
        breakables.rigid().removeBelow = -10.0f; // as the demo
        auto step = [&] {
            world.step(1.0f / 60.0f);
            breakables.update(1.0f / 60.0f, world.takeContacts());
        };
        for (int i = 0; i < 40; ++i) step(); // armed
        const khy::RigidBreakables& rb = breakables.rigid();
        size_t awakeSum = 0, awakeMost = 0, steps = 0;
        // The pieces of the biggest body that is not held, and how many are held.
        auto biggestLoose = [&] {
            std::map<khy::RigidWorld::BodyId, size_t> count;
            const khy::RigidFracture* f = rb.fracture(id);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (rb.chunkPresent(id, c) && !rb.anchored(id, c)) ++count[rb.bodyOf(id, c)];
            size_t most = 0;
            for (const auto& [b, n] : count) most = std::max(most, n);
            return most;
        };
        auto held = [&] {
            size_t n = 0;
            const khy::RigidFracture* f = rb.fracture(id);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (rb.chunkPresent(id, c) && rb.anchored(id, c)) ++n;
            return n;
        };
        const size_t heldBefore = held();
        size_t worstLoose = 0;
        // 7 x 5 spots over the 4 x 3 m street, 15 blows each, four steps
        // apart (the demo: 15 a second for a second, then on to the next).
        for (int a = 0; a < 35; ++a) {
            const int major = way.columns ? a / 5 : a / 7, minor = way.columns ? a % 5 : a % 7;
            int i = way.columns ? major : minor, j = way.columns ? minor : major;
            if (way.backwards) j = 4 - j;
            const glm::vec3 above(-1.5f + float(i) * 0.5f, 0.9f, -1.0f + float(j) * 0.5f);
            for (int b = 0; b < 15; ++b) {
                khy_destruct::hammerBlow(world, breakables, wear, above, glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, way.power);
                for (int k = 0; k < 4; ++k) {
                    step();
                    const size_t awakeNow = world.lastStepParts().awakeBodies;
                    awakeSum += awakeNow;
                    awakeMost = std::max(awakeMost, awakeNow);
                    ++steps;
                }
            }
            worstLoose = std::max(worstLoose, biggestLoose());
            if (std::getenv("KHY_STREET_TRACE") && a % 5 == 4) {
                // Why the loose bits stay awake: their speeds, and how high they lie.
                int bins[6] = {};
                size_t act = 0, debrisN = 0;
                float lowest = 1e9f, highest = -1e9f, spinSum = 0.0f;
                for (uint32_t obj : breakables.ids()) {
                    const khy::RigidFracture* f = rb.fracture(obj);
                    for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
                        const khy::RigidWorld::BodyId b = rb.bodyOf(obj, c);
                        if (b == khy::RigidWorld::kNoBody || rb.anchored(obj, c)) continue;
                        ++debrisN;
                        if (!world.isActive(b)) continue;
                        ++act;
                        const float v = glm::length(world.velocity(b));
                        spinSum += glm::length(world.angularVelocity(b));
                        bins[v < 0.01f ? 0 : v < 0.03f ? 1 : v < 0.1f ? 2 : v < 0.3f ? 3 : v < 1.0f ? 4 : 5]++;
                        const float y = world.transform(b)[3].y;
                        lowest = std::min(lowest, y);
                        highest = std::max(highest, y);
                    }
                }
                std::printf("  spot %d: %zu loose pieces, %zu awake: <1cm/s %d, <3 %d, <10 %d, <30 %d, <1m/s %d, faster %d; y %.2f..%.2f; spin %.2f rad/s on average; rests %zu\n", a + 1, debrisN, act, bins[0],
                            bins[1], bins[2], bins[3], bins[4], bins[5], double(lowest), double(highest), double(spinSum / float(std::max<size_t>(act, 1))), rb.restsLastStep());
            }
        }
        const size_t heldAfter = held();
        // The breaker stops: the lumps lying in the holes go to sleep.
        for (int i = 0; i < 60 * 6; ++i) step();
        const size_t awake = world.lastStepParts().awakeBodies;
        const double awakeMean = double(awakeSum) / double(std::max<size_t>(steps, 1));
        std::printf("threads %d%s%s, power %.1f: %zu of %zu pieces still held, biggest loose body %zu pieces, %zu bodies; while hammering %.0f bodies awake on average (most %zu); %zu awake 6 s after the last blow; %zu fell out of the world\n",
                    way.threads, way.backwards ? ", backwards" : "", way.columns ? ", by columns" : "", double(way.power), heldAfter, heldBefore, worstLoose,
                    rb.bodyCount(id), awakeMean, awakeMost, awake, rb.removedBelow());
        EXPECT_GE(heldAfter, 1u) << "the soil itself";
        EXPECT_LE(worstLoose, 30u) << "a slab of the street came loose as one body: threads " << way.threads;
        // The bits lying in the holes sleep while the breaker works on (the
        // cloud before restAfter and the debris budget: 200 to 600 awake).
        EXPECT_LT(awakeMean, 120.0) << "threads " << way.threads;
        EXPECT_LT(awake, 10u);
        EXPECT_LE(rb.removedBelow(), 5u) << "bits knocked through the ground: threads " << way.threads;
    }
}

// Exact pieces (task 144): the crane's steel building left alone stands,
// and its weight solver settles and goes idle, as with voxel pieces. (The
// demo's frame buildings keep voxel pieces; this guards the option.)
TEST(Demolition, AnExactBuildingStandsAndItsWeightSolverGoesIdle) {
    for (const bool exact : { false, true })
        for (const int threads : { 0, 3 }) {
            khy::RigidWorld::Settings settings;
            settings.threads = threads;
            khy::RigidWorld world(settings);
            khy::RigidWorld::BodyDesc g;
            g.shape = khy::RigidWorld::Shape::Box;
            g.motion = khy::RigidWorld::Motion::Static;
            g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
            g.position = glm::vec3(0.0f, -0.5f, 0.0f);
            world.add(g);
            khy::ScriptBreakables breakables(world);
            khy_destruct::FrameBuilding b = khy_destruct::frameBuilding(3, 2, 3.5f, 0, 0.9f, true); // the crane scene's
            b.structureOptions.exact = exact;
            khy::RigidFracture f = khy::makeStructure(b.parts, b.materials, b.structureOptions);
            std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.5f));
            const uint32_t id = breakables.makeStructure(std::move(f), glm::vec3(0.0f), b.options, std::move(colours), "test");
            ASSERT_NE(id, 0u);
            int lastBusy = -1;
            for (int i = 0; i < 600; ++i) {
                world.step(1.0f / 60.0f);
                breakables.update(1.0f / 60.0f, world.takeContacts());
                if (breakables.rigid().stressIterationsLastStep() > 0) lastBusy = i;
            }
            const size_t broken = breakables.rigid().fracture(id)->brokenCount();
            std::printf("exact %d, threads %d: %zu bonds broke standing, solver last busy at step %d\n", int(exact), threads, broken, lastBusy);
            EXPECT_LE(broken, 5u) << "exact " << exact << ", threads " << threads;
            EXPECT_LT(lastBusy, 300) << "exact " << exact << ", threads " << threads;
        }
}

// Task 189 (Kees: "the jackhammer is through the floor"): the chisel stood
// where one ray down its middle landed. Over a crack between two slabs that
// ray falls to the floor below, and the foot was drawn inside both slabs.
// The ring round the foot finds their top; with nothing in the way all
// rays agree, and a lump beside the middle lifts the foot onto it.
TEST(Demolition, TheChiselStandsOnTopOfTheFloorNotInACrack) {
    khy::RigidWorld::Settings ws;
    ws.threads = 0;
    khy::RigidWorld world(ws);
    auto slab = [&](glm::vec3 centre, glm::vec3 half) {
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = half;
        d.position = centre;
        return world.add(d);
    };
    slab({ 0.0f, -0.5f, 0.0f }, { 5.0f, 0.5f, 5.0f });                 // the floor, top at 0
    slab({ -0.51f, 0.15f, 0.0f }, { 0.5f, 0.15f, 0.5f });              // two slabs, top at 0.3,
    slab({ 0.51f, 0.15f, 0.0f }, { 0.5f, 0.15f, 0.5f });               // a 2 cm crack between them
    const auto lump = slab({ 3.04f, 0.05f, 0.0f }, { 0.02f, 0.05f, 0.02f }); // a 10 cm lump on the floor, 4 cm off the middle
    world.step(1.0f / 60.0f);
    const float foot = 0.05f;
    const khy_destruct::ChiselRest crack = khy_destruct::chiselRest(world, { 0.0f, 0.3f, 0.0f }, foot, 0.8f, 1.8f);
    ASSERT_TRUE(crack.hit);
    EXPECT_NEAR(crack.middleY, 0.0f, 0.01f) << "the middle ray alone falls down the crack (the old rule)";
    EXPECT_NEAR(crack.y, 0.3f, 0.01f) << "the foot rests on top of the slabs";
    const khy_destruct::ChiselRest flat = khy_destruct::chiselRest(world, { 2.0f, 0.0f, 2.0f }, foot, 0.8f, 1.8f);
    ASSERT_TRUE(flat.hit);
    EXPECT_NEAR(flat.y, 0.0f, 0.01f);
    EXPECT_NEAR(flat.middleY, flat.y, 1e-4f);
    const khy_destruct::ChiselRest beside = khy_destruct::chiselRest(world, { 3.0f, 0.0f, 0.0f }, foot, 0.8f, 1.8f);
    EXPECT_NEAR(beside.y, 0.1f, 0.01f) << "a lump under the edge of the foot holds it up";
    // Leaving the lump out (the accept filter) finds the floor again; a foot of no size is the middle ray.
    EXPECT_NEAR(khy_destruct::chiselRest(world, { 3.0f, 0.0f, 0.0f }, foot, 0.8f, 1.8f,
                                         [lump](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return b != lump; }).y, 0.0f, 0.01f);
    EXPECT_NEAR(khy_destruct::chiselRest(world, { 0.0f, 0.3f, 0.0f }, 0.0f, 0.8f, 1.8f).y, 0.0f, 0.01f);
    EXPECT_FALSE(khy_destruct::chiselRest(world, { 0.0f, -5.0f, 0.0f }, foot, 0.1f, 0.5f).hit);
}

// Task 218-1 / 218-12 (Kees 2026-11-16: "I threw a lot of impact grenades at the
// house and the demo died with 'munmap_chunk(): invalid pointer'"; "max 300-500
// pieces per breakable parent"): the demo's brick house, 60 grenades (blast,
// shatter the pieces next to it, 48 fragments striking and wearing pieces), the
// meshes rebuilt every step. It must run to the end, and no breakable ever holds
// more bodies than RigidBreakables::maxBodiesPerObject.
TEST(Demolition, AHouseUnderManyGrenadesStaysUnderItsPieceCap) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld world(settings);
    khy::ScriptBreakables breakables(world);
    khy::PieceWear wear(breakables);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    // The house of DestructionDemoModule::addHouse: steel posts, brick walls, steel ring beam, concrete roof.
    const float w = 6.0f, d = 4.5f, h = 2.8f, t = 0.3f, beam = 0.2f, roof = 0.2f;
    std::vector<khy::RigidFracture::Material> mats(3);
    khy::structureMaterial("brick", mats[0]);
    khy::structureMaterial("steel", mats[1]);
    khy::structureMaterial("concrete", mats[2]);
    std::vector<khy::StructurePart> parts;
    uint32_t seed = 31;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        khy::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = seed++;
        parts.push_back(p);
    };
    const float wx = w * 0.5f, dz = d * 0.5f;
    for (float sx : { -1.0f, 1.0f })
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(t, h, t), 1, 0.0f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w - 2.0f * t, h, t), 0, 0.22f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, 0.0f), glm::vec3(t, h, d - 2.0f * t), 0, 0.22f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h + beam * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w, beam, t), 1, 0.0f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h + beam * 0.5f, 0.0f), glm::vec3(t, beam, d - 2.0f * t), 1, 0.0f);
    part(glm::vec3(0.0f, h + beam + roof * 0.5f, 0.0f), glm::vec3(w, roof, d), 2, 1.2f);
    khy::StructureOptions so;
    so.cell = 0.06f;
    so.maxPiecesPerPart = 400;
    khy::RigidBreakables::Options o;
    o.fracture.enabled = true;
    o.fracture.blasts = true;
    o.fracture.smallest = 0.04f;
    o.fracture.dust = 0.018f;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    o.maxStressBreaks = 12;
    o.stressIterations = 48;
    khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colours(fr.chunks.size(), glm::vec3(0.5f));
    const uint32_t house = breakables.makeStructure(std::move(fr), glm::vec3(0.0f, 0.0f, -2.5f), o, std::move(colours), "house");
    ASSERT_NE(house, 0u);
    khy::RigidBreakables& rb = breakables.rigid();
    ASSERT_EQ(rb.maxBodiesPerObject, 500u);
    uint32_t rng = 7;
    auto next = [&rng](float lo, float hi) {
        rng = rng * 1664525u + 1013904223u;
        return lo + (hi - lo) * float(rng >> 8) / float(1u << 24);
    };
    std::vector<uint32_t> objects{ house };
    size_t mostBodies = 0;
    auto step = [&] {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
        const std::vector<khy::Vertex>*a, *b, *c, *e;
        breakables.meshLists(a, b, c, e);
        for (uint32_t id : breakables.ids()) mostBodies = std::max(mostBodies, rb.bodyCount(id));
    };
    for (int i = 0; i < 90; ++i) step();
    for (int n = 0; n < 60; ++n) {
        const glm::vec3 at(next(-3.5f, 3.5f), next(0.2f, 3.0f), next(-5.0f, 0.0f));
        rb.blast(at, 700.0f, 1.8f, 5.0f);
        std::vector<std::pair<uint32_t, uint32_t>> close;
        for (uint32_t id : std::vector<uint32_t>(objects)) {
            const khy::RigidFracture* f = rb.fracture(id);
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (rb.chunkPresent(id, c) && glm::length(glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)) - at) < 0.7f) close.emplace_back(id, c);
        }
        if (close.size() > 10) close.resize(10);
        for (const auto& [id, c] : close)
            if (const uint32_t made = wear.crumble(id, c, 3.0f, glm::vec3(0.0f, 6.0f, 0.0f))) objects.push_back(made);
        for (int k = 0; k < 48; ++k) { // the fragments
            const uint32_t id = objects[static_cast<size_t>(next(0.0f, float(objects.size()) - 0.01f))];
            const khy::RigidFracture* f = rb.fracture(id);
            if (!f || f->chunks.empty()) continue;
            const uint32_t c = uint32_t(next(0.0f, float(f->chunks.size()) - 0.01f));
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 pt = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            const glm::vec3 dir = glm::normalize(glm::vec3(next(-1.0f, 1.0f), next(-1.0f, 1.0f), next(-1.0f, 1.0f)) + glm::vec3(0.01f));
            rb.strike(id, pt, dir * 0.7f, 0.0f, 650.0f);
            if (rb.chunkPresent(id, c)) wear.add(id, c, 630.0f, pt, dir, -dir);
        }
        for (int i = 0; i < 6; ++i) step();
    }
    for (int i = 0; i < 300; ++i) step();
    EXPECT_LE(mostBodies, rb.maxBodiesPerObject) << "an object grew past its piece cap";
}

// G245 (the cost of awake breakable pieces, "0.7 ms at 200 awake, about 2 ms at 600", 1 Dec): a measurement, not a
// check, so it runs only with KHY_BENCH_AWAKE=1. Houses as the test above (KHY_BENCH_AWAKE_HOUSES, default 4) are
// blasted apart, then every step is timed in three parts (the physics step, ScriptBreakables::update, the mesh
// lists a renderer takes) and filed by how many bodies were awake. KHY_BENCH_AWAKE_THREADS: the physics threads (3).
// KHY_BENCH_AWAKE_MESH: buckets (ScriptModule's way, the default), instanced (buckets with instancedPieces, G472: phones'
// default) or lists (meshLists, the four whole lists).
TEST(Demolition, BenchCostByAwakePieces) {
    const char* on = std::getenv("KHY_BENCH_AWAKE");
    if (!on || std::string(on) != "1") GTEST_SKIP() << "a measurement: KHY_BENCH_AWAKE=1 runs it";
    const char* th = std::getenv("KHY_BENCH_AWAKE_THREADS");
    const char* hs = std::getenv("KHY_BENCH_AWAKE_HOUSES");
    khy::RigidWorld::Settings settings;
    settings.threads = th ? khy::toInt(th) : 3;
    const int houses = hs ? std::max(1, khy::toInt(hs)) : 4;
    const char* meshEnv = std::getenv("KHY_BENCH_AWAKE_MESH");
    const std::string mesh = meshEnv && *meshEnv ? meshEnv : "buckets";
    khy::RigidWorld world(settings);
    khy::ScriptBreakables breakables(world);
    breakables.instancedPieces = mesh == "instanced";
    std::vector<khy::ScriptBreakables::BucketChange> changed;
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(80.0f, 0.5f, 80.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    const float w = 6.0f, d = 4.5f, h = 2.8f, t = 0.3f, beam = 0.2f, roof = 0.2f;
    std::vector<khy::RigidFracture::Material> mats(3);
    khy::structureMaterial("brick", mats[0]);
    khy::structureMaterial("steel", mats[1]);
    khy::structureMaterial("concrete", mats[2]);
    khy::RigidBreakables::Options o;
    o.fracture.enabled = true;
    o.fracture.blasts = true;
    o.fracture.smallest = 0.04f;
    o.fracture.dust = 0.018f;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    o.maxStressBreaks = 12;
    o.stressIterations = 48;
    uint32_t seed = 31;
    std::vector<glm::vec3> centres;
    for (int k = 0; k < houses; ++k) {
        std::vector<khy::StructurePart> parts;
        auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
            khy::StructurePart p;
            p.centre = c;
            p.size = size;
            p.material = mat;
            p.chunk = chunk;
            p.seed = seed++;
            parts.push_back(p);
        };
        const float wx = w * 0.5f, dz = d * 0.5f;
        for (float sx : { -1.0f, 1.0f })
            for (float sz : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(t, h, t), 1, 0.0f);
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w - 2.0f * t, h, t), 0, 0.22f);
        for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, 0.0f), glm::vec3(t, h, d - 2.0f * t), 0, 0.22f);
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h + beam * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w, beam, t), 1, 0.0f);
        for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h + beam * 0.5f, 0.0f), glm::vec3(t, beam, d - 2.0f * t), 1, 0.0f);
        part(glm::vec3(0.0f, h + beam + roof * 0.5f, 0.0f), glm::vec3(w, roof, d), 2, 1.2f);
        khy::StructureOptions so;
        so.cell = 0.06f;
        so.maxPiecesPerPart = 400;
        khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
        std::vector<glm::vec3> colours(fr.chunks.size(), glm::vec3(0.5f));
        const glm::vec3 at(float(k) * 10.0f - float(houses - 1) * 5.0f, 0.0f, 0.0f);
        ASSERT_NE(breakables.makeStructure(std::move(fr), at, o, std::move(colours), "house"), 0u);
        centres.push_back(at);
    }
    khy::RigidBreakables& rb = breakables.rigid();
    struct Bucket { int steps = 0; double physics = 0.0, update = 0.0, meshes = 0.0; std::vector<double> totals; };
    std::map<size_t, Bucket> buckets; // by awake / 100
    size_t mostAwake = 0;
    double stressMs = 0.0; // G616: the weight solve's share, and what it broke (the same collapse with a cheaper solve)
    size_t stressIterations = 0, stressBreaks = 0;
    auto step = [&](bool measure) {
        using clock = std::chrono::steady_clock;
        const auto a = clock::now();
        world.step(1.0f / 60.0f);
        const auto b = clock::now();
        breakables.update(1.0f / 60.0f, world.takeContacts());
        const auto c = clock::now();
        if (mesh == "lists") {
            const std::vector<khy::Vertex>*v0, *v1, *v2, *v3;
            breakables.meshLists(v0, v1, v2, v3);
        } else {
            changed.clear();
            breakables.meshBuckets(changed);
        }
        const auto e = clock::now();
        if (!measure) return;
        auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
        const size_t awake = world.lastStepParts().awakeBodies;
        mostAwake = std::max(mostAwake, awake);
        Bucket& k = buckets[awake / 100];
        ++k.steps;
        k.physics += ms(a, b);
        k.update += ms(b, c);
        k.meshes += ms(c, e);
        k.totals.push_back(ms(a, e));
        stressMs += rb.stressMsLastStep();
        stressIterations += size_t(rb.stressIterationsLastStep());
        stressBreaks += rb.stressBreaksLastStep();
    };
    for (int i = 0; i < 90; ++i) step(false);
    uint32_t rng = 7;
    auto next = [&rng](float lo, float hi) {
        rng = rng * 1664525u + 1013904223u;
        return lo + (hi - lo) * float(rng >> 8) / float(1u << 24);
    };
    // Four blasts a house over the first second, then the heaps fall, roll and go to sleep.
    for (int n = 0; n < 4; ++n) {
        for (const glm::vec3& c : centres) rb.blast(c + glm::vec3(next(-2.5f, 2.5f), next(0.5f, 3.0f), next(-1.8f, 1.8f)), 700.0f, 1.8f, 5.0f);
        for (int i = 0; i < 15; ++i) step(true);
    }
    // KHY_BENCH_AWAKE_PROFILE=<file.json>: a profiler capture of the 2 s right after the blasts (most pieces awake).
    const char* capture = std::getenv("KHY_BENCH_AWAKE_PROFILE");
    if (capture && *capture) {
        khy::Profiler::CaptureOptions co;
        co.path = capture;
        ASSERT_TRUE(khy::Profiler::get().startCapture(co));
    }
    for (int i = 0; i < 60 * 10; ++i) {
        step(true);
        if (capture && *capture && i == 120) khy::Profiler::get().stopCapture();
    }
    std::printf("G245 bench: %d houses, %d physics threads, meshes by %s, most awake %zu\n", houses, settings.threads, mesh.c_str(), mostAwake);
    std::printf("  awake      steps  physics ms  breakables ms  meshes ms  total avg  total p95\n");
    for (auto& [k, b] : buckets) {
        std::sort(b.totals.begin(), b.totals.end());
        const double p95 = b.totals[std::min(b.totals.size() - 1, size_t(double(b.totals.size()) * 0.95))];
        std::printf("  %3zu-%-5zu  %5d  %10.3f  %13.3f  %9.3f  %9.3f  %9.3f\n", k * 100, k * 100 + 99, b.steps, b.physics / b.steps,
                    b.update / b.steps, b.meshes / b.steps, (b.physics + b.update + b.meshes) / b.steps, p95);
    }
    size_t bodies = 0;
    for (uint32_t id : breakables.ids()) bodies += rb.bodyCount(id);
    std::printf("  weight solve %.1f ms over the run, %zu iterations, %zu bond(s) broke under weight; %zu bodies at the end\n", stressMs,
                stressIterations, stressBreaks, bodies);
    EXPECT_GT(mostAwake, 0u);
}

// G616 (the weight solve costs 3.3 ms a step while houses fall): a measurement, run with KHY_BENCH_STRESS=1. One house
// as the bench above is built and armed, then its weight solve is timed on its own, three ways: from nothing (a cold
// solve, as when a house first stands), after the 40 bonds nearest the middle of a wall broke (as a blast does), and
// after a corner column's bottom bonds broke (the load moves far). KHY_BENCH_STRESS_OUT=<file> writes every bond's load
// ratio after each solve; KHY_BENCH_STRESS_REF=<file> compares with such a file (a faster solve must carry the same).
TEST(Demolition, BenchStressSolve) {
    const char* on = std::getenv("KHY_BENCH_STRESS");
    if (!on || std::string(on) != "1") GTEST_SKIP() << "a measurement: KHY_BENCH_STRESS=1 runs it";
    khy::RigidWorld::Settings settings;
    settings.threads = 1;
    khy::RigidWorld world(settings);
    khy::ScriptBreakables breakables(world);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(40.0f, 0.5f, 40.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    const float w = 6.0f, d = 4.5f, h = 2.8f, t = 0.3f, beam = 0.2f, roof = 0.2f;
    std::vector<khy::RigidFracture::Material> mats(3);
    khy::structureMaterial("brick", mats[0]);
    khy::structureMaterial("steel", mats[1]);
    khy::structureMaterial("concrete", mats[2]);
    khy::RigidBreakables::Options o;
    o.fracture.enabled = true;
    o.fracture.blasts = true;
    o.fracture.smallest = 0.04f;
    o.fracture.dust = 0.018f;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    o.maxStressBreaks = 12;
    o.stressIterations = 48;
    uint32_t seed = 31;
    std::vector<khy::StructurePart> parts;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        khy::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = seed++;
        parts.push_back(p);
    };
    const float wx = w * 0.5f, dz = d * 0.5f;
    for (float sx : { -1.0f, 1.0f })
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(t, h, t), 1, 0.0f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w - 2.0f * t, h, t), 0, 0.22f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, 0.0f), glm::vec3(t, h, d - 2.0f * t), 0, 0.22f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h + beam * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w, beam, t), 1, 0.0f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h + beam * 0.5f, 0.0f), glm::vec3(t, beam, d - 2.0f * t), 1, 0.0f);
    part(glm::vec3(0.0f, h + beam + roof * 0.5f, 0.0f), glm::vec3(w, roof, d), 2, 1.2f);
    khy::StructureOptions so;
    so.cell = 0.06f;
    so.maxPiecesPerPart = 400;
    khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colours(fr.chunks.size(), glm::vec3(0.5f));
    const uint32_t house = breakables.makeStructure(std::move(fr), glm::vec3(0.0f), o, std::move(colours), "house");
    ASSERT_NE(house, 0u);
    khy::RigidBreakables& rb = breakables.rigid();
    for (int i = 0; i < 90; ++i) {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
    }
    const khy::StressSolver* armed = rb.stress(house);
    ASSERT_NE(armed, nullptr);
    const float tolerance = rb.stressTolerance;
    std::vector<float> ratios;
    struct Case { const char* name; std::vector<uint32_t> cut; };
    std::vector<Case> cases{ { "cold (from nothing)", {} }, { "wall hole (40 bonds)", {} }, { "column foot", {} } };
    { // the 40 bonds nearest the middle of the front wall
        std::vector<std::pair<float, uint32_t>> near;
        for (uint32_t k = 0; k < armed->bonds.size(); ++k)
            if (!armed->bonds[k].broken) near.emplace_back(glm::length(armed->bonds[k].centre - glm::vec3(0.0f, 1.4f, dz - t * 0.5f)), k);
        std::sort(near.begin(), near.end());
        for (size_t i = 0; i < std::min<size_t>(40, near.size()); ++i) cases[1].cut.push_back(near[i].second);
    }
    for (uint32_t k = 0; k < armed->bonds.size(); ++k) { // a corner column's bonds in its lowest 0.4 m
        const glm::vec3 c = armed->bonds[k].centre;
        if (!armed->bonds[k].broken && std::fabs(c.x - (wx - t * 0.5f)) < t * 0.6f && std::fabs(c.z - (dz - t * 0.5f)) < t * 0.6f && c.y < 0.4f)
            cases[2].cut.push_back(k);
    }
    std::printf("G616 stress bench: %zu nodes, %zu bonds, tolerance %.1e\n", armed->nodes.size(), armed->bonds.size(), double(tolerance));
    std::printf("  case                     cut  iterations   ms (best of 5)  over 1\n");
    const char* regionsEnv = std::getenv("KHY_BENCH_STRESS_REGIONS"); // StressSolver::coarseRegions (default as shipped)
    const int regions = regionsEnv && *regionsEnv ? khy::toInt(regionsEnv) : armed->coarseRegions;
    std::printf("  coarse regions %d\n", regions);
    khy::StressSolver standing = *armed;
    standing.coarseRegions = regions;
    standing.resetForces();
    standing.prepare();
    while (!standing.solve(1000, tolerance).converged) {}
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        double best = 1e30;
        int iterations = 0;
        khy::StressSolver done;
        for (int rep = 0; rep < 5; ++rep) {
            khy::StressSolver s = ci == 0 ? *armed : standing;
            s.coarseRegions = regions;
            if (ci == 0) s.resetForces();
            for (uint32_t k : cases[ci].cut) s.bonds[k].broken = true;
            const auto a = std::chrono::steady_clock::now();
            s.prepare();
            int its = 0;
            for (int guard = 0; guard < 100; ++guard) {
                const khy::StressSolver::Result r = s.solve(1000, tolerance);
                its += r.iterations;
                if (r.converged) break;
            }
            best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
            iterations = its;
            done = s;
        }
        size_t over = 0;
        for (uint32_t k = 0; k < done.bonds.size(); ++k) {
            const float r = done.bonds[k].broken ? 0.0f : done.load(k).ratio;
            over += r > 1.0f;
            ratios.push_back(r);
        }
        std::printf("  %-22s %5zu  %10d  %15.2f  %6zu\n", cases[ci].name, cases[ci].cut.size(), iterations, best, over);
    }
    if (const char* out = std::getenv("KHY_BENCH_STRESS_OUT"); out && *out) {
        FILE* f = std::fopen(out, "wb");
        ASSERT_NE(f, nullptr);
        std::fwrite(ratios.data(), sizeof(float), ratios.size(), f);
        std::fclose(f);
    }
    if (const char* ref = std::getenv("KHY_BENCH_STRESS_REF"); ref && *ref) {
        FILE* f = std::fopen(ref, "rb");
        ASSERT_NE(f, nullptr);
        std::vector<float> before(ratios.size());
        const size_t got = std::fread(before.data(), sizeof(float), before.size(), f);
        std::fclose(f);
        ASSERT_EQ(got, ratios.size());
        float worst = 0.0f;
        size_t flipped = 0;
        for (size_t i = 0; i < ratios.size(); ++i) {
            worst = std::max(worst, std::fabs(ratios[i] - before[i]));
            flipped += (ratios[i] > 1.0f) != (before[i] > 1.0f);
        }
        std::printf("  against the reference: largest load ratio change %.4f, %zu bond(s) crossed 1\n", double(worst), flipped);
    }
}
