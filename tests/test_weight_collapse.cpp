// G1019 (KD, Kees 2026-12-21: "I saw some columns explode, but I didn't see the house collapse"): a two-storey brick
// house whose ground floor is blown out on its left two thirds (KD's strip test, G616-scene.lua) must bring its upper
// storey down within seconds. Before G1019 a joint gave under weight only once the weight solve had settled, and every
// break started a new solve: the storey hung on, losing one or two joints every half second.
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace {

struct StripHouse {
    khy::RigidWorld world;
    khy::RigidBreakables rb;
    khy::RigidBreakables::ObjectId id = 0;
    long iterations = 0;
    static khy::RigidWorld::Settings single() {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }
    // early: RigidBreakables' own G1019 defaults; else the settled-only solve of before (stressEarlyMargin 0, stressBurst 1).
    explicit StripHouse(bool early) : world(single()), rb(world) {
        if (!early) {
            rb.stressEarlyMargin = 0.0f;
            rb.stressBurst = 1.0f;
        }
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(80.0f, 0.5f, 80.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        std::vector<khy::RigidFracture::Material> mats(4);
        khy::structureMaterial("brick", mats[0]);
        khy::structureMaterial("concrete", mats[1]);
        khy::structureMaterial("wood", mats[2]);
        khy::structureMaterial("steel", mats[3]);
        // KD's meteor house size: 15 x 7.5 m, two storeys of 2.8 m brick walls (0.4 m pieces), timber floors.
        const float W = 15.0f, D = 7.5f, H = 2.8f, t = 0.2f, floor = 0.2f;
        std::vector<khy::StructurePart> parts;
        auto part = [&](glm::vec3 c, glm::vec3 s, uint8_t m, float chunk, bool anchor = false) {
            khy::StructurePart p;
            p.centre = c;
            p.size = s;
            p.material = m;
            p.chunk = chunk;
            p.anchor = anchor;
            p.seed = uint32_t(parts.size() + 1);
            parts.push_back(p);
        };
        part({ 0.0f, 0.1f, 0.0f }, { W + 1.0f, 0.2f, D + 1.0f }, 1, 0.0f, true); // the footing
        for (int storey = 0; storey < 2; ++storey) {
            const float y0 = 0.2f + float(storey) * (H + floor);
            part({ 0.0f, y0 + H / 2, -D / 2 + t / 2 }, { W, H, t }, 0, 0.4f);
            part({ 0.0f, y0 + H / 2, D / 2 - t / 2 }, { W, H, t }, 0, 0.4f);
            part({ -W / 2 + t / 2, y0 + H / 2, 0.0f }, { t, H, D - 2 * t }, 0, 0.4f);
            part({ W / 2 - t / 2, y0 + H / 2, 0.0f }, { t, H, D - 2 * t }, 0, 0.4f);
            part({ -W / 6, y0 + H / 2, 0.0f }, { t, H, D - 2 * t }, 0, 0.4f); // the inner walls
            part({ W / 6, y0 + H / 2, 0.0f }, { t, H, D - 2 * t }, 0, 0.4f);
            part({ 0.0f, y0 + H + floor / 2, 0.0f }, { W, floor, D }, 2, 1.0f); // the floor above
        }
        khy::StructureOptions so;
        so.cell = 0.1f;
        so.maxPiecesPerPart = 400;
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.armAfterSeconds = 0.5f;
        o.fracture.enabled = true;
        o.fracture.blasts = true;
        id = rb.add(khy::makeStructure(parts, mats, so), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    }
    // The share of the upper storey (pieces whose middle is over 3 m) still standing.
    float upperStanding() const {
        const khy::RigidFracture* f = rb.fracture(id);
        size_t up = 0, all = 0;
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            if (f->chunks[c].centre.y > 3.0f) {
                ++all;
                up += rb.anchored(id, c) ? 1 : 0;
            }
        return all ? float(up) / float(all) : 0.0f;
    }
    void step(int frame, bool blasts) {
        // KD's strip charges (G616-scene.lua): six, 8 frames apart, low in the walls of the left two thirds.
        if (blasts && frame >= 60 && frame <= 100 && (frame - 60) % 8 == 0) {
            const float at[6][2] = { { -6.2f, 2.6f }, { -6.2f, -2.6f }, { -2.6f, 2.6f }, { -2.6f, -2.6f }, { 0.8f, 2.6f }, { 0.8f, -2.6f } };
            const int q = (frame - 60) / 8;
            rb.blast(glm::vec3(at[q][0], 0.9f, at[q][1]), 400000.0f, 3.3f, 4.0f);
        }
        world.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, world.takeContacts());
        iterations += rb.stressIterationsLastStep();
    }
};

} // namespace

TEST(WeightCollapse, AHouseWithoutItsGroundFloorBringsItsUpperStoreyDown) {
    StripHouse now(true), before(false);
    ASSERT_NE(now.id, 0u);
    float nowAt8 = 1.0f, beforeAt8 = 1.0f;
    for (int frame = 0; frame <= 60 + 8 * 60; ++frame) {
        now.step(frame, true);
        before.step(frame, true);
        if (frame == 60 + 8 * 60) {
            nowAt8 = now.upperStanding();
            beforeAt8 = before.upperStanding();
        }
    }
    std::printf("[ G1019 ] 8 s after the first charge: upper storey standing %.0f%% (before G1019: %.0f%%); %zu early weight breaks; "
                "weight solve over 8 s %ld iterations (before: %ld)\n",
                100.0 * double(nowAt8), 100.0 * double(beforeAt8), now.rb.earlyStressBreaks(), now.iterations, before.iterations);
    // Cloud model, five sizes of these charges: down in 3.5 to 6 s (one too weak to bring it down either way); before: none in 10 s.
    EXPECT_LT(nowAt8, 0.05f) << "the storey over the blown-out ground floor comes down";
    EXPECT_GT(beforeAt8, 0.5f) << "the settled-only solve of before left it hanging (cloud: 62% still up after 9 s)";
    EXPECT_GT(now.rb.earlyStressBreaks(), 0u);
    // Total solving over the 8 s: G1019 alone (oldest-first trim) 10 187 vs 12 082 before. With G1029's trim (small pieces go
    // first, 1 m pieces never) other loose pieces stay lying on what stands, so their loads start more solves: 13 000-17 000 vs
    // ~12 100 over trim orders tried [cloud]. Each step's share stays capped by stressWorkPerStep (x stressBurst for 1.5 s).
    EXPECT_LT(now.iterations, before.iterations * 3 / 2) << "a house that comes down costs at most half again the solving of before";
}

TEST(WeightCollapse, AnIntactHouseLosesNoMoreThanBefore) {
    StripHouse now(true), before(false);
    size_t nowBreaks = 0, beforeBreaks = 0;
    for (int frame = 0; frame < 4 * 60; ++frame) {
        now.step(frame, false);
        before.step(frame, false);
        nowBreaks += now.rb.stressBreaksLastStep();
        beforeBreaks += before.rb.stressBreaksLastStep();
    }
    std::printf("[ G1019 ] no charges, 4 s: %zu weight breaks (%zu early), before G1019 %zu\n", nowBreaks, now.rb.earlyStressBreaks(), beforeBreaks);
    EXPECT_EQ(nowBreaks, beforeBreaks) << "what gives under its own weight is the same; only sooner";
    EXPECT_GT(now.upperStanding(), 0.99f);
    EXPECT_GT(before.upperStanding(), 0.99f);
}
