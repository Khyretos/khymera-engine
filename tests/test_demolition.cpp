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
    static kke::RigidWorld::Settings settings() {
        kke::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }
    explicit Implosion(int chargedFloors) : world(settings()), breakables(world) {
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
        charges = kke_destruct::implosionCharges(building, glm::vec3(0.0f), chargedFloors, 0.15f);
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
