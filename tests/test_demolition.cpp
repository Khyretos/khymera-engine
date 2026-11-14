// The destruction demo's implosion (demos/destruction_demo/Demolition.h) with
// no window: the same four-floor frame building and the same charges, on a
// plain ground, run for a few seconds. A building brought down well ends in
// a pile on its footprint, not standing a storey lower.
#include "Demolition.h"

#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <utility>
#include <vector>

namespace {

struct Implosion {
    kke::RigidWorld world;
    kke::ScriptBreakables breakables;
    kke_destruct::FrameBuilding building;
    std::vector<kke_destruct::Charge> charges;
    uint32_t id = 0;
    float time = 0.0f;
    static kke::RigidWorld::Settings settings(int threads) {
        kke::RigidWorld::Settings s;
        s.threads = threads;
        return s;
    }
    explicit Implosion(int chargedFloors, int threads = 0, float outerDelay = 0.15f) : world(settings(threads)), breakables(world) {
        kke::RigidWorld::BodyDesc g;
        g.shape = kke::RigidWorld::Shape::Box;
        g.motion = kke::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        building = kke_destruct::frameBuilding(4, 3, 3.0f, 1, 1.0f, false); // the demo's Implosion scene
        kke::RigidFracture f = kke::makeStructure(building.parts, building.materials, building.structureOptions);
        std::vector<glm::vec3> colours(f.chunks.size(), glm::vec3(0.5f));
        id = breakables.makeStructure(std::move(f), glm::vec3(0.0f), building.options, std::move(colours), "test");
        charges = kke_destruct::implosionCharges(building, glm::vec3(0.0f), chargedFloors, outerDelay);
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
    const float before = kke_destruct::highestPiece(s.breakables.rigid(), s.id);
    EXPECT_GT(before, 12.0f); // four storeys of 3.25 m
    float since = 0.0f;
    const bool trace = std::getenv("KKE_DEMOLITION_TRACE") != nullptr;
    for (int i = 0; i < 60 * 8; ++i) {
        kke_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
        s.step();
        since += 1.0f / 60.0f;
        if (trace && i % 15 == 0) {
            const kke::RigidBreakables& rb = s.breakables.rigid();
            std::printf("t %.2f s: top %.2f m, %zu bodies\n", double(since), double(kke_destruct::highestPiece(rb, s.id)), rb.bodyCount(s.id));
            const kke::RigidFracture* f = rb.fracture(s.id);
            std::map<kke::RigidWorld::BodyId, std::pair<int, float>> per; // pieces, lowest y
            std::map<kke::RigidWorld::BodyId, bool> fixed;
            for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                if (!rb.chunkPresent(s.id, c)) continue;
                const kke::RigidWorld::BodyId b = rb.bodyOf(s.id, c);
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
    const float after = kke_destruct::highestPiece(s.breakables.rigid(), s.id);
    // The soucouyant stills of 2026-11-08: about one storey down, still standing (~10 m).
    EXPECT_LT(after, 2.0f * s.building.storey) << "a pile at most two storeys high, from " << before << " m";
}

namespace {

// The widest side of piece `c` of `object` (object space).
float pieceWidth(const kke::RigidBreakables& rb, uint32_t object, uint32_t c) {
    const kke::RigidFracture* f = rb.fracture(object);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : f->chunks[c].hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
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
    kke::RigidWorld::Settings ws;
    ws.threads = 0;
    kke::RigidWorld world(ws);
    kke::RigidWorld::BodyDesc g;
    g.shape = kke::RigidWorld::Shape::Box;
    g.motion = kke::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    kke::ScriptBreakables breakables(world);
    kke_destruct::Street st = kke_destruct::street();
    std::vector<glm::vec3> colours(st.fracture.chunks.size(), glm::vec3(0.5f));
    const uint32_t id = breakables.makeStructure(std::move(st.fracture), glm::vec3(0.0f), st.options, std::move(colours), "test");
    ASSERT_NE(id, 0u);
    kke_destruct::Wear wear(breakables);
    breakables.crumbleSpeed = 7.0f; // as the demo
    auto step = [&] {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
    };
    for (int i = 0; i < 40; ++i) step(); // armed (armAfterSeconds 0.5 s)

    const glm::vec2 lo(-0.4f, -0.4f), hi(0.4f, 0.4f);
    auto stonesLeft = [&](bool print) {
        int left = 0;
        const kke::RigidBreakables& rb = breakables.rigid();
        for (uint32_t obj : breakables.ids()) {
            const kke::RigidFracture* f = rb.fracture(obj);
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
                    kke_destruct::hammerBlow(world, breakables, wear, above, glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, 1.0f);
                    step();
                }
            }
    for (int i = 0; i < 60; ++i) step();
    // Then onto each stone still lying there, as a player walks the breaker
    // onto what is left: every one the chisel sits on has to break.
    for (int round = 0; round < 6; ++round) {
        std::vector<glm::vec3> targets;
        const kke::RigidBreakables& rb = breakables.rigid();
        for (uint32_t obj : breakables.ids()) {
            const kke::RigidFracture* f = rb.fracture(obj);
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
                kke_destruct::hammerBlow(world, breakables, wear, glm::vec3(t.x, 0.9f, t.z), glm::vec3(0.0f, -1.0f, 0.0f), 1.2f, 1.0f);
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
    const bool trace = std::getenv("KKE_DEMOLITION_TRACE") != nullptr;
    size_t loud = 0;
    for (int i = 0; i < 60 * 30; ++i) {
        kke_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
        s.world.step(1.0f / 60.0f);
        const std::vector<kke::RigidWorld::Contact> contacts = s.world.takeContacts();
        if (i >= 60 * 29)
            for (const kke::RigidWorld::Contact& c : contacts)
                if (c.speed > 0.8f) ++loud; // what kke::AudioModule would play (impactThreshold)
        s.breakables.update(1.0f / 60.0f, contacts);
        s.time += 1.0f / 60.0f;
        since += 1.0f / 60.0f;
        if (trace && i % 120 == 0) {
            std::printf("t %.0f s: %zu awake, %zu bodies, %zu objects, rubble speed %.3f m/s\n", double(since), s.world.lastStepParts().awakeBodies, s.breakables.rigid().bodyCount(s.id),
                        s.breakables.ids().size(), double(s.breakables.rigid().rubbleSpeed()));
        }
    }
    const size_t awake = s.world.lastStepParts().awakeBodies;
    std::printf("30 s after the blast: %zu bodies awake, %zu loud contacts in the last second, put to sleep %zu times\n", awake, loud, s.breakables.rigid().settles());
    EXPECT_LT(awake, 20u);
    EXPECT_LT(loud, 3u);
    // A blast in it wakes it: the pieces round it fly, then it settles again.
    s.breakables.rigid().blast(glm::vec3(0.0f, 0.5f, 0.0f), 700.0f, 2.0f, 5.0f);
    float flew = 0.0f;
    size_t woke = 0;
    for (int i = 0; i < 60 * 12; ++i) {
        s.step();
        if (i == 5) {
            flew = s.breakables.rigid().rubbleSpeed();
            woke = s.world.lastStepParts().awakeBodies;
        }
    }
    EXPECT_GT(woke, 20u) << "the blast woke nothing";
    EXPECT_GT(flew, 0.1f) << "the blast moved nothing";
    EXPECT_LT(s.world.lastStepParts().awakeBodies, 20u) << "it never settled again";
    EXPECT_EQ(s.breakables.rigid().settles(), 2u);
}

// Task 132b: on soucouyant the same implosion's heap rocked for 83 s (370
// bodies awake at 0.2-0.4 m/s, 20-60 loud contacts a second: 12 t slabs
// rocking on 200 kg lumps) where the cloud's slept after 6 s. A heap of
// hulls is chaotic: another compiler, another thread count or a charge a
// few ms later and it comes down another way. So the heap is brought down
// several ways here (worker threads, the outer charges' delay), and every
// one must be quiet (under 20 bodies awake, under 3 loud contacts a second,
// from then on) within 9 s of the charges: the heap is down about 4.5 s
// after them, so that is within about 4 s of it lying there.
TEST(Demolition, TheRubbleGoesQuietWhicheverWayItFalls) {
    struct Way {
        int threads;
        float delay;
    };
    const std::vector<Way> ways = { { 0, 0.15f }, { 3, 0.15f }, { 0, 0.11f }, { 0, 0.19f }, { 3, 0.23f } };
    float worst = 0.0f;
    for (const Way& way : ways) {
        Implosion s(2, way.threads, way.delay);
        ASSERT_NE(s.id, 0u);
        s.breakables.crumbleSpeed = 7.0f; // as the demo
        while (s.time < 1.3f) s.step();
        float since = 0.0f, quietFrom = 0.0f;
        size_t loud = 0, loudest = 0;
        constexpr int kSeconds = 16;
        for (int i = 0; i < 60 * kSeconds; ++i) {
            kke_destruct::fireDue(s.charges, since, s.breakables, { s.id }, 1.0f);
            s.world.step(1.0f / 60.0f);
            const std::vector<kke::RigidWorld::Contact> contacts = s.world.takeContacts();
            for (const kke::RigidWorld::Contact& c : contacts)
                if (c.speed > 0.8f) ++loud; // what kke::AudioModule would play (impactThreshold)
            s.breakables.update(1.0f / 60.0f, contacts);
            s.time += 1.0f / 60.0f;
            since += 1.0f / 60.0f;
            if (std::getenv("KKE_DEMOLITION_TRACE") && (i + 1) % 30 == 0)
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
        EXPECT_LE(quietFrom, 9.0f) << "threads " << way.threads << ", outer delay " << way.delay;
        EXPECT_LT(s.world.lastStepParts().awakeBodies, 20u);
        worst = std::max(worst, quietFrom);
    }
    std::printf("the slowest heap went quiet %.0f s after the charges\n", double(worst));
}

// Exact pieces (task 144): the crane's steel building left alone stands,
// and its weight solver settles and goes idle, as with voxel pieces. (The
// demo's frame buildings keep voxel pieces; this guards the option.)
TEST(Demolition, AnExactBuildingStandsAndItsWeightSolverGoesIdle) {
    for (const bool exact : { false, true })
        for (const int threads : { 0, 3 }) {
            kke::RigidWorld::Settings settings;
            settings.threads = threads;
            kke::RigidWorld world(settings);
            kke::RigidWorld::BodyDesc g;
            g.shape = kke::RigidWorld::Shape::Box;
            g.motion = kke::RigidWorld::Motion::Static;
            g.halfExtents = glm::vec3(60.0f, 0.5f, 60.0f);
            g.position = glm::vec3(0.0f, -0.5f, 0.0f);
            world.add(g);
            kke::ScriptBreakables breakables(world);
            kke_destruct::FrameBuilding b = kke_destruct::frameBuilding(3, 2, 3.5f, 0, 0.9f, true); // the crane scene's
            b.structureOptions.exact = exact;
            kke::RigidFracture f = kke::makeStructure(b.parts, b.materials, b.structureOptions);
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
