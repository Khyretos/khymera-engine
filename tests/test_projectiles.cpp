// khy::Projectiles (bullets that fly, push, go through or bounce) and khy::Dents.
#include "khy/Dents.h"
#include "khy/MaterialLibrary.h"
#include "khy/Steps.h"
#include "khy/Projectiles.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

enum : uint32_t { kWood = 1, kBrick = 2, kSteel = 3 };

khy::RigidWorld::BodyId wall(khy::RigidWorld& w, const glm::vec3& at, float thickness, uint32_t material, bool fixed = true) {
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = fixed ? khy::RigidWorld::Motion::Static : khy::RigidWorld::Motion::Dynamic;
    d.halfExtents = glm::vec3(1.0f, 1.0f, thickness * 0.5f);
    d.position = at;
    d.material = material;
    return w.add(d);
}

struct Range {
    khy::RigidWorld world{ single() };
    khy::Projectiles shots{ world };
    std::vector<khy::Projectiles::Hit> hits;
    Range() {
        shots.materialOf = [](uint32_t m) {
            return m == kWood ? khy::Projectiles::wood() : m == kSteel ? khy::Projectiles::steel() : khy::Projectiles::brick();
        };
        shots.onHit = [this](const khy::Projectiles::Hit& h) { hits.push_back(h); };
    }
    void run(float seconds) {
        for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, seconds, 1.0f / 60.0f)) {
            world.step(1.0f / 60.0f);
            shots.step(1.0f / 60.0f);
        }
    }
};

} // namespace

TEST(Projectiles, ABulletDropsAndSlowsOnItsWay) {
    Range r;
    r.shots.fire(glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, 0.0f, -380.0f), khy::Projectiles::pistol());
    r.run(0.5f);
    ASSERT_EQ(r.shots.shots().size(), 1u);
    const khy::Projectiles::Shot& s = r.shots.shots()[0];
    EXPECT_NEAR(s.position.y, 10.0f - 0.5f * 9.81f * 0.25f, 0.1f); // half a second of falling
    EXPECT_LT(glm::length(s.velocity), 380.0f * 0.85f);         // air drag
    EXPECT_GT(-s.position.z, 120.0f);
}

TEST(Projectiles, ItGoesThroughThinWoodButStopsInThickBrick) {
    Range r;
    wall(r.world, glm::vec3(0, 1, -5), 0.02f, kWood);
    wall(r.world, glm::vec3(0, 1, -10), 0.3f, kBrick);
    r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, -380.0f), khy::Projectiles::pistol());
    r.run(0.2f);
    // In and out of the plank, then stuck in the brick.
    ASSERT_EQ(r.hits.size(), 3u);
    EXPECT_TRUE(r.hits[0].through);
    EXPECT_TRUE(r.hits[1].exit);
    EXPECT_NEAR(r.hits[1].point.z, -5.01f, 0.005f);
    EXPECT_LT(r.hits[1].energy, r.hits[0].energy);
    EXPECT_TRUE(r.hits[2].stopped);
    // Each hit carries the bullet's mass: its momentum, for wearing a breakable down.
    for (const khy::Projectiles::Hit& h : r.hits) EXPECT_FLOAT_EQ(h.mass, khy::Projectiles::pistol().mass);
    EXPECT_NEAR(r.hits[1].energy, 0.5f * r.hits[1].mass * glm::dot(r.hits[1].velocity, r.hits[1].velocity), 1.0f);
    EXPECT_NEAR(r.hits[2].point.z, -9.85f, 0.005f);
    EXPECT_TRUE(r.shots.shots().empty());
}

TEST(Projectiles, ARifleGetsThroughBrickAPistolDoesNot) {
    for (int rifle = 0; rifle < 2; ++rifle) {
        Range r;
        wall(r.world, glm::vec3(0, 1, -10), 0.1f, kBrick);
        r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, rifle ? -850.0f : -380.0f), rifle ? khy::Projectiles::rifle() : khy::Projectiles::pistol());
        r.run(0.2f);
        ASSERT_FALSE(r.hits.empty());
        EXPECT_EQ(r.hits[0].through, rifle == 1) << (rifle ? "rifle" : "pistol");
    }
}

TEST(Projectiles, AGlancingShotBouncesOffSteel) {
    Range r;
    // A steel floor plate; shot at it 10 degrees off its surface.
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Static;
    d.halfExtents = glm::vec3(5.0f, 0.01f, 5.0f);
    d.material = kSteel;
    r.world.add(d);
    const float a = glm::radians(10.0f);
    r.shots.fire(glm::vec3(0, 0.5f, 2.0f), glm::vec3(0, -std::sin(a), -std::cos(a)) * 380.0f, khy::Projectiles::pistol());
    r.run(0.1f);
    ASSERT_FALSE(r.hits.empty());
    EXPECT_TRUE(r.hits[0].ricochet);
    ASSERT_EQ(r.shots.shots().size(), 1u) << "it flies on";
    EXPECT_GT(r.shots.shots()[0].velocity.y, 0.0f) << "upwards, off the plate";
    // Head on, it stops in the steel.
    Range h;
    h.world.add(d);
    h.shots.fire(glm::vec3(0, 0.5f, 0), glm::vec3(0, -380.0f, 0), khy::Projectiles::pistol());
    h.run(0.05f);
    ASSERT_FALSE(h.hits.empty());
    EXPECT_TRUE(h.hits[0].stopped);
}

// Task 187 (research/souls-dungeon-tools.md 5b): a bow's arrow drops and slows on the way ...
TEST(Projectiles, AnArrowDropsAndSlowsOnItsWay) {
    Range r;
    r.shots.fire(glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, 0.0f, -60.0f), khy::Projectiles::arrow());
    r.run(40.0f / 60.0f); // about 40 m
    ASSERT_EQ(r.shots.shots().size(), 1u);
    const khy::Projectiles::Shot& s = r.shots.shots()[0];
    EXPECT_NEAR(s.position.y, 10.0f - 0.5f * 9.81f * (40.0f / 60.0f) * (40.0f / 60.0f), 0.15f) << "about 2.2 m of drop over 40 m";
    const float speed = glm::length(s.velocity);
    EXPECT_LT(speed, 58.0f) << "a fletched shaft loses speed to the air";
    EXPECT_GT(speed, 50.0f) << "but not like a ball: about a tenth over 40 m";
}

namespace {
enum : uint32_t { kHelmet = 7, kFlesh = 8 };
// A 1.5 mm steel helmet plate (2 cm of collision) at z = -5 facing +z, a head of flesh 20 cm deep 1 cm behind it.
struct HelmetRange : Range {
    HelmetRange() {
        shots.materialOf = [](uint32_t m) {
            if (m == kHelmet) {
                khy::ProjectileMaterial steel = khy::Projectiles::steelSheet();
                steel.sheet = 0.0015f;
                return steel;
            }
            return m == kFlesh ? khy::Projectiles::flesh() : m == kWood ? khy::Projectiles::wood() : khy::Projectiles::brick();
        };
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = glm::vec3(0.3f, 0.3f, 0.01f);
        d.position = glm::vec3(0.0f, 1.0f, -5.0f);
        d.material = kHelmet;
        world.add(d);
        d.halfExtents = glm::vec3(0.3f, 0.3f, 0.1f);
        d.position = glm::vec3(0.0f, 1.0f, -5.12f); // its face 1 cm behind the helmet's
        d.material = kFlesh;
        world.add(d);
    }
};
} // namespace

// ... and by its speed, its angle and how hard the surface is, it glances off or goes in: a slow arrow bounces off a
// steel helmet, a fast one pierces it and sticks in the head behind, slowed there; the same fast arrow on the slant
// glances off (it brings less across the surface, and the path through is longer).
TEST(Projectiles, ASlowArrowGlancesOffAHelmetAFastOnePiercesItAndSticksBehind) {
    {
        HelmetRange r;
        r.shots.fire(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -45.0f), khy::Projectiles::arrow());
        r.run(0.3f);
        ASSERT_FALSE(r.hits.empty());
        EXPECT_TRUE(r.hits[0].ricochet) << "45 m/s straight on: off the helmet";
        EXPECT_FALSE(r.hits[0].through);
        for (const khy::Projectiles::Hit& h : r.hits) EXPECT_NE(h.material, uint32_t(kFlesh)) << "nothing reached the head";
    }
    {
        HelmetRange r;
        r.shots.fire(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, -80.0f), khy::Projectiles::arrow());
        r.run(0.3f);
        ASSERT_EQ(r.hits.size(), 3u) << "in and out of the helmet, then the head";
        EXPECT_TRUE(r.hits[0].through) << "80 m/s straight on: through the helmet";
        EXPECT_TRUE(r.hits[1].exit);
        EXPECT_LT(glm::length(r.hits[1].velocity), 0.8f * glm::length(r.hits[0].velocity)) << "the plate took its share";
        EXPECT_TRUE(r.hits[2].stopped);
        EXPECT_EQ(r.hits[2].material, uint32_t(kFlesh));
        EXPECT_GT(r.hits[2].depth, 0.03f) << "it went into the head";
        EXPECT_LT(r.hits[2].depth, 0.2f) << "and stopped in it, slowed by the flesh";
        EXPECT_TRUE(r.shots.shots().empty());
    }
    {
        HelmetRange r;
        const float off = glm::radians(45.0f); // 45 degrees off the helmet's surface: past steel's 30 degree glance
        r.shots.fire(glm::vec3(0.0f, 1.0f + 5.0f * std::tan(off), 0.0f), glm::vec3(0.0f, -std::sin(off), -std::cos(off)) * 80.0f,
                     khy::Projectiles::arrow());
        r.run(0.3f);
        ASSERT_FALSE(r.hits.empty());
        EXPECT_TRUE(r.hits[0].ricochet) << "the same 80 m/s arrow on the slant glances off";
    }
}

// In wood it bites and stays, as deep as its energy goes.
TEST(Projectiles, AnArrowSticksInAWoodTargetAsDeepAsItsEnergyGoes) {
    Range r;
    wall(r.world, glm::vec3(0, 1, -10), 0.3f, kWood);
    r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, -55.0f), khy::Projectiles::arrow());
    r.run(0.4f);
    ASSERT_EQ(r.hits.size(), 1u);
    EXPECT_TRUE(r.hits[0].stopped);
    EXPECT_FALSE(r.hits[0].ricochet) << "wood is soft: it bites";
    // About 43 J into wood at 4000 J/m x 0.25: about 4 cm.
    EXPECT_GT(r.hits[0].depth, 0.025f);
    EXPECT_LT(r.hits[0].depth, 0.06f);
    EXPECT_NEAR(r.hits[0].point.z, -9.85f, 0.005f);
}

TEST(Projectiles, ItPushesWhatItHits) {
    Range r;
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.halfExtents = glm::vec3(0.1f);
    d.mass = 1.0f;
    d.position = glm::vec3(0, 1, -3);
    d.material = kSteel; // stops it: all its momentum
    const auto box = r.world.add(d);
    r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, -380.0f), khy::Projectiles::pistol());
    r.shots.step(1.0f / 60.0f);
    // 8 g at ~380 m/s into 1 kg: ~3 m/s.
    EXPECT_NEAR(r.world.velocity(box).z, -0.008f * 380.0f, 0.4f);
}

TEST(Dents, AHitDimplesAPlateAndBothFacesMoveTogether) {
    khy::Dents plate = khy::Dents::box(glm::vec3(1.0f, 1.0f, 0.01f), 40);
    plate.maxDepth = 0.05f;
    const float moved = plate.dent(glm::vec3(0, 0, 0.005f), glm::vec3(0, 0, -1), 0.1f, 0.02f);
    EXPECT_NEAR(moved, 0.02f, 0.002f);
    // At the middle: the front face (was +5 mm) and the back (was -5 mm) both 2 cm further in.
    float front = -1.0f, back = 1.0f, far = 0.0f;
    for (size_t i = 0; i < plate.positions().size(); ++i) {
        const glm::vec3& p = plate.positions()[i];
        if (glm::length(glm::vec2(p.x, p.y)) < 0.01f) {
            front = std::max(front, p.z);
            back = std::min(back, p.z);
        }
        if (std::fabs(p.x) > 0.4f) far = std::max(far, std::fabs(std::fabs(p.z) - 0.005f));
    }
    EXPECT_NEAR(front, 0.005f - 0.02f, 0.003f);
    EXPECT_NEAR(back, -0.005f - 0.02f, 0.003f);
    EXPECT_LT(far, 1e-5f) << "away from the hit nothing moves";
    // Hit again and again: never deeper than maxDepth.
    for (int i = 0; i < 20; ++i) plate.dent(glm::vec3(0, 0, 0.0f), glm::vec3(0, 0, -1), 0.1f, 0.02f);
    EXPECT_LE(plate.deepest(), 0.05f + 1e-4f);
    // The dent's sides lean: normals there aren't straight out any more.
    bool leaning = false;
    for (size_t i = 0; i < plate.positions().size(); ++i)
        if (plate.positions()[i].z > -0.06f && std::fabs(plate.normals()[i].z) < 0.95f && glm::length(glm::vec2(plate.positions()[i])) < 0.09f) leaning = true;
    EXPECT_TRUE(leaning);
    plate.reset();
    EXPECT_EQ(plate.deepest(), 0.0f);
}

// 220c-C: metal tears where it is stretched most, steel only under a big force, aluminium sooner, Kevlar after many
// hits; the same rounds into the same spot of a 1.6 x 2 m plate (the material range's).
TEST(Dents, MetalTearsWhereItIsStretchedMostAluminiumFirst) {
    auto shotsToTear = [](const char* name, float energy) {
        const khy::MaterialInfo& m = *khy::MaterialLibrary::shared().find(name);
        khy::Dents plate = khy::Dents::box(glm::vec3(1.6f, 2.0f, 0.02f), 64);
        plate.maxDepth = m.dent;
        plate.tearStretch = m.stretch;
        int shots = 1;
        for (; shots <= 60; ++shots) {
            const float depth = std::min(0.5f * plate.maxDepth, m.dentDepth(energy)); // as the destruction demo's bullets
            plate.dent(glm::vec3(0.2f, 0.3f, 0.01f), glm::vec3(0, 0, -1), 0.025f + depth * 1.5f, depth);
            if (plate.tornTriangles() > 0) {
                // The hole is where it was hit.
                EXPECT_LT(glm::length(glm::vec2(plate.lastTear()) - glm::vec2(0.2f, 0.3f)), 0.06f) << name;
                break;
            }
        }
        return shots; // 61: never
    };
    const float pistol = 578.0f, rifle = 3270.0f; // 8 g at 380 m/s, 9.5 g at 830 m/s
    const int steelPistol = shotsToTear("steel", pistol), alPistol = shotsToTear("aluminium", pistol), kevlarPistol = shotsToTear("kevlar", pistol);
    const int steelRifle = shotsToTear("steel", rifle), alRifle = shotsToTear("aluminium", rifle);
    std::printf("[ tears ] pistol: steel %d, aluminium %d, Kevlar %d; rifle: steel %d, aluminium %d (61 = never)\n", steelPistol, alPistol,
                kevlarPistol, steelRifle, alRifle);
    EXPECT_GT(steelPistol, 60) << "a pistol never tears steel";
    EXPECT_LE(steelRifle, 10) << "rifle rounds in one spot do";
    EXPECT_LE(alPistol, 15) << "aluminium tears sooner";
    EXPECT_LT(alRifle, steelRifle);
    EXPECT_GT(kevlarPistol, alPistol) << "Kevlar soaks up more pistol rounds before it frays open";
    EXPECT_FALSE(kevlarPistol > 60);
}

// 220c-C: a big blow folds a plate along a line (a crease the width of the plate), and the fold stays when it is
// dented again (dents measure from the folded shape); reset() brings back the flat, whole plate.
TEST(Dents, ABigBlowFoldsAPlateAlongALineAndItStays) {
    const khy::MaterialInfo& al = *khy::MaterialLibrary::shared().find("aluminium");
    const khy::MaterialInfo& steel = *khy::MaterialLibrary::shared().find("steel");
    const float ball = 0.3f * 0.5f * 30.0f * 22.0f * 22.0f; // the range's steel ball, as the demo spreads it
    EXPECT_GT(al.foldDepth(ball), steel.foldDepth(ball)) << "aluminium folds deeper than steel";
    EXPECT_EQ(al.foldDepth(0.5f * al.crease), 0.0f) << "below its crease a blow only dents";
    khy::Dents plate = khy::Dents::box(glm::vec3(1.6f, 2.0f, 0.02f), 64);
    plate.maxDepth = al.dent;
    const float fold = al.foldDepth(ball);
    ASSERT_GT(fold, 0.01f);
    plate.fold(glm::vec3(0.3f, 0.1f, 0.01f), glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), 1.0f, fold);
    // Along the line (y = 0.1) the front face is in by `fold` from one side to the other: a crease, not a dimple.
    float lo = 1.0f, hi = -1.0f;
    for (const glm::vec3& p : plate.positions())
        if (std::fabs(p.y - 0.1f) < 0.02f && std::fabs(p.x) < 0.75f && p.z > -fold - 0.005f) { // the front face
            lo = std::min(lo, p.z);
            hi = std::max(hi, p.z);
        }
    EXPECT_LT(hi - lo, 0.005f) << "even along the line";
    EXPECT_NEAR(hi, 0.01f - fold, 0.006f);
    // Dents after it never pull the fold back out.
    for (int i = 0; i < 10; ++i) plate.dent(glm::vec3(-0.5f, 0.1f, 0.01f - fold), glm::vec3(0, 0, -1), 0.1f, 0.03f);
    float atLine = -1.0f;
    for (const glm::vec3& p : plate.positions())
        if (std::fabs(p.y - 0.1f) < 0.02f && std::fabs(p.x - 0.5f) < 0.02f) atLine = std::max(atLine, p.z);
    EXPECT_NEAR(atLine, 0.01f - fold, 0.006f) << "the fold stays";
    plate.reset();
    EXPECT_EQ(plate.tornTriangles(), 0u);
    for (const glm::vec3& p : plate.positions()) ASSERT_LE(std::fabs(p.z), 0.0101f);
}

// Row 220 (179adf965): the range's cardboard sheet folded at the 1st ball and lost its whole lower half at the 2nd (the
// fold's straight sides stretched every triangle in the band past cardboard's stretch at once), the top left hanging.
// With foldStretchShare a fold only bends: two balls on the same line tear nothing; 0 is the old way (the band tears).
TEST(Dents, AFoldBendsCardboardWithoutTearingAWholeBandAway) {
    const khy::MaterialInfo& card = *khy::MaterialLibrary::shared().find("cardboard");
    const float ball = 0.3f * 0.5f * 30.0f * 22.0f * 22.0f; // the range's steel ball, as the demo spreads it
    const float fold = card.foldDepth(ball);
    ASSERT_GT(fold, 0.5f) << "cardboard folds deep";
    auto twoBalls = [&](float share) {
        khy::Dents plate = khy::Dents::box(glm::vec3(1.6f, 2.0f, 0.02f), 80);
        plate.maxDepth = card.dent;
        plate.tearStretch = card.stretch;
        plate.foldStretchShare = share;
        for (int i = 0; i < 2; ++i) plate.fold(glm::vec3(0.0f, -0.3f, 0.01f), glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), 1.0f, fold);
        float deepest = 0.0f;
        for (const glm::vec3& p : plate.positions()) deepest = std::max(deepest, -p.z);
        return std::make_pair(plate.tornTriangles(), deepest);
    };
    const auto capped = twoBalls(0.9f);
    EXPECT_EQ(capped.first, 0u) << "a fold bends, it doesn't tear";
    EXPECT_GT(capped.second, 0.5f) << "and it still folds deep";
    const auto before = twoBalls(0.0f);
    EXPECT_GT(before.first, 1000u) << "the old way tore the whole band off";
}

// G780: the range's ball folds a cardboard plate (the demo folds board first and leaves out the dent), and the plate's
// body follows the fold row by row (solidParts bent), so the next ball meets the board where it is drawn.
TEST(Dents, ABallFoldsCardboardAndItsBodyFollowsTheFold) {
    const khy::MaterialInfo& card = *khy::MaterialLibrary::shared().find("cardboard");
    const float ball = 0.3f * 0.5f * 30.0f * 22.0f * 22.0f; // as in AFoldBendsCardboardWithoutTearingAWholeBandAway
    khy::Dents plate = khy::Dents::box(glm::vec3(1.6f, 2.0f, 0.02f), 80);
    plate.maxDepth = card.dent;
    plate.tearStretch = card.stretch;
    plate.foldStretchShare = 0.9f; // the demo's
    const float moved = plate.fold(glm::vec3(0.0f, -0.35f, 0.01f), glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), 1.0f, card.foldDepth(ball));
    EXPECT_GT(moved, 0.4f) << "one ball bends the board well back";
    EXPECT_EQ(plate.tornTriangles(), 0u) << "and tears nothing";
    auto frontOf = [](const std::vector<glm::vec3>& box) {
        float z = box[0].z;
        for (const glm::vec3& c : box) z = std::max(z, c.z);
        return z;
    };
    const auto made = plate.solidParts(0.1f, 0.38f);
    const auto bent = plate.solidParts(0.1f, 0.38f, true);
    ASSERT_EQ(made.size(), 20u);
    ASSERT_EQ(bent.size(), 20u) << "still one box a row: nothing tore";
    EXPECT_NEAR(frontOf(made[6]), 0.01f, 1e-3f) << "as made: the fold left out";
    EXPECT_LT(frontOf(bent[6]), 0.01f - 0.3f) << "bent: the row at the crease went back with it";
    EXPECT_NEAR(frontOf(bent[19]), 0.01f, 1e-3f) << "the top row, past the fold's reach, stays";
}

// A torn hole opens in the plate's collision too (khy::Dents::solidParts): a ball thrown at the hole goes through,
// one thrown at the whole plate beside it bounces off.
TEST(Dents, ABallGoesThroughATornHoleAndBouncesOffTheRest) {
    const khy::MaterialInfo& al = *khy::MaterialLibrary::shared().find("aluminium");
    khy::Dents plate = khy::Dents::box(glm::vec3(1.6f, 2.0f, 0.02f), 64);
    plate.maxDepth = al.dent;
    plate.tearStretch = al.stretch;
    const auto whole = plate.solidParts(0.1f, 0.38f);
    EXPECT_EQ(whole.size(), 20u) << "whole: one box a row";
    // Tear a hole at the middle with rifle rounds round it (the ball is 19 cm across; the hole must be wider).
    for (int i = 0; i < 40; ++i) {
        const float a = float(i) * 0.9f, r = 0.02f + 0.004f * float(i % 10);
        const float depth = std::min(0.5f * plate.maxDepth, al.dentDepth(3270.0f));
        plate.dent(glm::vec3(r * std::cos(a), r * std::sin(a), 0.01f), glm::vec3(0, 0, -1), 0.025f + depth * 1.5f, depth);
    }
    ASSERT_GT(plate.tornTriangles(), 0u);
    glm::vec2 tlo(1e9f), thi(-1e9f);
    for (const glm::vec3& t : plate.tears()) {
        tlo = glm::min(tlo, glm::vec2(t));
        thi = glm::max(thi, glm::vec2(t));
    }
    std::printf("[ hole ] %zu torn, from %.2f %.2f to %.2f %.2f\n", plate.tornTriangles(), double(tlo.x), double(tlo.y), double(thi.x), double(thi.y));
    const auto parts = plate.solidParts(0.1f, 0.38f);
    EXPECT_GT(parts.size(), 20u) << "rows with a hole are cut in two";
    for (const auto& part : parts) {
        ASSERT_EQ(part.size(), 8u);
        bool coversMiddle = true;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& c : part) {
            lo = glm::min(lo, c);
            hi = glm::max(hi, c);
        }
        coversMiddle = lo.x < 0.0f && hi.x > 0.0f && lo.y < 0.0f && hi.y > 0.0f;
        EXPECT_FALSE(coversMiddle) << "nothing left where it tore";
        EXPECT_NEAR(hi.z, 0.01f, 1e-4f);
        EXPECT_NEAR(lo.z, -0.39f, 1e-4f);
    }
    auto throwAt = [](const std::vector<std::vector<glm::vec3>>& pieces, const glm::vec2& at) {
        khy::RigidWorld w;
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Compound;
        d.motion = khy::RigidWorld::Motion::Static;
        d.parts = pieces;
        d.hullRadius = 0.002f;
        d.position = glm::vec3(0.0f, 2.0f, 0.0f);
        w.add(d);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.radius = 0.097f; // the range's 30 kg steel ball
        b.mass = 30.0f;
        b.position = glm::vec3(at.x, 2.0f + at.y, 2.0f);
        b.velocity = glm::vec3(0.0f, 0.0f, -22.0f);
        const auto ball = w.add(b);
        for (int i = 0; i < 15; ++i) w.step(1.0f / 60.0f); // 0.25 s: it falls 30 cm, 4 cm by the plate
        return w.position(ball).z;
    };
    EXPECT_GT(throwAt(whole, glm::vec2(0.0f)), 0.0f) << "the whole plate stops it";
    EXPECT_LT(throwAt(parts, glm::vec2(0.0f)), -1.0f) << "through the hole";
    EXPECT_GT(throwAt(parts, glm::vec2(0.0f, 0.6f)), 0.0f) << "off the plate above it";
}
