// ENG-F34: pre-cut objects breaking on Jolt (khy::RigidFracture, khy::RigidBreakables).
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"
#include "khy/StressSolver.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include "TestOptional.h"

namespace {

khy::RigidFracture slab(glm::vec3 size, float cell, float chunk, uint32_t seed, float strength = 400.0f) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const khy::TetMeshData mesh = khy::voxelizeToTets(p, idx, cell, 100000).mesh;
    khy::FractureSeedOptions o;
    o.chunkSize = chunk;
    o.seed = seed;
    const khy::BakedFracture baked = khy::bakeFracture(mesh, o);
    return khy::makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, strength);
}

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

khy::RigidWorld::BodyId ball(khy::RigidWorld& w, glm::vec3 at, glm::vec3 velocity, float mass) {
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = 0.12f;
    b.mass = mass;
    b.position = at;
    b.velocity = velocity;
    return w.add(b);
}

// Steps the world and the breakables together, like a game's frame.
void run(khy::RigidWorld& w, khy::RigidBreakables& br, int steps) {
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        br.step(1.0f / 60.0f, w.takeContacts());
    }
}

} // namespace

TEST(RigidFracture, PiecesBondsAndCrackFacesAddUp) {
    const khy::RigidFracture f = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3);
    ASSERT_GT(f.chunks.size(), 6u);
    float vol = 0.0f;
    for (const auto& c : f.chunks) {
        vol += c.volume;
        EXPECT_GE(c.hull.size(), 4u);
        EXPECT_EQ(c.crackFaces.size(), c.crackFaceNeighbour.size() * 3);
    }
    EXPECT_NEAR(vol, 0.2f, 0.01f);
    ASSERT_FALSE(f.bonds.empty());
    // Every bond is between two different pieces, and shows up as crack faces on both.
    float bondArea = 0.0f, crackArea = 0.0f;
    for (const auto& b : f.bonds) {
        EXPECT_LT(b.a, b.b);
        EXPECT_GT(b.area, 0.0f);
        bondArea += b.area;
    }
    for (const auto& c : f.chunks)
        for (size_t t = 0; t + 2 < c.crackFaces.size(); t += 3)
            crackArea += 0.5f * glm::length(glm::cross(c.crackFaces[t + 1] - c.crackFaces[t], c.crackFaces[t + 2] - c.crackFaces[t]));
    EXPECT_NEAR(crackArea, 2.0f * bondArea, bondArea * 1e-3f);
    // Crack faces face out of their piece: none points far inwards, and together they point out.
    for (const auto& c : f.chunks) {
        float out = 0.0f;
        for (size_t t = 0; t + 2 < c.crackFaces.size(); t += 3) {
            const glm::vec3 n = glm::cross(c.crackFaces[t + 1] - c.crackFaces[t], c.crackFaces[t + 2] - c.crackFaces[t]);
            const glm::vec3 mid = (c.crackFaces[t] + c.crackFaces[t + 1] + c.crackFaces[t + 2]) / 3.0f;
            out += glm::dot(n, mid - c.centre);
        }
        EXPECT_GT(out, 0.0f);
    }
    // The outside faces add up to the slab's surface.
    float outer = 0.0f;
    for (const auto& c : f.chunks)
        for (size_t t = 0; t + 2 < c.outerFaces.size(); t += 3)
            outer += 0.5f * glm::length(glm::cross(c.outerFaces[t + 1] - c.outerFaces[t], c.outerFaces[t + 2] - c.outerFaces[t]));
    EXPECT_NEAR(outer, 2.0f * (1.0f + 0.2f + 0.2f), 0.05f);
    // Whole, it is one island.
    std::vector<uint32_t> all(f.chunks.size());
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
    EXPECT_EQ(f.islands(all).size(), 1u);
}

TEST(RigidFracture, HitsBreakOnlyNearbyBondsAndSplitIntoIslands) {
    khy::RigidFracture f = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 100.0f);
    std::vector<uint32_t> all(f.chunks.size());
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
    // Too light: nothing.
    EXPECT_EQ(f.damage(glm::vec3(0.4f, 0.4f, 0.0f), 0.5f, 0.3f), 0u);
    // Hard, at a corner: bonds near it go, bonds far away keep every bit of health.
    std::vector<float> health;
    health.reserve(f.bonds.size());
    for (const auto& b : f.bonds) health.push_back(b.health);
    const size_t broke = f.damage(glm::vec3(0.45f, 0.45f, 0.0f), 200.0f, 0.3f);
    EXPECT_GT(broke, 0u);
    for (size_t i = 0; i < f.bonds.size(); ++i)
        if (glm::length(f.bonds[i].centre - glm::vec3(0.45f, 0.45f, 0.0f)) >= 0.3f) {
            EXPECT_FLOAT_EQ(f.bonds[i].health, health[i]);
        }
    const auto groups = f.islands(all);
    EXPECT_GT(groups.size(), 1u);
    size_t pieces = 0;
    std::set<uint32_t> seen;
    for (const auto& g : groups) {
        pieces += g.size();
        EXPECT_TRUE(std::is_sorted(g.begin(), g.end()));
        seen.insert(g.begin(), g.end());
    }
    EXPECT_EQ(pieces, f.chunks.size());
    EXPECT_EQ(seen.size(), f.chunks.size());
    // Damage limited to some pieces leaves bonds to the others alone.
    khy::RigidFracture g2 = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 1.0f);
    EXPECT_EQ(g2.damage(glm::vec3(0.0f), 1000.0f, 5.0f, { 0 }), 0u); // one piece alone has no bonds among `chunks`
    // Same cut, same pieces and bonds: the same on every machine.
    const khy::RigidFracture again = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 100.0f);
    ASSERT_EQ(again.bonds.size(), f.bonds.size());
    for (size_t i = 0; i < f.bonds.size(); ++i) {
        EXPECT_EQ(again.bonds[i].a, f.bonds[i].a);
        EXPECT_EQ(again.bonds[i].b, f.bonds[i].b);
    }
}

TEST(RigidWorld, CompoundBodiesFallAsOne) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Compound;
    auto cube = [](float x) {
        std::vector<glm::vec3> c;
        c.reserve(8);
        for (int i = 0; i < 8; ++i) c.push_back(glm::vec3(x + float(i & 1), float((i >> 1) & 1), float((i >> 2) & 1)));
        return c;
    };
    d.parts = { cube(0.0f), cube(2.0f) };
    d.density = 1000.0f;
    d.position = glm::vec3(0.0f, 2.0f, 0.0f);
    const auto b = w.add(d);
    ASSERT_NE(b, khy::RigidWorld::kNoBody);
    EXPECT_NEAR(w.mass(b), 2000.0f, 100.0f); // two cubic metres of water
    EXPECT_NEAR(w.centerOfMass(b).x, 1.5f, 0.05f);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(w.position(b).y, 0.3f);
    EXPECT_GT(w.position(b).y, -0.3f);
    d.parts = { { { 0, 0, 0 } } };
    EXPECT_EQ(w.add(d), khy::RigidWorld::kNoBody); // a part needs 4 points
}

TEST(RigidBreakables, AWallStandsUntilABallBreaksIt) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.4f; // a short reach, so groups of pieces are left to break again
    khy::RigidFracture f = slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5);
    const size_t pieces = f.chunks.size();
    const auto wall = br.add(std::move(f), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    ASSERT_NE(wall, 0u);
    EXPECT_EQ(br.bodyCount(wall), 1u);
    // Standing on its own weight it stays whole.
    run(w, br, 120);
    EXPECT_EQ(br.bodyCount(wall), 1u);
    EXPECT_EQ(br.fracture(wall)->brokenCount(), 0u);
    // A cannonball: 8 kg at 20 m/s into the upper half.
    const auto shot = ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
    run(w, br, 90);
    EXPECT_GT(br.bodyCount(wall), 3u);
    EXPECT_GT(br.fracture(wall)->brokenCount(), 0u);
    // Every piece is still in exactly one body.
    size_t present = 0;
    for (uint32_t c = 0; c < pieces; ++c) present += br.chunkPresent(wall, c);
    EXPECT_EQ(present, pieces);
    // Pieces near the hit were knocked back; the wall's foot mostly stayed.
    int knocked = 0;
    for (uint32_t c = 0; c < pieces; ++c) {
        const glm::vec3 home = br.fracture(wall)->chunks[c].centre + glm::vec3(0.0f, 0.61f, 0.0f);
        const glm::vec3 now = glm::vec3(br.chunkTransform(wall, c) * glm::vec4(br.fracture(wall)->chunks[c].centre, 1.0f));
        if (home.y > 0.8f && now.z < home.z - 0.2f) ++knocked;
    }
    EXPECT_GT(knocked, 0);
    (void)shot;
}

// Row 28 (destruction sounds): a wall that comes apart queues its breaks for AudioModule while collectBreaks is on: where,
// how many loose pieces and how heavy; with it off nothing is queued.
TEST(RigidBreakables, AWallThatComesApartQueuesItsBreaksForTheSound) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.4f;
    o.material = 7;
    const auto wall = br.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    ASSERT_NE(wall, 0u);
    khy::RigidBreakables::collectBreaks(true);
    run(w, br, 120);
    EXPECT_TRUE(khy::RigidBreakables::takeBreaks().empty()); // standing: nothing broke
    ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
    run(w, br, 90);
    const std::vector<khy::RigidBreakables::Break> breaks = khy::RigidBreakables::takeBreaks();
    ASSERT_FALSE(breaks.empty());
    for (const khy::RigidBreakables::Break& b : breaks) {
        EXPECT_GT(b.pieces, 0u);
        EXPECT_GT(b.mass, 0.0f);
        EXPECT_EQ(b.audioMaterial, 7u);
        EXPECT_TRUE(b.material.empty()); // one material: the object's own (Options::material)
        EXPECT_LT(std::fabs(b.point.z), 2.5f);
        EXPECT_GT(b.point.y, -0.5f);
        EXPECT_LT(b.point.y, 2.5f);
    }
    EXPECT_TRUE(khy::RigidBreakables::takeBreaks().empty()); // taken
    khy::RigidBreakables::collectBreaks(false);
    ball(w, glm::vec3(-0.3f, 0.4f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
    run(w, br, 90);
    EXPECT_TRUE(khy::RigidBreakables::takeBreaks().empty());
}

// Options::minHitSpeed (G480, CB "real hits only"): a heavy thing leaning into a wall slowly, as settling rubble does,
// breaks nothing once the wall asks for a faster hit; without it the same slow push wears the wall; a real hit still breaks.
TEST(RigidBreakables, ASlowHeavyTouchBreaksNothingWhenTheWallAsksForARealHit) {
    size_t broken[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidBreakables br(w);
        khy::RigidBreakables::Options o;
        o.density = 2000.0f;
        o.strength = 60.0f;
        o.radius = 0.4f;
        o.minHitSpeed = k == 0 ? 0.0f : 1.5f;
        const auto wall = br.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
        run(w, br, 120);
        if (k < 2) ball(w, glm::vec3(0.1f, 0.9f, 0.45f), glm::vec3(0.0f, 0.0f, -1.0f), 400.0f); // slow and heavy
        else ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);       // a real hit
        run(w, br, 90);
        broken[k] = br.fracture(wall)->brokenCount();
        EXPECT_FLOAT_EQ(br.minHitSpeed(wall), o.minHitSpeed);
    }
    EXPECT_GT(broken[0], 0u);
    EXPECT_EQ(broken[1], 0u);
    EXPECT_GT(broken[2], 0u);
}

TEST(RigidBreakables, DebrisKnocksThingsOverAndBreaksAgain) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.4f; // a short reach, so groups of pieces are left to break again
    const auto wall = br.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    // A light crate right behind it.
    khy::RigidWorld::BodyDesc crate;
    crate.halfExtents = glm::vec3(0.15f);
    crate.mass = 2.0f;
    crate.position = glm::vec3(0.1f, 0.15f, -0.6f);
    const auto box = w.add(crate);
    run(w, br, 60);
    const glm::vec3 before = w.position(box);
    ball(w, glm::vec3(0.1f, 0.5f, 2.0f), glm::vec3(0.0f, 0.0f, -22.0f), 10.0f);
    run(w, br, 120);
    // Pieces of the wall (not the ball, which hits the wall first) moved the crate.
    EXPECT_GT(glm::length(w.position(box) - before), 0.05f);
    const size_t afterFirst = br.bodyCount(wall);
    const size_t brokenFirst = br.fracture(wall)->brokenCount();
    ASSERT_GT(afterFirst, 1u);
    // A group of pieces still holding together breaks again under a second
    // shot onto one of its joints. Which groups are left and how they lie
    // depends on the order the first hit's contacts are handled in (task 132c
    // sorts them), and a loose piece lying on a joint would take the ball: it
    // comes in from straight above or, if that is covered, at a slant from
    // whichever side is open.
    const khy::RigidFracture& wf = *br.fracture(wall);
    auto at = [&](uint32_t c) { return glm::vec3(br.chunkTransform(wall, c) * glm::vec4(wf.chunks[c].centre, 1.0f)); };
    bool aimed = false;
    glm::vec3 target(0.0f), from(0.0f);
    for (int up = 90; up >= 30 && !aimed; up -= 15)
        for (int round = 0; round < (up == 90 ? 1 : 8) && !aimed; ++round)
            for (const khy::RigidFracture::Bond& bd : wf.bonds) {
                const auto body = br.bodyOf(wall, bd.a);
                if (bd.broken() || body != br.bodyOf(wall, bd.b)) continue;
                const float e = glm::radians(float(up)), az = glm::radians(45.0f * float(round));
                const glm::vec3 dir(std::cos(e) * std::cos(az), std::sin(e), std::cos(e) * std::sin(az));
                const glm::vec3 joint = 0.5f * (at(bd.a) + at(bd.b));
                const khy::RigidWorld::RayHit hit = w.raycastWithDebris(joint + dir * 1.5f, -dir, 3.0f);
                if (!hit.hit || hit.body != body) continue;
                target = joint;
                from = dir;
                aimed = true;
                break;
            }
    ASSERT_TRUE(aimed) << "no joint left in the open";
    ball(w, target + from * 1.5f, -from * 25.0f, 10.0f);
    run(w, br, 90);
    EXPECT_GT(br.fracture(wall)->brokenCount(), brokenFirst);
    EXPECT_GT(br.bodyCount(wall), afterFirst);
}

TEST(RigidBreakables, TheSameShotBreaksTheSameWay) {
    auto once = [] {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidBreakables br(w);
        khy::RigidBreakables::Options o;
        o.strength = 60.0f;
        o.density = 2000.0f;
        const auto wall = br.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 9), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
        run(w, br, 40);
        ball(w, glm::vec3(-0.2f, 0.7f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
        run(w, br, 120);
        std::vector<float> out = { float(br.bodyCount(wall)), float(br.fracture(wall)->brokenCount()) };
        for (uint32_t c = 0; c < br.fracture(wall)->chunks.size(); ++c) {
            const glm::mat4 m = br.chunkTransform(wall, c);
            out.insert(out.end(), { m[3].x, m[3].y, m[3].z });
        }
        return out;
    };
    EXPECT_EQ(once(), once());
}

TEST(RigidBreakables, ABlastBreaksAndTheDebrisBudgetHolds) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 4;
    khy::RigidBreakables::Options o;
    o.strength = 50.0f;
    const auto wall = br.add(slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.2f, 2), glm::vec3(0.0f, 0.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 30);
    EXPECT_GT(br.blast(glm::vec3(0.0f, 0.5f, 0.0f), 500.0f, 2.0f), 0u);
    EXPECT_LE(br.debrisCount(), 4u);
    size_t present = 0;
    for (uint32_t c = 0; c < br.fracture(wall)->chunks.size(); ++c) present += br.chunkPresent(wall, c);
    EXPECT_LT(present, br.fracture(wall)->chunks.size()); // some single pieces were taken away
    br.remove(wall);
    EXPECT_FALSE(br.has(wall));
    EXPECT_EQ(br.debrisCount(), 0u);
}

// G450 (BUILD phone af7acf059, cap 250): the cap took the oldest single bodies at rest, and the oldest were a shed's roof
// sheets, single parts since it was built: the shed lost its roof to a house's rubble. Only pieces a break made count.
TEST(RigidBreakables, TheDebrisBudgetTakesOnlyWhatABreakMadeNeverAPartAsBuilt) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 4;
    khy::RigidBreakables::Options o;
    o.strength = 50.0f;
    // A "shed" of loose parts as built: every piece its own body from the start, far from the blast.
    khy::RigidFracture loose = slab(glm::vec3(1.0f, 0.4f, 0.2f), 0.05f, 0.2f, 3);
    loose.bonds.clear();
    loose.bondsOfChunk.assign(loose.chunks.size(), {});
    const size_t parts = loose.chunks.size();
    ASSERT_GT(parts, 4u);
    const auto shed = br.add(loose, glm::vec3(8.0f, 0.21f, 0.0f), glm::quat(1, 0, 0, 0), o);
    EXPECT_EQ(br.debrisCount(), 0u) << "parts as built are not debris";
    const auto wall = br.add(slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.2f, 2), glm::vec3(0.0f, 0.51f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 30);
    EXPECT_GT(br.blast(glm::vec3(0.0f, 0.5f, 0.0f), 500.0f, 2.0f), 0u);
    run(w, br, 60);
    EXPECT_LE(br.debrisCount(), 4u);
    for (uint32_t c = 0; c < parts; ++c) EXPECT_TRUE(br.chunkPresent(shed, c)) << "the shed keeps part " << c;
    size_t present = 0;
    for (uint32_t c = 0; c < br.fracture(wall)->chunks.size(); ++c) present += br.chunkPresent(wall, c);
    EXPECT_LT(present, br.fracture(wall)->chunks.size()) << "the wall's own pieces were trimmed";
    // Crumbs let go as their own object (Options::debris) count from the start.
    khy::RigidBreakables::Options crumbs = o;
    crumbs.debris = true;
    br.add(loose, glm::vec3(-8.0f, 0.21f, 0.0f), glm::quat(1, 0, 0, 0), crumbs);
    run(w, br, 2);
    EXPECT_LE(br.debrisCount(), 4u) << "the budget holds with them too";
    for (uint32_t c = 0; c < parts; ++c) EXPECT_TRUE(br.chunkPresent(shed, c)) << "and the shed still keeps part " << c;
}

TEST(ScriptBreakables, ABallRollsAsABallAndAStoneOneBreaksOnAHardLanding) {
    // G384: breakable.ball on Jolt, as on FEMFX: round (it rolls down a slope a box would slide or stop on), iron
    // unless told, and a stone one dropped hard comes apart.
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString("iron = breakable.ball{ pos = Vec(0, 0.3, 0), radius = 0.25, velocity = Vec(2, 0, 0) }", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("cube = breakable.box{ pos = Vec(0, 0.26, 3), size = Vec(0.5, 0.5, 0.5), material = 'iron', arm = 0, velocity = Vec(2, 0, 0) }", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("rock = breakable.ball{ pos = Vec(3, 6, 0), radius = 0.3, material = 'stone', velocity = Vec(0, -25, 0) }", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("assert(breakable.count() == 3)", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("local f = breakable.flying(0, true) for _, p in ipairs(f) do if p.breakable == iron then x0 = p.pos.x end if p.breakable == cube then c0 = p.pos.x end end", "level.lua")) << err();
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    ASSERT_TRUE(vm.runString("local f = breakable.flying(0, true) for _, p in ipairs(f) do if p.breakable == iron then x1 = p.pos.x end if p.breakable == cube then c1 = p.pos.x end end", "level.lua")) << err();
    EXPECT_TRUE(vm.runString("assert(x1 - x0 > 3 * (c1 - c0) and x1 - x0 > 0.2, 'ball ' .. (x1 - x0) .. ' m, box ' .. (c1 - c0) .. ' m')", "level.lua"))
        << err() << ": pushed the same on flat ground, the ball rolls on further than the box slides";
    EXPECT_FALSE(vm.runString("assert(breakable.broken(iron))", "level.lua")) << "iron stays whole";
    ASSERT_TRUE(vm.runString("assert(breakable.broken(rock))", "level.lua")) << err() << ": a stone ball landing at 25 m/s breaks";
}

TEST(ScriptBreakables, ABoxWithAModelIsDrawnAsItWhileWholeAndAsPiecesOnceBroken) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    EXPECT_FALSE(vm.runString("breakable.box{ model = 7 }", "level.lua")) << "no resolver, no model";
    auto vase = std::make_shared<khy::BreakableLook>();
    {
        // A closed pyramid (four triangles), red: its pieces are bits of the pyramid, red, not bits of the box.
        const glm::vec3 a(-0.2f, -0.35f, -0.2f), b(0.2f, -0.35f, -0.2f), c(0.0f, -0.35f, 0.2f), top(0.0f, 0.35f, 0.0f);
        const glm::vec3 tri[12] = { a, c, b, a, b, top, b, c, top, c, a, top };
        for (const glm::vec3& p : tri) {
            khy::Vertex x{};
            x.position = p;
            x.normal = { 0, 1, 0 };
            x.color = { 0.9f, 0.2f, 0.1f };
            vase->corners.push_back(x);
        }
    }
    vase->size = { 0.4f, 0.7f, 0.4f };
    sb.modelLook = [vase](long long id) { return id == 7 ? vase : nullptr; };
    ASSERT_TRUE(vm.runString("v = breakable.box{ pos = Vec(0, 0.35, 0), size = Vec(0.4, 0.7, 0.4), material = 'stone', arm = 0.2, model = 7 }", "level.lua")) << err();
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    sb.appendMeshes(v, idx, gv, gidx);
    ASSERT_EQ(idx.size(), 12u) << "the model's four triangles, not the box's faces";
    EXPECT_FLOAT_EQ(v.front().color.x, 0.9f);
    // The ball arrives once the vase is armed; it breaks, and the box's pieces are drawn in the model's place.
    ball(w, glm::vec3(0.0f, 0.4f, -8.0f), glm::vec3(0.0f, 0.0f, 25.0f), 20.0f);
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    ASSERT_TRUE(vm.runString("assert(breakable.broken(v))", "level.lua")) << err();
    v.clear();
    idx.clear();
    sb.appendMeshes(v, idx, gv, gidx);
    EXPECT_GT(idx.size(), 12u);
    for (const khy::Vertex& x : v) // the outside has the vase's colour, a broken inside a shade darker (x 0.78)
        EXPECT_TRUE(std::abs(x.color.x - 0.9f) < 0.01f || std::abs(x.color.x - 0.9f * 0.78f) < 0.01f) << "the pieces carry the vase's colour: " << x.color.x;
}

TEST(ScriptBreakables, LuaWallsBreakAndDrawTheirInsides) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(R"(
        wall = breakable.box{ pos = Vec(0, 0.6, 0), size = Vec(1.2, 1.2, 0.2), material = "stone", arm = 0.2, seed = 3 }
        pane = breakable.box{ pos = Vec(3, 0.02, 0), size = Vec(0.8, 0.04, 1), material = "glass", arm = 0.2 } -- lying flat: a 4 cm pane on edge topples (and breaks)
        assert(breakable.count() == 2 and not breakable.broken(wall) and breakable.pieces(wall) == 1)
    )", "level.lua")) << err();
    EXPECT_FALSE(vm.runString("breakable.box{ material = 'cheese' }", "level.lua"));
    EXPECT_NE(err().find("unknown material 'cheese'"), std::string::npos) << err();
    // Whole and unbroken: just the outside, stone opaque and glass see-through.
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    sb.appendMeshes(v, idx, gv, gidx);
    const size_t whole = idx.size();
    EXPECT_GT(whole, 0u);
    EXPECT_GT(gidx.size(), 0u);
    EXPECT_FLOAT_EQ(gv.front().uv.x, 0.4f);
    // A cannonball into the wall.
    ball(w, glm::vec3(0.0f, 0.7f, -8.0f), glm::vec3(0.0f, 0.0f, 25.0f), 20.0f); // arrives once the wall is armed
    std::vector<uint32_t> broke;
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        for (uint32_t id : sb.update(1.0f / 60.0f, w.takeContacts())) broke.push_back(id);
    }
    ASSERT_EQ(broke, std::vector<uint32_t>{ 1u }); // the wall, once; the pane was never touched
    ASSERT_TRUE(vm.runString("assert(breakable.broken(wall) and breakable.pieces(wall) >= 2 and not breakable.broken(pane))", "level.lua")) << err();
    // Broken open: crack faces show, so more triangles than before.
    v.clear(), idx.clear(), gv.clear(), gidx.clear();
    sb.appendMeshes(v, idx, gv, gidx);
    EXPECT_GT(idx.size(), whole);
    // A blast breaks the pane; unloading the script takes everything away.
    ASSERT_TRUE(vm.runString("assert(breakable.blast(Vec(3, 0.05, 0), 1, 400) > 0)", "level.lua")) << err();
    EXPECT_GT(sb.rigid().bodyCount(2), 1u);
    sb.release("level.lua");
    EXPECT_EQ(sb.count(), 0u);
    EXPECT_EQ(sb.rigid().bodyCount(1), 0u);
}

TEST(RigidBreakables, AStrikeCracksWhereItLandsAndPushesThatPiece) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.armAfterSeconds = 0.0f;
    const auto crate = br.add(slab(glm::vec3(0.8f), 0.08f, 0.25f, 9), glm::vec3(0.0f, 0.41f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 30);
    // A light tap: nothing breaks, the whole crate slides.
    EXPECT_EQ(br.strike(crate, glm::vec3(0.0f, 0.5f, -0.4f), glm::vec3(0.0f, 0.0f, 0.3f)), 0u);
    EXPECT_EQ(br.bodyCount(crate), 1u);
    EXPECT_GT(w.velocity(br.bodyOf(crate, 0)).z, 0.0f);
    run(w, br, 60);
    // A shot: bonds near the spot go, and the piece it hit flies the way it was pushed.
    const glm::vec3 spot = glm::vec3(br.chunkTransform(crate, 0) * glm::vec4(0.0f, 0.1f, -0.4f, 1.0f));
    EXPECT_GT(br.strike(crate, spot, glm::vec3(0.0f, 0.0f, 300.0f)), 0u);
    ASSERT_GT(br.bodyCount(crate), 1u);
    float fastest = 0.0f;
    for (uint32_t c = 0; c < br.fracture(crate)->chunks.size(); ++c) fastest = std::max(fastest, w.velocity(br.bodyOf(crate, c)).z);
    EXPECT_GT(fastest, 1.0f);
}

// G13: a network client's copy follows its host's broken bonds (NetModule
// through net::BreakableLink, docs/NETWORKING.md "Breakables").
TEST(RigidBreakables, AFollowerBreaksOnlyAlongItsHostsBonds) {
    khy::RigidWorld hw(single()), cw(single());
    ground(hw);
    ground(cw);
    khy::RigidBreakables host(hw), client(cw);
    khy::RigidBreakables::Options o;
    o.strength = 60.0f;
    o.density = 2000.0f;
    const glm::vec3 at(0.0f, 0.61f, 0.0f);
    const auto hwall = host.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 9), at, glm::quat(1, 0, 0, 0), o);
    const auto cwall = client.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 9), at, glm::quat(1, 0, 0, 0), o);
    EXPECT_NE(host.breakableSeed(hwall), 0u);
    EXPECT_EQ(host.breakableSeed(hwall), client.breakableSeed(cwall)); // same cut
    client.setBreakableFollower(cwall, true);
    EXPECT_TRUE(client.follower(cwall));
    run(hw, host, 40);
    run(cw, client, 40);
    // The same shot on both: the host's breaks, the follower's only gets pushed.
    ball(hw, glm::vec3(-0.2f, 0.7f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
    ball(cw, glm::vec3(-0.2f, 0.7f, 2.0f), glm::vec3(0.0f, 0.0f, -20.0f), 8.0f);
    run(hw, host, 30);
    run(cw, client, 30);
    ASSERT_GT(host.brokenBorderCount(hwall), 0u);
    ASSERT_GT(host.bodyCount(hwall), 1u);
    EXPECT_EQ(client.brokenBorderCount(cwall), 0u);
    EXPECT_EQ(client.bodyCount(cwall), 1u);
    EXPECT_EQ(client.blast(glm::vec3(0.0f, 0.6f, 0.0f), 5000.0f, 3.0f), 0u); // blasts don't break it either
    // The host's bonds: the same pieces hold together on both.
    const auto borders = host.brokenBorders(hwall);
    EXPECT_EQ(borders.size(), host.brokenBorderCount(hwall));
    EXPECT_EQ(client.applyBrokenBorders(cwall, borders), borders.size());
    EXPECT_EQ(client.applyBrokenBorders(cwall, borders), 0u); // already broken
    EXPECT_EQ(client.brokenBorders(cwall), borders);
    EXPECT_EQ(client.bodyCount(cwall), host.bodyCount(hwall));
    const size_t n = host.fracture(hwall)->chunks.size();
    for (uint32_t a = 0; a < n; ++a)
        for (uint32_t b = a + 1; b < n; ++b) {
            if (!host.chunkPresent(hwall, a) || !host.chunkPresent(hwall, b)) continue;
            EXPECT_EQ(host.bodyOf(hwall, a) == host.bodyOf(hwall, b), client.bodyOf(cwall, a) == client.bodyOf(cwall, b)) << a << " " << b;
        }
    // Pairs that aren't bonds are skipped; another cut has another seed.
    EXPECT_EQ(client.applyBrokenBorders(cwall, { { 0u, 100000u } }), 0u);
    const auto other = client.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 10), glm::vec3(4.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    EXPECT_NE(client.breakableSeed(other), client.breakableSeed(cwall));
    EXPECT_EQ(client.breakableSeed(999u), 0u);
    // No longer following (left the game): it breaks on its own again.
    client.setBreakableFollower(other, true);
    EXPECT_EQ(client.blast(glm::vec3(4.0f, 0.6f, 0.0f), 5000.0f, 1.0f), 0u);
    client.setBreakableFollower(other, false);
    EXPECT_GT(client.blast(glm::vec3(4.0f, 0.6f, 0.0f), 5000.0f, 1.0f), 0u);
}

TEST(ScriptBreakables, AnSvBoxIsDescribedAndAClientRebuildsTheSameCut) {
    khy::RigidWorld hw(single()), cw(single());
    ground(hw);
    ground(cw);
    khy::ScriptBreakables host(hw), client(cw);
    khy::ScriptVM vm;
    host.bind(vm);
    std::vector<uint8_t> desc;
    std::vector<uint16_t> gone;
    host.onMade = [&](uint32_t, const std::string& source, const std::vector<uint8_t>& d) -> uint16_t {
        if (source != "sv_level.lua") return 0;
        desc = d;
        return 0x8001;
    };
    host.onGone = [&](uint16_t id) { gone.push_back(id); };
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString("wall = breakable.box{ pos = Vec(0, 0.6, 0), size = Vec(1.2, 1.2, 0.2), material = 'glass', seed = 7, chunk = 0.3, yaw = 90 }",
                             "sv_level.lua"))
        << err();
    ASSERT_FALSE(desc.empty());
    EXPECT_EQ(host.idOfNet(0x8001), 1u);
    const auto d = khy::script_net::decodeRigidBox(desc);
    KHY_ASSERT_HAS_VALUE(d);
    EXPECT_EQ(d->look, 1); // glass
    EXPECT_EQ(d->seed, 7u);
    // Turned (KD's rooms.fit places turned furniture): the turn goes over the network and the body stands turned.
    EXPECT_NEAR(std::abs(glm::dot(d->rotation, glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)))), 1.0f, 1e-4f);
    const uint32_t copy = client.make(*d, "(host)");
    ASSERT_NE(copy, 0u);
    EXPECT_EQ(client.rigid().breakableSeed(copy), host.rigid().breakableSeed(1));
    EXPECT_EQ(client.rigid().fracture(copy)->chunks.size(), host.rigid().fracture(1)->chunks.size());
    khy::script_net::RigidBoxSpawn broken = *d;
    broken.rotation = glm::quat(3.0f, 0.0f, 0.0f, 0.0f);
    EXPECT_FALSE(khy::script_net::decodeRigidBox(khy::script_net::encode(broken)).has_value());
    // Damaged descriptions are refused, never built.
    std::vector<uint8_t> bad = desc;
    bad.resize(bad.size() / 2);
    EXPECT_FALSE(khy::script_net::decodeRigidBox(bad).has_value());
    EXPECT_FALSE(khy::script_net::decodeRigidBox({}).has_value());
    khy::script_net::RigidBoxSpawn huge = *d;
    huge.size = glm::vec3(500.0f);
    EXPECT_FALSE(khy::script_net::decodeRigidBox(khy::script_net::encode(huge)).has_value());
    // Reloading the script takes it away everywhere.
    host.release("sv_level.lua");
    EXPECT_EQ(gone, std::vector<uint16_t>{ 0x8001 });
}

// Every set of breakables lists itself for the editor's "Soft and breakable"
// group while it lives (task 158-4: the destruction demo's walls were missing).
TEST(ScriptBreakables, ASetListsItselfForTheEditorWhileItLives) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "the editor lists are compiled out of this build";
    khy::RigidWorld w(single());
    // By address only: the set it names is gone at the end.
    auto listed = [](std::uintptr_t set) {
        for (const khy::editor::watch::Breakables& b : khy::editor::watch::breakables())
            if (reinterpret_cast<std::uintptr_t>(b.set) == set) return true;
        return false;
    };
    std::uintptr_t gone = 0;
    {
        khy::ScriptBreakables sb(w);
        gone = reinterpret_cast<std::uintptr_t>(&sb);
        EXPECT_TRUE(listed(gone));
        khy::editor::watch::setOwner(&sb, "Walls");
        for (const khy::editor::watch::Breakables& b : khy::editor::watch::breakables()) {
            if (b.set == &sb) {
                EXPECT_EQ(b.owner, "Walls");
            }
        }
    }
    EXPECT_FALSE(listed(gone));
}

// Kees 2026-11-24: broken pieces of a wall "you can't step over them or on them", and a tool or a
// pick-up didn't see them. Rubble passes characters only while it falls; once it lies still, a piece
// bigger than gravel is solid: a character stands on it and a ray finds it.
TEST(RigidBreakables, RubbleAtRestIsSolidToCharactersAndRays) {
    for (const bool solid : { true, false }) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidBreakables br(w);
        khy::RigidBreakables::Options o;
        o.density = 2000.0f;
        o.strength = 60.0f;
        o.radius = 0.6f;
        if (!solid) o.solidAfter = -1.0f; // as before: singles stay rubble
        khy::RigidFracture f = slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5);
        const size_t pieces = f.chunks.size();
        const auto wall = br.add(std::move(f), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
        run(w, br, 60);
        ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -24.0f), 10.0f);
        run(w, br, 10);
        EXPECT_GT(br.debrisCount(), 0u) << "falling pieces are rubble";
        run(w, br, 300);
        // The highest single piece lying on the ground, away from the wall's foot.
        khy::RigidWorld::BodyId best = khy::RigidWorld::kNoBody;
        glm::vec3 top(0.0f);
        for (uint32_t c = 0; c < pieces; ++c) {
            const auto b = br.bodyOf(wall, c);
            if (b == khy::RigidWorld::kNoBody || w.velocity(b).y < -0.05f) continue;
            const glm::vec3 at = glm::vec3(br.chunkTransform(wall, c) * glm::vec4(br.fracture(wall)->chunks[c].centre, 1.0f));
            if (std::abs(at.z) < 0.25f) continue; // still at the wall
            const khy::RigidWorld::RayHit h = w.raycastWithDebris(glm::vec3(at.x, 3.0f, at.z), glm::vec3(0, -1, 0), 4.0f);
            if (h.hit && h.body == b && h.point.y > top.y && h.point.y < 0.4f) {
                best = b;
                top = h.point;
            }
        }
        ASSERT_NE(best, khy::RigidWorld::kNoBody) << "no piece lying out in the open";
        ASSERT_GT(top.y, 0.04f) << "the piece is too flat to test standing on";
        const khy::RigidWorld::RayHit seen = w.raycast(top + glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), 2.0f);
        // A character lowered onto it: it stands on the piece, or sinks through to the ground.
        khy::RigidWorld::CharacterDesc cd;
        cd.radius = 0.05f; // narrow, so it lands on this piece and not its neighbours
        cd.height = 1.0f;
        cd.stepUp = 0.0f;
        cd.position = top + glm::vec3(0, 0.3f, 0);
        const auto ch = w.addCharacter(cd);
        run(w, br, 90);
        const float feet = w.characterPosition(ch).y;
        std::printf("[ rubble ] solid %d: %zu made solid, piece top %.3f m, ray sees it %d, feet at %.3f m\n", int(solid), br.solidifiedPieces(), double(top.y),
                    int(seen.hit && seen.body == best), double(feet));
        if (solid) {
            EXPECT_GT(br.solidifiedPieces(), 0u);
            EXPECT_FALSE(w.isDebris(best));
            EXPECT_TRUE(seen.hit && seen.body == best) << "a ray (a pick-up, a tool) sees the piece";
            EXPECT_GT(feet, top.y - 0.03f) << "the character stands on the piece";
        } else {
            EXPECT_TRUE(w.isDebris(best));
            EXPECT_LT(feet, top.y - 0.03f) << "before: the character went through the piece";
        }
    }
}

// Kees 2026-11-28 (KD, the local assistant): rubble launched the player. A piece that fell through a
// character (rubble passes through characters) and settled inside them turned solid there, and the
// controller pushed the player out of it at once. It now waits until the character has stepped out.
TEST(RigidBreakables, RubbleWaitsForTheCharacterInsideItBeforeTurningSolid) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.6f;
    khy::RigidFracture f = slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5);
    const size_t pieces = f.chunks.size();
    const auto wall = br.add(std::move(f), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 60);
    ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -24.0f), 10.0f);
    run(w, br, 10);
    // Pieces still falling (rubble passes through characters), big enough to turn solid.
    std::vector<khy::RigidWorld::BodyId> falling;
    for (uint32_t c = 0; c < pieces; ++c) {
        const auto body = br.bodyOf(wall, c);
        if (body == khy::RigidWorld::kNoBody || !w.isDebris(body)) continue;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& v : br.fracture(wall)->chunks[c].hull) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
        }
        if (std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) >= o.solidMinSize) falling.push_back(body);
    }
    ASSERT_FALSE(falling.empty()) << "no falling piece";
    // The moment one lands, a character is standing where it lies.
    khy::RigidWorld::BodyId piece = khy::RigidWorld::kNoBody;
    for (int i = 0; i < 300 && piece == khy::RigidWorld::kNoBody; ++i) {
        run(w, br, 1);
        for (const auto body : falling)
            if (w.isDebris(body) && glm::length(w.velocity(body)) < 0.3f && w.position(body).y < 0.5f) piece = body;
    }
    ASSERT_NE(piece, khy::RigidWorld::kNoBody) << "no piece landed";
    const glm::vec3 at = w.position(piece);
    khy::RigidWorld::CharacterDesc cd;
    cd.radius = 0.3f;
    cd.height = 1.8f;
    cd.position = glm::vec3(at.x, 0.0f, at.z);
    const auto ch = w.addCharacter(cd);
    // Lain still long enough, but someone stands in it: still rubble, and nobody is thrown.
    float fastest = 0.0f;
    for (int i = 0; i < 90; ++i) {
        run(w, br, 1);
        const glm::vec3 v = w.characterVelocity(ch);
        fastest = std::max({ fastest, glm::length(glm::vec2(v.x, v.z)), v.y }); // thrown sideways or up (falling is fine)
    }
    std::printf("[ rubble ] piece under the character: debris %d, fastest character speed %.2f m/s\n", int(w.isDebris(piece)), double(fastest));
    EXPECT_TRUE(w.isDebris(piece)) << "it waits while a character is in it";
    EXPECT_LT(fastest, 1.0f) << "the character is not thrown";
    // Stepped away: it turns solid.
    w.teleportCharacter(ch, glm::vec3(at.x + 3.0f, 0.0f, at.z + 3.0f));
    run(w, br, 60);
    EXPECT_FALSE(w.isDebris(piece)) << "solid once the character has left";
}

// Kees 2026-11-24 (Chaos Buddies): a C4 on a wall broke it, but "the pieces break and they just stay
// static in place". A wall as the game builds it (breakable.structure, steel footings and columns, a
// brick panel between them, a steel beam on top, only the footings held), the game's C4 on its face
// (items.json: radius 2.4 m, impulse 3e6, push 9 m/s): what breaks off must fly out, away from the charge.
namespace {
// A wall as Chaos Buddies builds it (scripts/arena.lua): steel footings (held) and columns 4 m apart, a
// brick panel between them in 0.45 m pieces, a steel beam on top.
const char* kCbWall = R"(
        local parts = {}
        for _, x in ipairs({ -2, 2 }) do
          parts[#parts + 1] = { pos = Vec(x, 0.15, 0), size = Vec(0.3, 0.3, 0.3), material = "steel", chunk = 0, anchor = true }
          parts[#parts + 1] = { pos = Vec(x, 0.3 + 1.35, 0), size = Vec(0.3, 2.7, 0.3), material = "steel", chunk = 0.9 }
        end
        parts[#parts + 1] = { pos = Vec(0, 1.5, 0), size = Vec(3.7, 3.0, 0.3), material = "brick", chunk = 0.45 }
        parts[#parts + 1] = { pos = Vec(0, 3.125, 0), size = Vec(4.3, 0.25, 0.3), material = "steel", chunk = 2.0 }
        wall = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false }
)";
// A long CB wall: a brick panel 8.6 m long between two steel posts, a beam on top.
const char* kWideWall = R"(
        local parts = {}
        for _, x in ipairs({ -4.5, 4.5 }) do
          parts[#parts + 1] = { pos = Vec(x, 0.15, 0), size = Vec(0.3, 0.3, 0.3), material = "steel", chunk = 0, anchor = true }
          parts[#parts + 1] = { pos = Vec(x, 0.3 + 1.35, 0), size = Vec(0.3, 2.7, 0.3), material = "steel", chunk = 0.9 }
        end
        parts[#parts + 1] = { pos = Vec(0, 1.5, 0), size = Vec(8.7, 3.0, 0.3), material = "brick", chunk = 0.45 }
        parts[#parts + 1] = { pos = Vec(0, 3.125, 0), size = Vec(9.3, 0.25, 0.3), material = "steel", chunk = 2.0 }
        wall = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false }
)";
} // namespace

TEST(ScriptBreakables, AChargeOnAWallBlowsItsPiecesOut) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    sb.rigid().chargeCut = 0.0f; // follows the wall's own pieces by index: no cutting (AChargeCutsItsCoreToRubbleBeforeItThrowsIt has that)
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(kCbWall, "level.lua")) << err();
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    };
    step(90); // armed (1 s) and settled
    const uint32_t id = 1;
    const khy::RigidFracture* f = sb.rigid().fracture(id);
    ASSERT_NE(f, nullptr);
    std::vector<glm::vec3> before;
    before.reserve(f->chunks.size());
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        before.push_back(glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
    const glm::vec3 charge(0.0f, 1.3f, -0.2f); // stuck on the face, the side at -z
    // Someone standing 1.6 m behind it (inside the base): a flying piece knocks them (RigidBreakables::DebrisHit).
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.3f, 0.0f, 1.6f);
    const auto person = w.addCharacter(cd);
    (void)sb.rigid().takeDebrisHits();
    std::vector<khy::RigidBreakables::DebrisHit> hits;
    ASSERT_TRUE(vm.runString("assert(breakable.blast(Vec(0, 1.3, -0.2), 2.4, 3000000, 9) > 0)", "level.lua")) << err();
    auto stepHits = [&](int n) {
        for (int i = 0; i < n; ++i) {
            step(1);
            for (const auto& h : sb.rigid().takeDebrisHits()) hits.push_back(h);
        }
    };
    stepHits(6);
    // 0.1 s on: how fast the panel's pieces near the charge go, and which way.
    int near = 0, flying = 0, outward = 0;
    float fastest = 0.0f;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (glm::length(before[c] - charge) > 1.2f) continue;
        ++near;
        const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
        if (b == khy::RigidWorld::kNoBody) continue;
        const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const glm::vec3 v = w.pointVelocity(b, at);
        fastest = std::max(fastest, glm::length(v));
        if (glm::length(v) > 2.0f) ++flying;
        if (glm::dot(v, before[c] - charge) > 0.0f && glm::length(v) > 1.0f) ++outward;
    }
    stepHits(54);
    // 1 s on: how far they went.
    int moved = 0;
    float furthest = 0.0f;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (glm::length(before[c] - charge) > 1.2f) continue;
        if (sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody) { ++moved; continue; } // gone (dust or the budget)
        const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::length(at - before[c]);
        furthest = std::max(furthest, d);
        if (d > 0.5f) ++moved;
    }
    std::printf("[ c4 wall ] %d pieces within 1.2 m of the charge: %d faster than 2 m/s at 0.1 s (fastest %.1f), %d outward; "
                "%d moved over 0.5 m by 1 s (furthest %.1f m)\n", near, flying, double(fastest), outward, moved, double(furthest));
    float hardest = 0.0f;
    for (const auto& h : hits) hardest = std::max(hardest, h.energy);
    std::printf("[ c4 wall ] %zu pieces hit the person 1.6 m behind the wall (hardest %.0f J)\n", hits.size(), double(hardest));
    ASSERT_GT(near, 4);
    EXPECT_FALSE(hits.empty()) << "pieces flying at someone hit them";
    for (const auto& h : hits) EXPECT_EQ(h.character, person);
    EXPECT_GT(flying, near / 2) << "the pieces by the charge fly";
    EXPECT_GT(outward, near / 2) << "away from the charge";
    EXPECT_GT(moved, near / 2) << "and are not left where they were";
}

// PC batch 34 (2026-11-25, CB): the C4 on a wall was "more of a puncture than a burst": at most 5 pieces flew, the
// rest of its reach cracked and stayed. A charge against the object clears and throws its core (chargeCore x radius)
// at the full push: every piece within 1.4 m of it flies, far more than with only its impulse breaking bonds. And
// "C4 should throw pieces everywhere" (Kees, b34): out both faces (chargeBack) and lifted (chargeLift), metres out.
TEST(ScriptBreakables, AChargeOnAWallBurstsItsWholeCore) {
    std::pair<int, int> far{ 0, 0 }; // pieces landed over 1.5 m out on the charge's side, the far side
    float furthest = 0.0f;
    auto flyingNear = [&](float chargeCore) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().chargeCut = 0.0f; // follows the wall's own pieces by index: no cutting (AChargeCutsItsCoreToRubbleBeforeItThrowsIt has that)
        khy::ScriptVM vm;
        sb.bind(vm);
        EXPECT_TRUE(vm.runString(kCbWall, "level.lua"));
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        sb.rigid().chargeCore = chargeCore;
        const uint32_t id = 1;
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        std::vector<glm::vec3> before;
        before.reserve(f->chunks.size());
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            before.push_back(glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
        const glm::vec3 charge(0.0f, 1.3f, -0.2f);
        EXPECT_TRUE(vm.runString("breakable.blast(Vec(0, 1.3, -0.2), 2.4, 3000000, 9)", "level.lua"));
        step(6);
        std::pair<int, int> r{ 0, 0 }; // near, flying
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (glm::length(before[c] - charge) > 1.4f) continue;
            ++r.first;
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody) continue;
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            r.second += glm::length(w.pointVelocity(b, at)) > 3.0f;
        }
        // 1.5 s on: where the pieces from round the charge landed, each side of the wall (the charge's side is -z).
        step(84);
        far = { 0, 0 };
        furthest = 0.0f;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (glm::length(before[c] - charge) > 1.4f || sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody) continue;
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (at.z < -1.5f) ++far.first;
            if (at.z > 1.5f) ++far.second;
            furthest = std::max(furthest, glm::length(glm::vec2(at.x, at.z)));
        }
        return r;
    };
    std::pair<int, int> far0;
    float furthest0 = 0.0f;
    const auto [near0, puncture] = flyingNear(0.0f);
    far0 = far;
    furthest0 = furthest;
    const auto [near, burst] = flyingNear(0.6f);
    std::printf("[ c4 core ] within 1.4 m: %d of %d faster than 3 m/s with the core, %d of %d without\n", burst, near, puncture, near0);
    std::printf("[ c4 core ] landed over 1.5 m out: %d on the charge's side, %d the far side, furthest %.1f m (without the core: %d, %d, %.1f m)\n",
                far.first, far.second, double(furthest), far0.first, far0.second, double(furthest0));
    ASSERT_GT(near, 6);
    EXPECT_GE(burst, near * 8 / 10) << "the whole core flies";
    EXPECT_GT(burst, puncture) << "more than the impulse alone throws";
    EXPECT_GE(far.first, 3) << "pieces everywhere: back out of the charge's own face too";
    EXPECT_GE(far.second, 5) << "and through the wall";
    EXPECT_GE(furthest, 5.0f) << "far out";
}

// Kees (TASKS.md, destruction feel): C4 is an explosion that throws pieces everywhere. Cloud CB film 2026-11-26
// (b57, PROOF=c4throw): the C4 on a brick panel (pieces 0.45 m) threw about ten big slabs. A charge against an
// object now cuts its core to about chargeCut first (as a sledge's crack is cut), so it throws a spray of rubble.
TEST(ScriptBreakables, AChargeCutsItsCoreToRubbleBeforeItThrowsIt) {
    struct Out { int thrown = 0; float biggest = 0.0f, furthest = 0.0f; double stands = 0.0; };
    auto run = [](float cut) {
        Out r;
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        khy::ScriptVM vm;
        sb.bind(vm);
        EXPECT_TRUE(vm.runString(kCbWall, "level.lua"));
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        sb.rigid().chargeCut = cut;
        const uint32_t id = 1;
        EXPECT_TRUE(vm.runString("breakable.blast(Vec(0, 1.3, -0.2), 2.4, 3000000, 9)", "level.lua")); // CB's C4
        step(90);
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        double all = 0.0, held = 0.0;
        std::vector<khy::RigidWorld::BodyId> seen;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody) continue;
            all += double(f->chunks[c].volume);
            if (sb.rigid().chunkHeld(id, c)) {
                held += double(f->chunks[c].volume);
                continue;
            }
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (std::abs(at.z) < 0.6f) continue; // fell where it was
            r.furthest = std::max(r.furthest, glm::length(glm::vec2(at.x, at.z)));
            if (std::find(seen.begin(), seen.end(), b) != seen.end()) continue;
            seen.push_back(b);
            ++r.thrown;
            float v = 0.0f;
            for (uint32_t d = 0; d < f->chunks.size(); ++d)
                if (sb.rigid().bodyOf(id, d) == b) v += f->chunks[d].volume;
            r.biggest = std::max(r.biggest, std::cbrt(v));
        }
        r.stands = held / std::max(all, 1e-9);
        return r;
    };
    const Out slabs = run(0.0f), rubble = run(0.15f);
    std::printf("[ c4 rubble ] without the cut: %d pieces thrown over 0.6 m, biggest %.2f m, furthest %.1f m, %.0f%% stands; "
                "cut to 0.15 m: %d, biggest %.2f m, furthest %.1f m, %.0f%% stands\n",
                slabs.thrown, double(slabs.biggest), double(slabs.furthest), slabs.stands * 100.0, rubble.thrown, double(rubble.biggest),
                double(rubble.furthest), rubble.stands * 100.0);
    EXPECT_GE(rubble.thrown, 2 * slabs.thrown) << "a spray of rubble, not a few slabs";
    EXPECT_GE(rubble.furthest, 5.0f) << "everywhere: far out";
    EXPECT_GT(rubble.stands, slabs.stands - 0.1) << "the hole stays about as big";
}

// Coordinator 2026-11-25 (CB b36 film): a C4 stuck on a wall left a hole centred well above the charge, up to the top of the wall.
// Cause: every bond within the charge's whole radius (2.4 m) broke, so a 3 m wall was freed from the ground to the
// beam; freed pieces below lay where they were, those above fell. Now a charge against the wall breaks bonds within
// chargeRim x its radius, and the ground lets go of the foot pieces in the core (CB's walls stand on the ground). The
// hole is round the charge: what left the wall is centred within 0.25 m of a ball round the charge cut by the ground.
// (Before: 1.54 m for a charge at 0.9 m, top 2.77 m; after: 1.13 m, top 2.18 m.)
TEST(ScriptBreakables, AChargeHoleIsCentredOnTheCharge) {
    for (const float height : { 0.5f, 0.9f, 1.3f }) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().chargeCut = 0.0f; // follows the wall's own pieces by index: no cutting (AChargeCutsItsCoreToRubbleBeforeItThrowsIt has that)
        khy::ScriptVM vm;
        sb.bind(vm);
        // Standing on the ground (CB's walls): the bottom row is held by the ground (anchor).
        std::string level = kWideWall;
        level.replace(level.find("ground = false"), 14, "ground = true");
        ASSERT_TRUE(vm.runString(level.c_str(), "level.lua"));
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        const uint32_t id = 1;
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        const size_t n0 = f->chunks.size();
        const glm::vec3 charge(0.0f, height, -0.2f);
        sb.rigid().blast({ { charge, 3e6f, 2.4f, 9.0f } });
        step(180);
        // Every piece of the brick panel (the posts and the beam are steel, chunk 0.9 / 2.0) that left its place.
        double vol = 0.0, y = 0.0, top = -1.0;
        double band[10] = {}, all[10] = {};
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidFracture::Chunk& ch = f->chunks[c];
            if (std::abs(ch.centre.x) > 4.3f || ch.centre.y > 3.0f || sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody) continue;
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(ch.centre, 1.0f));
            all[std::clamp(int(ch.centre.y / 0.3f), 0, 9)] += double(ch.volume);
            if (glm::length(at - ch.centre) < 0.25f) continue;
            band[std::clamp(int(ch.centre.y / 0.3f), 0, 9)] += double(ch.volume);
            vol += double(ch.volume);
            y += double(ch.centre.y) * double(ch.volume);
            top = std::max(top, double(ch.centre.y));
        }
        ASSERT_GT(vol, 0.0);
        y /= vol;
        for (int k = 0; k < 10; ++k) std::printf("  %.1f-%.1f m: %3.0f%% gone\n", k * 0.3, k * 0.3 + 0.3, all[k] > 0 ? 100.0 * band[k] / all[k] : 0.0);
        std::printf("[ c4 hole ] charge at %.1f m: the hole is centred at %.2f m, its top %.2f m, %.2f m^3 gone (%zu pieces at the start)\n",
                    double(height), y, top, vol, n0);
        // A ball of the charge's rim round it, cut off by the ground: its centre of volume.
        const double r = double(std::max(sb.rigid().chargeCore, sb.rigid().chargeRim)) * 2.4;
        double bv = 0.0, by = 0.0;
        const double lowest = std::max(-r, -double(height));
        for (int slice = 0; lowest + slice * 0.001 < r; ++slice) {
            const double q = lowest + slice * 0.001;
            const double a = r * r - q * q;
            bv += a;
            by += a * (double(height) + q);
        }
        std::printf("[ c4 hole ]   a ball round the charge cut off by the ground is centred at %.2f m\n", by / bv);
        EXPECT_NEAR(y, by / bv, 0.25) << "the hole is round the charge, not above it";
        EXPECT_LT(top, double(height) + r + 0.35) << "the wall above the hole stays (charge at " << height << " m)";
    }
}

// Coordinator 2026-11-25 (b34): a C4 thrown at a wall can land on the ground by it, and then it only cracked the wall.
// Within its reach (chargeReach 0.65 x radius: 1.56 m for the C4) it still bursts the wall, round the wall's
// nearest piece, a smaller core the further off. {reach = 0} in Lua turns that off for one blast.
TEST(ScriptBreakables, AChargeOnTheGroundByAWallStillBurstsIt) {
    auto thrown = [](const char* opts) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        khy::ScriptVM vm;
        sb.bind(vm);
        EXPECT_TRUE(vm.runString(kCbWall, "level.lua"));
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        const uint32_t id = 1;
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        std::vector<glm::vec3> before;
        before.reserve(f->chunks.size());
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            before.push_back(glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
        // On the ground 1.3 m in front of the wall's face side (-z), as a C4 that missed the wall lands.
        std::string lua = std::string("breakable.blast(Vec(0, 0.1, -1.3), 2.4, 3000000, 9") + (opts ? std::string(", ") + opts : "") + ")";
        EXPECT_TRUE(vm.runString(lua, "level.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);
        step(90);
        int moved = 0;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody) { ++moved; continue; }
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (glm::length(at - before[c]) > 1.0f) ++moved;
        }
        return moved;
    };
    const int burst = thrown(nullptr), crack = thrown("{ reach = 0 }"), near = thrown("{ reach = 3 }");
    std::printf("[ c4 ground ] pieces moved over 1 m: %d within its reach, %d with reach 0, %d with reach 3 m\n", burst, crack, near);
    EXPECT_GE(burst, 4) << "a charge on the ground 1.3 m off the wall still throws its pieces";
    EXPECT_GT(burst, crack + 2) << "more than without the reach";
}

// PC batch 30 (2026-11-24, CB): a blast inside a wall panel (zz_rubble.lua: at the panel's middle,
// radius 1.6 m, 4e6, push 8) left the cracked pieces standing, and the player walked half into them:
// pieces that came loose in place were on the debris layer, and pressed together in the frame they
// jittered and never came to rest to become solid. Now: thrown out of both faces, and whatever stays
// is solid.
TEST(ScriptBreakables, ACrackedWallIsSolidAndABlastInsideItThrowsItsPiecesOut) {
    for (const float push : { 8.0f, 0.0f }) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().chargeCut = 0.0f; // follows the wall's own pieces by index: no cutting (AChargeCutsItsCoreToRubbleBeforeItThrowsIt has that)
        khy::ScriptVM vm;
        sb.bind(vm);
        auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
        ASSERT_TRUE(vm.runString(kCbWall, "level.lua")) << err();
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        const uint32_t id = 1;
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        ASSERT_NE(f, nullptr);
        const glm::vec3 charge(0.0f, 1.5f, 0.0f);
        std::vector<glm::vec3> before;
        before.reserve(f->chunks.size());
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            before.push_back(glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
        char lua[160];
        std::snprintf(lua, sizeof(lua), "assert(breakable.blast(Vec(0, 1.5, 0), 1.6, 4000000, %g) > 0)", double(push));
        ASSERT_TRUE(vm.runString(lua, "level.lua")) << err();
        step(240); // landed (the far ones, lifted by chargeLift, after about 2.2 s), and lain long enough to be solid (solidAfter)
        int near = 0, out = 0, walkThrough = 0, bothSides[2] = { 0, 0 };
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody) continue;
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (std::abs(before[c].x) > 1.0f || std::abs(before[c].y - charge.y) > 1.0f) continue;
            ++near;
            if (std::abs(at.z) > 0.5f) {
                ++out;
                ++bothSides[at.z > 0.0f ? 1 : 0];
            }
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& v : f->chunks[c].hull) {
                lo = glm::min(lo, v);
                hi = glm::max(hi, v);
            }
            const bool gravel = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) < 0.06f; // stays walk-through (solidMinSize)
            if (!gravel && w.isDebris(b) && glm::length(w.velocity(b)) < 1.0f) ++walkThrough;
        }
        // A character walks into the wall where it was blasted.
        khy::RigidWorld::CharacterDesc cd;
        cd.position = glm::vec3(0.0f, 0.0f, -1.5f);
        const auto ch = w.addCharacter(cd);
        for (int i = 0; i < 240; ++i) {
            khy::RigidWorld::CharacterInput in;
            in.move = glm::vec3(0.0f, 0.0f, 1.4f);
            w.setCharacterInput(ch, in);
            step(1);
        }
        const float reached = w.characterPosition(ch).z;
        std::printf("[ cracked wall ] push %.0f: %d pieces within 1 m of the blast, %d thrown out over 0.5 m (%d one face, %d the other), "
                    "%d slow ones walk-through, a walker stopped at z %.2f\n", double(push), near, out, bothSides[0], bothSides[1], walkThrough, double(reached));
        EXPECT_EQ(walkThrough, 0) << "a piece lying or standing still is solid";
        if (push > 0.0f) {
            EXPECT_GT(out, near / 2) << "thrown out of the wall";
            EXPECT_GT(bothSides[0], 0);
            EXPECT_GT(bothSides[1], 0) << "a blast inside throws out of both faces";
        } else {
            EXPECT_LT(reached, -0.15f - 0.3f + 0.05f) << "cracked in place, the wall stops the walker (its face at z -0.15, the body 0.3 m round)";
        }
    }
}

// Kees 2026-11-24: "a couple of hits with a sledgehammer, then the last hit you'll see the pieces
// blow out". Chaos Buddies' sledgehammer (scripts/items.lua hammerHit, items.json): hits 1 to 4 on the
// same spot only crack the wall (1.5e5, radius 0.3 m growing 8 cm a hit, no push), the 5th bursts it
// (5e5, radius 0.7, push 7 m/s along the swing, +z; its core, RigidBreakables::burstCore, goes out whole).
TEST(ScriptBreakables, HammerHitsCrackThenBurstAlongTheSwing) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    // Measured on the breakable's own friction (PC b40: 5 of 7 out the far side). G542's brick rubble grips and stops
    // tumbling, so pieces bursting out stop nearer the wall (gate 0fd09d89e: 4 of 7); the feel is tested on its own
    // (MaterialLibrary.RubbleMovesAsItsMaterialSays), the burst here.
    sb.rigid().rubbleFeel = 0;
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(kCbWall, "level.lua")) << err();
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    };
    step(90);
    const uint32_t id = 1;
    const khy::RigidFracture* f = sb.rigid().fracture(id);
    ASSERT_NE(f, nullptr);
    int flyingEarly = 0, freed = 0, alongSwing = 0;
    size_t cracked = 0;
    std::vector<glm::vec3> start;
    start.reserve(f->chunks.size());
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        start.push_back(glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
    const glm::vec3 hitAt(0.2f, 1.3f, -0.16f);
    for (int hit = 1; hit <= 5; ++hit) {
        char lua[200];
        if (hit < 5)
            std::snprintf(lua, sizeof(lua), "breakable.blast(Vec(0.2, 1.3, -0.16), %g, 150000, 0)", 0.3 + 0.08 * hit);
        else
            std::snprintf(lua, sizeof(lua), "breakable.blast(Vec(0.2, 1.3, -0.16), 1.2, 500000, 7, Vec(0, 0, 1))");
        ASSERT_TRUE(vm.runString(lua, "level.lua")) << err();
        step(12);
        int flying = 0, along = 0;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody || sb.rigid().chunkHeld(id, c)) continue;
            const glm::vec3 v = w.velocity(b);
            if (glm::length(v) < 1.0f) continue;
            ++flying;
            if (v.z > 0.5f * glm::length(v)) ++along;
        }
        std::printf("[ hammer ] hit %d: %zu bonds broken in all, %d pieces flying, %d along the swing\n", hit, f->brokenCount(), flying, along);
        if (hit < 5) {
            flyingEarly += flying;
            if (hit == 4) cracked = f->brokenCount();
        } else {
            freed = flying;
            alongSwing = along;
        }
        step(48);
    }
    step(120); // landed
    // The hole: the pieces that were round the hit (within 0.6 m) are out of the wall, on the far side.
    int round = 0, farSide = 0, nearSide = 0;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (glm::length(start[c] - hitAt) > 0.9f) continue;
        ++round;
        const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        if (at.z > 0.6f) ++farSide;
        if (at.z < -0.3f) ++nearSide;
    }
    std::printf("[ hammer ] after 2 s: of %d pieces within 0.9 m of the hit, %d out the far side (the swing's way), %d fell back on the hammer's side\n",
                round, farSide, nearSide);
    EXPECT_GT(cracked, 0u) << "the first hits crack it";
    EXPECT_LE(flyingEarly, 1) << "and throw nothing";
    EXPECT_GE(freed, 6) << "the last hit bursts it";
    // PC b40: 5 of 7 (the cloud: 7 of 7); a rim piece may stay or lie in the hole's foot.
    EXPECT_GE(farSide, (2 * round + 2) / 3) << "a hole: what was round the hit is out the far side";
    EXPECT_EQ(nearSide, 0) << "nothing falls back on the hammer's side";
    EXPECT_GT(alongSwing, freed / 2) << "along the swing";
}

// Kees 2026-11-25: "Is it not possible to actually fracture? Instead of a cracking sticker? So hitting a spot
// causes a crack and repeatedly hitting the same spot causes it to crack more ... if the crack reaches the other
// side then if you hit it again the lose parts will fly out". breakable.hit: each hit cuts the brick round it
// into real pieces and opens the crack (pieces pushed in and tipped: their broken faces show); the crack grows
// wider and deeper on the same spot, nothing leaves the wall until it is through, then the next hit throws
// the pieces along the swing.
TEST(ScriptBreakables, HammerHitsFractureTheSpotDeeperUntilItBreaksOut) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(kCbWall, "level.lua")) << err();
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    };
    step(90);
    const uint32_t id = 1;
    const khy::RigidFracture* f = sb.rigid().fracture(id);
    ASSERT_NE(f, nullptr);
    const size_t piecesBefore = f->chunks.size();
    int lastCracked = 0;
    float lastDepth = 0.0f, lastOpen = 0.0f;
    int loose = 0, flew = 0, alongSwing = 0;
    bool throughAt4 = false;
    for (int hit = 1; hit <= 5; ++hit) {
        // Kees's sledgehammer: the swing's way into the wall's face (+z), slightly off the same spot each time
        // (the same as breakable.hit(pos, dir, 500000) from Lua).
        const khy::RigidBreakables::CrackHit h =
            sb.rigid().crackHit(glm::vec3(0.2f + 0.03f * float(hit % 2), 1.3f, -0.15f), glm::vec3(0.0f, -0.1f, 1.0f), 500000.0f);
        ASSERT_EQ(h.object, id) << "hit " << hit << " found the wall";
        const bool through = h.through;
        const int hits = h.hits, cracked = int(h.cracked), cut = int(h.cut);
        const float depth = h.depth;
        flew = int(h.flew);
        step(20);
        // How far the cracked pieces are moved in (the split's width), and what came loose.
        float open = 0.0f;
        int looseNow = 0, along = 0;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody) continue;
            if (sb.rigid().chunkCracked(id, c)) {
                const glm::vec3 drawn = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
                const glm::vec3 body = glm::vec3(w.transform(b) * glm::vec4(f->chunks[c].centre, 1.0f));
                open = std::max(open, glm::length(drawn - body));
            }
            if (!sb.rigid().chunkHeld(id, c)) {
                ++looseNow;
                const glm::vec3 v = w.velocity(b);
                if (glm::length(v) > 1.0f && v.z > 0.5f * glm::length(v)) ++along;
            }
        }
        std::printf("[ crack ] hit %d: spot hits %d, cut %d, %d pieces in the crack, %.0f%% through%s, opened %.1f mm, %d loose, %d thrown\n", hit, hits,
                    cut, cracked, double(depth) * 100.0, through ? " (through)" : "", double(open) * 1000.0, looseNow, flew);
        EXPECT_EQ(hits, hit) << "the same spot";
        if (hit < 5) {
            EXPECT_GE(cracked, lastCracked) << "the crack grows";
            EXPECT_GT(depth, lastDepth) << "deeper every hit";
            EXPECT_GE(open, lastOpen * 0.9f);
            EXPECT_GT(open, 0.002f) << "the pieces in it are moved: their broken faces show";
            EXPECT_EQ(looseNow, 0) << "nothing comes out before the crack is through";
            lastCracked = cracked;
            lastDepth = depth;
            lastOpen = open;
            if (hit == 4) throughAt4 = through;
        } else {
            loose = looseNow;
            alongSwing = along;
        }
        step(40);
    }
    // A hole, not a fallen wall: most of the panel still stands.
    double held = 0.0, all = 0.0;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        if (sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody) continue;
        all += double(f->chunks[c].volume);
        if (sb.rigid().chunkHeld(id, c)) held += double(f->chunks[c].volume);
    }
    std::printf("[ crack ] after the break-out %.0f%% of the wall still stands\n", 100.0 * held / std::max(all, 1e-9));
    EXPECT_GT(held, 0.85 * all) << "a hole round the crack, the rest of the wall stands";
    EXPECT_GT(f->chunks.size(), piecesBefore) << "the hits cut the brick into real pieces";
    EXPECT_TRUE(throughAt4) << "4 hits (CrackSettings::hits) take it through";
    EXPECT_GE(flew, 4) << "the 5th breaks the crack's pieces out";
    EXPECT_GE(loose, flew);
    EXPECT_GE(alongSwing, flew / 2) << "along the swing";
    // Another spot starts its own crack; settings are checked.
    ASSERT_TRUE(vm.runString("local other = breakable.hit(Vec(-1.2, 2.2, -0.15), Vec(0, 0, 1)) assert(other and other.hits == 1 and other.depth > 0)", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("assert(breakable.hit(Vec(0, 40, 0), Vec(0, 0, 1)) == nil)", "level.lua")) << err();
    EXPECT_FALSE(vm.runString("breakable.crack { hits = 0 }", "level.lua"));
    EXPECT_FALSE(vm.runString("breakable.crack { nope = 1 }", "level.lua"));
    ASSERT_TRUE(vm.runString("local c = breakable.crack { hits = 6 } assert(c.hits.value == 6 and c.hits.hint ~= '')", "level.lua")) << err();
    EXPECT_FLOAT_EQ(sb.rigid().crack.hits, 6.0f);
}

// Kees 2026-11-24 (TASKS.md, destruction feel): the sledgehammer's last hit BURSTS the pieces outward. Cloud CB
// film 2026-11-26 (b57): all 104 pieces went along the swing, through the wall, so from behind the hitter the
// 5th hit only opened a hole. The front third of the crack now spalls back out of the hit face, wide and slower
// (CrackSettings::spall), the rest still goes through.
TEST(ScriptBreakables, ASledgeBreakOutBurstsBackAtTheHitterToo) {
    for (const float spall : { 0.45f, 0.0f }) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        khy::ScriptVM vm;
        sb.bind(vm);
        ASSERT_TRUE(vm.runString(kCbWall, "level.lua"));
        // CB's sledgehammer settings (items.lua)
        ASSERT_TRUE(vm.runString("breakable.crack { hits = 4, burst = 7, width = 0.3, widen = 0.35, spot = 0.7 }", "level.lua"));
        sb.rigid().crack.spall = spall;
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(90);
        const uint32_t id = 1;
        const khy::RigidFracture* f = sb.rigid().fracture(id);
        ASSERT_NE(f, nullptr);
        khy::RigidBreakables::CrackHit h;
        for (int hit = 1; hit <= 5; ++hit) {
            h = sb.rigid().crackHit(glm::vec3(0.2f, 1.3f, -0.15f), glm::vec3(0.3f, -0.2f, 1.0f), 5.0e5f, 0.4f); // the wall's face is z = -0.15
            if (hit < 5) step(40);
        }
        ASSERT_GT(h.flew, 20u) << "the 5th hit breaks the crack out";
        float fastestBack = 0.0f;
        step(2);
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const khy::RigidWorld::BodyId b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody || sb.rigid().chunkHeld(id, c)) continue;
            if (w.velocity(b).z < 0.0f) fastestBack = std::max(fastestBack, glm::length(w.velocity(b)));
        }
        step(118);
        int back = 0, through = 0;
        float left = 0.0f, right = 0.0f;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            if (sb.rigid().bodyOf(id, c) == khy::RigidWorld::kNoBody || sb.rigid().chunkHeld(id, c)) continue;
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (at.z < -0.5f) {
                ++back;
                left = std::min(left, at.x - 0.2f);
                right = std::max(right, at.x - 0.2f);
            }
            if (at.z > 0.6f) ++through;
        }
        std::printf("[ sledge ] spall %.2f: %zu thrown, %zu spalled; after 2 s %d on the hitter's side (%.1f to %.1f m across, fastest %.1f m/s), "
                    "%d through\n", double(spall), h.flew, h.spalled, back, double(left), double(right), double(fastestBack), through);
        if (spall > 0.0f) {
            EXPECT_GE(h.spalled, h.flew / 5) << "the face bursts towards the hitter";
            EXPECT_LE(h.spalled, h.flew * 3 / 5) << "most of it is still punched through";
            EXPECT_GE(back, int(h.spalled) / 2) << "they land on the hitter's side";
            EXPECT_GT(right - left, 1.5f) << "spread wide, not a stream";
            EXPECT_LT(fastestBack, 5.0f) << "slower than the core (and than CB's 6 m/s stone knock-out)";
            EXPECT_GE(through, int(h.flew - h.spalled) / 2) << "the core still goes through";
        } else {
            EXPECT_EQ(h.spalled, 0u);
            EXPECT_LE(back, 2) << "spall 0: all go through";
        }
    }
}

// PC b39 (2026-11-25): the destruction demo's concrete panel (2.4 x 2.4 x 0.2 m, pieces 0.3 m, standing on the
// ground) hit 5 times with the sledgehammer. After hit 5 the hole ran up to the panel's top edge, with an open
// seam to its right edge: thrown pieces that broke up in the air (crumbleSpeed: objects of their own) hit the rim
// as blows, 80 bonds broke and half the panel stood loose. The break-out stays near the crack's size
// (burstQuiet, passOnBurst).
TEST(ScriptBreakables, ASledgeBreakOutStaysTheCracksSize) {
    for (const uint32_t seed : { 105u, 27u, 7u }) {
        for (const float hy : { 0.8f, 1.25f }) {
            const glm::vec3 swing = hy > 1.0f ? glm::vec3(-1.0f, -0.45f, 2.3f) : glm::vec3(0.1f, -0.15f, 1.0f); // the demo's camera: from the side
            khy::RigidWorld w(single());
            ground(w);
            khy::ScriptBreakables sb(w);
            sb.crumbleSpeed = 7.0f; // the demo's: thrown pieces break up when they hit (and make objects of their own)
            khy::RigidBreakables& br = sb.rigid();
            auto run = [&](int n) {
                for (int i = 0; i < n; ++i) {
                    w.step(1.0f / 60.0f);
                    sb.update(1.0f / 60.0f, w.takeContacts());
                }
            };
            std::vector<khy::StructurePart> parts(1);
            std::vector<khy::RigidFracture::Material> mats(1);
            ASSERT_TRUE(khy::structureMaterial("concrete", mats[0]));
            parts[0].centre = glm::vec3(0.0f, 1.2f, 0.0f);
            parts[0].size = glm::vec3(2.4f, 2.4f, 0.2f);
            parts[0].chunk = 0.3f;
            parts[0].seed = seed;
            khy::StructureOptions so;
            so.maxPiecesPerPart = 160;
            so.exact = true;
            khy::RigidBreakables::Options o;
            o.structural = true;
            o.breakThrough = 0.5f;
            o.armAfterSeconds = 0.5f;
            o.anchorBottom = 0.05f;
            o.fracture.enabled = true;
            o.fracture.smallest = 0.04f;
            o.fracture.dust = 0.018f;
            const auto id = sb.makeStructure(khy::makeStructure(parts, mats, so), glm::vec3(0.0f), o, {}, "test");
            ASSERT_NE(id, 0u);
            run(90);
            const glm::vec3 spot(0.1f, hy, -0.1f);
            for (int hit = 1; hit <= 5; ++hit) {
                br.crackHit(spot + glm::vec3(0.03f * float(hit % 2), 0.02f * float(hit % 3), 0.0f), swing, 5.0e5f, 0.3f);
                run(78);
            }
            run(120);
            const khy::RigidFracture* f = br.fracture(id);
            const float crackR = br.crack.width * (1.0f + br.crack.widen * 4.0f);
            double gone = 0.0, goneFar = 0.0, seam = 0.0;
            float far = 0.0f, top = 0.0f;
            for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                const khy::RigidFracture::Chunk& ch = f->chunks[c];
                if (br.bodyOf(id, c) == khy::RigidWorld::kNoBody) continue;
                const glm::vec3 at = glm::vec3(br.chunkTransform(id, c) * glm::vec4(ch.centre, 1.0f));
                const float moved = glm::length(at - ch.centre);
                const float r = glm::length(glm::vec2(ch.centre.x - spot.x, ch.centre.y - spot.y));
                if (!br.chunkHeld(id, c) && r > crackR * 1.6f) seam += double(ch.volume); // out of the wall's hold, far from the crack
                if (moved < 0.15f) continue;
                gone += double(ch.volume);
                top = std::max(top, ch.centre.y);
                far = std::max(far, r);
                if (r > crackR * 1.6f) goneFar += double(ch.volume);
            }
            std::printf("[ sledge ] seed %u at %.2f m, crack radius %.2f m: %.3f m^3 gone (%.3f past 1.6 x), furthest %.2f m, top %.2f m, "
                        "%.4f m^3 loose far off\n",
                        seed, double(hy), double(crackR), gone, goneFar, double(far), double(top), seam);
            EXPECT_GT(gone, 0.0) << "it broke out";
            EXPECT_LT(goneFar, 0.15 * gone) << "the hole is the crack's size";
            EXPECT_LT(top, 2.0f) << "not up to the panel's top edge";
            EXPECT_LT(seam, 0.01) << "nothing far off the crack comes out of the wall's hold (it stood loose, a seam round it)";
        }
    }
}

// CB C4 run 2026-11-26 (cloud, KHY_BREAK_PROF): every slow breakables step was the weight solve, its
// conjugate gradients crawling to 0.2% of g. At 1% of g (RigidBreakables::stressTolerance) the same bonds break with
// fewer iterations.
TEST(ScriptBreakables, TheWeightSolveStopsAtOnePercentOfGravityAndBreaksTheSame) {
    struct Step {
        size_t broken = 0;
        long iterations = 0;
    };
    constexpr size_t kStanding = 90; // steps before the blast
    auto run = [](float tolerance) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().stressTolerance = tolerance;
        khy::ScriptVM vm;
        sb.bind(vm);
        EXPECT_TRUE(vm.runString(kWideWall, "level.lua"));
        std::vector<Step> steps;
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
                steps.push_back({ sb.rigid().fracture(1)->brokenCount(), sb.rigid().stressIterationsLastStep() });
            }
        };
        step(int(kStanding));
        sb.rigid().blast({ { glm::vec3(-1.5f, 1.0f, -0.2f), 3e6f, 2.4f, 9.0f } }); // CB's C4 off the middle: the rest must hold
        step(240);
        return steps;
    };
    const std::vector<Step> exact = run(2e-3f), loose = run(1e-2f);
    // The work is compared on the standing wall, where both solve the same thing. Once it comes down a solve that stops sooner
    // also breaks sooner, and every break starts the next solve: the total over the whole run went either way per computer.
    long exactWork = 0, looseWork = 0;
    for (size_t i = 0; i < kStanding; ++i) {
        ASSERT_EQ(exact[i].broken, loose[i].broken) << "step " << i;
        exactWork += exact[i].iterations;
        looseWork += loose[i].iterations;
    }
    const size_t brokeExact = exact.back().broken, brokeLoose = loose.back().broken;
    std::printf("[ weight tolerance ] 0.2%% of g: %zu bonds broken, %ld iterations while it stands; 1%%: %zu, %ld\n", brokeExact, exactWork, brokeLoose, looseWork);
    EXPECT_GT(brokeExact, 0u);
    EXPECT_NEAR(double(brokeLoose), double(brokeExact), 0.02 * double(brokeExact) + 2.0) << "the same wall comes down";
    EXPECT_GT(looseWork, 0) << "the standing wall was solved";
    EXPECT_LT(looseWork, exactWork) << "with fewer iterations";
}

// CB TOP BUG 1.36 (2026-11-25, cloud shot 58): walking into a C4 hole, the legs passed through the broken pieces
// and the feet stayed at 0.00 m. Settled pieces are solid to a walker: it steps up onto them or pushes them, and no
// piece bigger than gravel stays inside its legs.
TEST(ScriptBreakables, AWalkerInAC4HoleStepsOnOrPushesThePieces) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    std::string level = kWideWall;
    level.replace(level.find("ground = false"), 14, "ground = true");
    ASSERT_TRUE(vm.runString(level.c_str(), "level.lua"));
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    };
    step(90);
    const uint32_t id = 1;
    sb.rigid().blast({ { glm::vec3(0.0f, 0.5f, -0.2f), 3e6f, 2.4f, 9.0f } }); // CB's C4, stuck at knee height
    step(300);
    const khy::RigidFracture* f = sb.rigid().fracture(id);
    // The biggest loose piece lying on the grass: the walk goes straight across it, along the wall.
    auto sizeOf = [&](uint32_t c) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& v : f->chunks[c].hull) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
        }
        return std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
    };
    glm::vec3 pile(0.0f);
    float biggest = 0.0f;
    size_t lying = 0;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        const auto b = sb.rigid().bodyOf(id, c);
        if (b == khy::RigidWorld::kNoBody || sb.rigid().chunkHeld(id, c)) continue;
        const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        if (at.y > 0.4f || std::abs(at.z) < 0.3f) continue; // on the grass, out of the wall's foot
        ++lying;
        std::printf("[ c4 walk ] piece %u %.2f m at %.2f %.2f %.2f %s%s\n", c, double(sizeOf(c)), double(at.x), double(at.y), double(at.z),
                    w.isDebris(b) ? "rubble" : "solid", sb.rigid().chunkHeld(id, c) ? " held" : "");
        if (sizeOf(c) > biggest) {
            biggest = sizeOf(c);
            pile = at;
        }
    }
    ASSERT_GT(biggest, 0.15f) << "the blast leaves a piece bigger than gravel on the grass (" << lying << " lying)";
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(pile.x - 1.5f, 0.0f, pile.z);
    const auto ch = w.addCharacter(cd);
    float highest = 0.0f;
    int inside = 0, frames = 0;
    size_t debrisLegs = 0;
    for (int i = 0; i < 180; ++i) {
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(1.4f, 0.0f, 0.0f);
        w.setCharacterInput(ch, in);
        step(1);
        const glm::vec3 feet = w.characterPosition(ch);
        highest = std::max(highest, feet.y);
        // Pieces bigger than gravel inside its legs (within 0.8 of its radius, from the feet to the knees).
        bool any = false;
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            const auto b = sb.rigid().bodyOf(id, c);
            if (b == khy::RigidWorld::kNoBody || sb.rigid().chunkHeld(id, c)) continue;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& v : f->chunks[c].hull) {
                lo = glm::min(lo, v);
                hi = glm::max(hi, v);
            }
            if (std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) < 0.12f) continue; // gravel, not a step
            const glm::vec3 at = glm::vec3(sb.rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (glm::length(glm::vec2(at.x - feet.x, at.z - feet.z)) < 0.8f * cd.radius && at.y > feet.y + 0.02f && at.y < feet.y + 0.5f) {
                any = true;
                debrisLegs += w.isDebris(b) ? 1 : 0;
            }
        }
        inside += any ? 1 : 0;
        ++frames;
    }
    const glm::vec3 end = w.characterPosition(ch);
    std::printf("[ c4 walk ] feet highest %.2f m, %d of %d frames with a piece inside the legs (%zu of them rubble), walked %.2f to %.2f over the piece at %.2f\n", double(highest),
                inside, frames, debrisLegs, double(pile.x - 1.5f), double(end.x), double(pile.x));
    EXPECT_EQ(inside, 0) << "no piece stays inside the legs: it is stood on or pushed";
}

// CB 2026-11-26 (cloud profile): the frames after a charge took 17-25 ms in ScriptBreakables::update, all of it the
// weight solvers of four houses (1 477 pieces, 3 800 bonds each), 64 iterations each a step. Now their work a step
// is RigidBreakables::stressWorkPerStep together; the solves still finish, a few steps later.
TEST(ScriptBreakables, AfterABlastTheWeightSolvesShareOneBudgetAStep) {
    auto run = [](size_t budget, size_t& worstWork, int& idleAt, double& slowest) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().stressWorkPerStep = budget;
        khy::ScriptVM vm;
        sb.bind(vm);
        // Four CB-like houses: four walls round a 9 m square, each a steel frame with a brick panel, a beam on top.
        for (int k = 0; k < 4; ++k) {
            char lua[1400];
            std::snprintf(lua, sizeof(lua), R"(
                local parts = {}
                for _, c in ipairs({ Vec(-4.5, 0, -4.5), Vec(4.5, 0, -4.5), Vec(4.5, 0, 4.5), Vec(-4.5, 0, 4.5) }) do
                  parts[#parts + 1] = { pos = c + Vec(0, 0.15, 0), size = Vec(0.3, 0.3, 0.3), material = "steel", chunk = 0, anchor = true }
                  parts[#parts + 1] = { pos = c + Vec(0, 1.65, 0), size = Vec(0.3, 2.7, 0.3), material = "steel", chunk = 0.9 }
                end
                for _, z in ipairs({ -4.5, 4.5 }) do
                  parts[#parts + 1] = { pos = Vec(0, 1.5, z), size = Vec(8.7, 3.0, 0.3), material = "brick", chunk = 0.45 }
                  parts[#parts + 1] = { pos = Vec(0, 3.125, z), size = Vec(9.3, 0.25, 0.3), material = "steel", chunk = 2.0 }
                  parts[#parts + 1] = { pos = Vec(z, 1.5, 0), size = Vec(0.3, 3.0, 8.7), material = "brick", chunk = 0.45 }
                  parts[#parts + 1] = { pos = Vec(z, 3.125, 0), size = Vec(0.3, 0.25, 9.3), material = "steel", chunk = 2.0 }
                end
                breakable.structure { pos = Vec(%d, 0, 0), parts = parts, ground = false })", k * 12);
            EXPECT_TRUE(vm.runString(lua, "level.lua")) << (vm.errors().empty() ? "" : vm.errors().back().message);
        }
        size_t fewest = SIZE_MAX, most = 0;
        for (uint32_t id = 1; id <= 4; ++id)
            if (const khy::StressSolver* s = sb.rigid().stress(id)) {
                fewest = std::min(fewest, s->bonds.size());
                most = std::max(most, s->bonds.size());
            }
        EXPECT_GT(fewest, 500u) << "big enough to matter";
        auto step = [&](int i) {
            w.step(1.0f / 60.0f);
            const auto t0 = std::chrono::steady_clock::now();
            sb.update(1.0f / 60.0f, w.takeContacts());
            slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            const size_t work = size_t(sb.rigid().stressIterationsLastStep()) * fewest;
            worstWork = std::max(worstWork, work);
            if (sb.rigid().stressIterationsLastStep() > 0) idleAt = i + 1;
            (void)most;
        };
        for (int i = 0; i < 90; ++i) step(i);
        EXPECT_TRUE(vm.runString("assert(breakable.blast(Vec(0, 1.5, -4.5), 2.2, 4000000, 8) > 0)", "level.lua"));
        worstWork = 0;
        idleAt = 0;
        slowest = 0.0;
        for (int i = 0; i < 600; ++i) step(i);
        return most;
    };
    size_t worst = 0, worstFree = 0;
    int idle = 0, idleFree = 0;
    double slow = 0.0, slowFree = 0.0;
    constexpr size_t kBudget = 20000; // small for these houses (CB's are 5 times bigger): the solves must spread
    const size_t most = run(kBudget, worst, idle, slow);
    run(0, worstFree, idleFree, slowFree);
    std::printf("[ blast weight ] budget %zu: slowest update %.2f ms, solves done after %d steps; no budget: %.2f ms, %d steps\n", kBudget,
                slow, idle, slowFree, idleFree);
    // G1019: for 1.5 s after a break a step may do stressBurst times the budget, no more.
    khy::RigidWorld defaults(single());
    const float burst = khy::ScriptBreakables(defaults).rigid().stressBurst;
    EXPECT_LE(burst, 2.0f) << "the burst stays small by default";
    EXPECT_LE(worst, size_t(float(kBudget) * burst) + 4 * most) << "one budget a step (at least one iteration for each object waiting)";
    EXPECT_GT(worstFree, worst) << "without it the solves take more a step";
    EXPECT_GT(idle, 0) << "the blast set the solvers going";
    EXPECT_LT(idle, 600) << "and they finish";
}

// BUILD on Windows, KD 29e (2026-11-29): standing in fresh rubble the player rose from 0.05 to 0.54 m over 1.5 s,
// then settled at 0.38 m as the pieces round them turned solid. A wall knocked down onto where a character stands;
// the character's feet are followed for 3 s.
TEST(RigidBreakables, ACharacterInFreshRubbleDoesNotCreepUp) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 30.0f;
    o.radius = 1.0f;
    khy::RigidFracture f = slab(glm::vec3(1.6f, 1.6f, 0.2f), 0.06f, 0.25f, 9);
    const auto wall = br.add(std::move(f), glm::vec3(0.0f, 0.81f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 60);
    khy::RigidWorld::CharacterDesc cd;
    cd.radius = 0.3f;
    cd.height = 1.8f;
    cd.position = glm::vec3(0.0f, 0.0f, -0.5f); // right behind the wall: it falls on and round them
    const auto ch = w.addCharacter(cd);
    ball(w, glm::vec3(0.0f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -26.0f), 20.0f);
    float highest = 0.0f;
    std::string trace;
    for (int i = 0; i < 180; ++i) {
        run(w, br, 1);
        const float y = w.characterPosition(ch).y;
        highest = std::max(highest, y);
        if (i % 30 == 29) trace += " " + std::to_string(int(std::lround(y * 100.0f)));
    }
    // The highest solid piece under the feet: what they may stand on.
    float heap = 0.0f;
    const glm::vec3 feet = w.characterPosition(ch);
    for (uint32_t c = 0; c < br.fracture(wall)->chunks.size(); ++c) {
        const auto b = br.bodyOf(wall, c);
        if (b == khy::RigidWorld::kNoBody || w.isDebris(b)) continue;
        const glm::mat4 m = br.chunkTransform(wall, c);
        for (const glm::vec3& v : br.fracture(wall)->chunks[c].hull) {
            const glm::vec3 p = glm::vec3(m * glm::vec4(v, 1.0f));
            if (glm::length(glm::vec2(p.x - feet.x, p.z - feet.z)) < 0.3f) heap = std::max(heap, p.y);
        }
    }
    std::printf("[ rubble ] feet every 0.5 s (cm):%s; highest %.2f m, solid rubble under them up to %.2f m, %zu bodies\n", trace.c_str(),
                double(highest), double(heap), br.bodyCount(wall));
    EXPECT_GT(br.bodyCount(wall), 4u) << "the wall came down";
    EXPECT_LT(highest, heap + 0.1f) << "never higher than what is under the feet";
}

// CB 2026-12-01 on Kees's PC: thrown-out rubble never slept, 115 pieces awake for good at 0.5 ms a step. The rubble
// sleep rule only knew its own pieces; 4 long planks and 2-3 barrels lying on the heap stayed awake, creeping at a
// few mm a second, and woke every piece they touched on the step after each sleep. What lies on the heap, and what
// lies on that, now sleeps with it.
// A 3 x 2 x 0.25 m wall cut into about 200 small pieces (slab() stops at 40: too few to make a heap that rocks).
khy::RigidFracture manyPieceWall(uint32_t seed) {
    const glm::vec3 size(3.0f, 2.0f, 0.25f);
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const khy::TetMeshData mesh = khy::voxelizeToTets(p, idx, 0.05f, 100000).mesh;
    khy::FractureSeedOptions o;
    o.chunkSize = 0.1f;
    o.seed = seed;
    o.maxPieces = 200;
    const khy::BakedFracture baked = khy::bakeFracture(mesh, o);
    return khy::makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, 400.0f);
}

TEST(RigidBreakables, PlanksAndBarrelsLyingOnRubbleSleepWithIt) {
    auto awakeAfter = [](bool lieWithIt, size_t& slept) {
        khy::RigidWorld::Settings s = single();
        s.overlapAllowed = 0.001f; // as CB ran it; at the default 20 mm the planks sink in and Jolt sleeps them itself
        // As CB ran it too: before the push-out cap (Settings::pushOutSpeed), which calms the heap enough that the planks
        // sleep without the rule (BUILD gate 19 Dec: 0 awake either way), so the fault the rule fixes shows again.
        s.pushOutSpeed = 0.0f;
        khy::RigidWorld w(s);
        ground(w);
        khy::RigidBreakables br(w);
        br.maxDebris = 100000;
        br.settleWhatLiesOnIt = lieWithIt;
        khy::RigidBreakables::Options o;
        o.density = 2000.0f;
        o.strength = 50.0f;
        o.solidAfter = 0.0f;
        o.solidMinSize = 0.0f;
        const auto wall = br.add(manyPieceWall(1u), glm::vec3(0.0f, 1.01f, 0.0f), glm::quat(1, 0, 0, 0), o);
        (void)wall;
        run(w, br, 40);
        br.blast(glm::vec3(0.0f, 1.0f, 0.3f), 4000.0f, 4.0f, 3.0f);
        run(w, br, 60);
        for (int k = 0; k < 4; ++k) { // long planks across the heap, one on the other
            khy::RigidWorld::BodyDesc d;
            d.shape = khy::RigidWorld::Shape::Box;
            d.halfExtents = glm::vec3(2.29f, 0.05f, 0.16f);
            d.motion = khy::RigidWorld::Motion::Dynamic;
            d.mass = 74.0f;
            d.position = glm::vec3(0.0f, 1.2f + 0.25f * float(k), 0.3f + 0.25f * float(k % 3));
            d.rotation = glm::angleAxis(0.5f * float(k), glm::vec3(0, 1, 0));
            w.add(d);
        }
        for (int k = 0; k < 3; ++k) { // barrels on their side on top
            khy::RigidWorld::BodyDesc d;
            d.shape = khy::RigidWorld::Shape::Capsule;
            d.radius = 0.35f;
            d.halfHeight = 0.18f;
            d.motion = khy::RigidWorld::Motion::Dynamic;
            d.mass = 27.0f;
            d.position = glm::vec3(-0.8f + 0.8f * float(k), 2.6f, 0.6f);
            d.rotation = glm::angleAxis(1.5708f, glm::vec3(0, 0, 1));
            w.add(d);
        }
        run(w, br, 800); // to 15 s
        slept = br.neighboursSlept();
        return w.activeBodies().size();
    };
    size_t sleptOff = 0, sleptOn = 0;
    const size_t off = awakeAfter(false, sleptOff), on = awakeAfter(true, sleptOn);
    std::printf("[rubble with planks and barrels] awake at 15 s: %zu without the rule, %zu with it (%zu things put to sleep with the heap)\n", off, on, sleptOn);
    EXPECT_EQ(sleptOff, 0u);
    EXPECT_GT(off, 10u) << "the fault this fixes no longer shows without the rule: the test proves nothing";
    EXPECT_EQ(on, 0u);
    EXPECT_GE(sleptOn, 7u);
}

// A sleeper is not frozen: a thing put to sleep with the heap wakes when something hits it.
TEST(RigidBreakables, AThingSleptWithTheHeapWakesWhenHit) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 100000;
    khy::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 50.0f;
    o.solidAfter = 0.0f;
    o.solidMinSize = 0.0f;
    br.add(manyPieceWall(1u), glm::vec3(0.0f, 1.01f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 40);
    br.blast(glm::vec3(0.0f, 1.0f, 0.3f), 4000.0f, 4.0f, 3.0f);
    run(w, br, 60);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.halfExtents = glm::vec3(2.29f, 0.05f, 0.16f);
    d.motion = khy::RigidWorld::Motion::Dynamic;
    d.mass = 74.0f;
    d.position = glm::vec3(0.0f, 1.2f, 0.3f);
    const khy::RigidWorld::BodyId plank = w.add(d);
    run(w, br, 800);
    ASSERT_FALSE(w.isActive(plank));
    const glm::vec3 at = glm::vec3(w.transform(plank)[3]);
    ball(w, at + glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.0f, -6.0f, 0.0f), 20.0f);
    bool woke = false;
    for (int i = 0; i < 60 && !woke; ++i) {
        run(w, br, 1);
        woke = w.isActive(plank);
    }
    EXPECT_TRUE(woke);
}

// G298 (PC 13 Dec, BUILD fu2): KD's meteor house puts its wreck to sleep every frame for 3 s; supportedSleep woke a piece in
// the air each time and it was put straight back, so its 3 wakes were gone by the end of the hold and it stayed up, 323 kg of
// roofing 1.17 m over the floor. A piece put to sleep counts its wakes again from 0: once the game lets go, it falls.
TEST(RigidBreakables, APieceHeldAsleepInTheAirFallsOnceTheGameLetsGo) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 100000;
    br.supportedSleep = true;
    khy::RigidBreakables::Options o;
    o.density = 600.0f;
    const auto id = br.add(slab(glm::vec3(1.0f, 0.2f, 1.0f), 0.1f, 0.5f, 3u), glm::vec3(0.0f, 2.0f, 0.0f), glm::quat(1, 0, 0, 0), o);
    br.sleep(id);
    for (int i = 0; i < 180; ++i) { // the 3 s hold: asleep again each frame, whatever woke it
        run(w, br, 1);
        br.sleep(id);
    }
    EXPECT_EQ(br.hangingNow(), 1u) << "held asleep 1.9 m over the ground: the test's case is not set up";
    const size_t wokenInHold = br.hangingWoken();
    run(w, br, 120); // 2 s after the hold, well before the 10 s retry
    std::printf("[held asleep in the air] woken %zu in the hold, %zu after; asleep in the air now %zu\n", wokenInHold,
                br.hangingWoken() - wokenInHold, br.hangingNow());
    EXPECT_GT(br.hangingWoken(), wokenInHold) << "woken once the hold is over";
    EXPECT_EQ(br.hangingNow(), 0u) << "it fell: nothing asleep in the air";
}

// G298 r3 (KD hanging_pieces, BUILD 4e75014fb): the shed's 60 kg side plate slept 1.4 m up for good: a wall board flush
// with its side, whose top was under the plate's middle, counted as what it lay on. Only a body reaching under the
// piece's footprint holds it up; one beside it does not, and the piece is woken and falls.
TEST(RigidBreakables, APieceAsleepBesideAWallIsNotHeldUpByIt) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 100000;
    br.supportedSleep = true;
    khy::RigidBreakables::Options o;
    o.density = 600.0f;
    // the piece: 1 x 0.2 x 1 m, its middle 2.0 m up (bottom 1.9 m)
    const auto id = br.add(slab(glm::vec3(1.0f, 0.2f, 1.0f), 0.1f, 0.5f, 3u), glm::vec3(0.0f, 2.0f, 0.0f), glm::quat(1, 0, 0, 0), o);
    // a static wall flush with its +x side (1 cm gap), top 1.95 m: under the piece's middle, beside it, not under it
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.halfExtents = glm::vec3(0.05f, 0.975f, 0.6f);
    d.motion = khy::RigidWorld::Motion::Static;
    d.position = glm::vec3(0.5f + 0.01f + 0.05f, 0.975f, 0.0f);
    w.add(d);
    br.sleep(id);
    EXPECT_EQ(br.hangingNow(), 1u) << "asleep 1.9 m up with only a wall beside it: in the air (before the fix: held up by it)";
    run(w, br, 120);
    std::printf("[asleep beside a wall] woken %zu, asleep in the air now %zu\n", br.hangingWoken(), br.hangingNow());
    EXPECT_GT(br.hangingWoken(), 0u) << "woken: the wall beside it is no support";
    EXPECT_EQ(br.hangingNow(), 0u);
}

// G382/G384: a game's breakable.* must not change with the physics under it. Jolt binds ScriptBreakables and its parts
// wherever there is a Jolt world; a game with FEMFX (a PhysicsModule) also binds FEMFX's (ScriptBindings.cpp
// bindBreakables) and bindBreakableDispatch serves both from one table: box/ball{femfx = true} on FEMFX, the rest by id
// (LIST 7 Dec, option A). So every FEMFX call must be a Jolt call too, and the calls bins, loads and debris checks read
// must work on either.
namespace {
std::set<std::string> breakableNames(const std::string& file, const std::string& from = {}, const std::string& to = {}) {
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/" + file);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    if (!from.empty()) {
        const size_t a = text.find(from);
        const size_t b = a == std::string::npos ? a : text.find(to, a);
        text = a == std::string::npos ? std::string() : text.substr(a, b == std::string::npos ? std::string::npos : b - a);
    }
    std::set<std::string> out;
    const std::string key = "registerFunction(\"breakable\", \"";
    for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
        const size_t s = at + key.size();
        out.insert(text.substr(s, text.find('"', s) - s));
    }
    return out;
}
} // namespace

TEST(BreakableApi, FemfxNamesAreAllOnJoltAndTheSharedOnesOnBoth) {
    std::set<std::string> jolt;
    for (const char* f : { "engine/src/ScriptBreakables.cpp", "engine/src/ScriptBreakablesBake.cpp", "engine/src/ScriptJoints.cpp",
                           "engine/src/BreakablePin.cpp" })
        for (const std::string& n : breakableNames(f)) jolt.insert(n);
    const std::set<std::string> femfx =
        breakableNames("engine/src/modules/ScriptBindings.cpp", "void ScriptModule::bindBreakables()", "\n}\n");
    ASSERT_FALSE(jolt.empty());
    ASSERT_FALSE(femfx.empty());
    std::string missing;
    for (const std::string& n : femfx)
        if (!jolt.count(n)) missing += " " + n;
    EXPECT_TRUE(missing.empty()) << "on FEMFX only (a game without FEMFX would lack them):" << missing;
    // On both, so a game's bins, loads, hits and blasts work whichever made the breakable.
    for (const char* n : { "box", "ball", "remove", "flying", "count", "pieces", "broken", "hit", "crack", "blast", "femfx" }) {
        EXPECT_TRUE(jolt.count(n)) << n;
        EXPECT_TRUE(femfx.count(n)) << n;
    }
    // The dispatch is bound in a game that has both, and serves FEMFX ids apart from Jolt's.
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/engine/src/modules/ScriptBindings.cpp");
    std::stringstream ss;
    ss << in.rdbuf();
    EXPECT_NE(ss.str().find("if (both) bindBreakableDispatch(vm, gameFolder());"), std::string::npos);
}

// G390: a board thinner than the structure's cut size still bonds to the post it lies on, so a nail holds it (the
// destruction demo's shed: 3 and 4 cm boards were refused, "share no face that still holds").
TEST(ScriptBreakables, AThinBoardNailsToThePostItLiesOn) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    for (const char* thick : { "0.012", "0.02", "0.03", "0.04", "0.06" })
        for (const char* opts : { "exact = true, cell = 0.05", "exact = false" }) {
            const std::string code = std::string("local thick = ") + thick + R"(
              local parts = {
                { pos = Vec(0, 0.1, 0), size = Vec(2, 0.2, 1), material = "concrete", chunk = 0.6, anchor = true },
                { pos = Vec(-0.6, 1.2, 0), size = Vec(0.12, 2.0, 0.12), material = "wood", chunk = 0.8 },
                { pos = Vec(-0.6, 1.0, -0.06 - thick / 2), size = Vec(0.6, 0.2, thick), material = "wood", chunk = 0.5, touching = true },
              }
              local id = breakable.structure { pos = Vec(0, 0, 0), parts = parts, ground = false, )" + opts + R"( }
              local j, why = breakable.joint(id, { type = "nail", a = 3, b = 2, pos = Vec(-0.6, 1.0, -0.06), count = 2 })
              assert(j, why)
              board = id
            )";
            ASSERT_TRUE(vm.runString(code, "level.lua")) << thick << " m board, " << opts << ": " << err();
            // Two seconds on the nail: it holds the board still (no jitter of a thin hull, nothing flying).
            for (int i = 0; i < 120; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
            EXPECT_TRUE(vm.runString("assert(#breakable.joints(board) == 1, 'nail gone') assert(#breakable.flying(0.2) == 0, 'pieces moving') breakable.remove(board)", "level.lua"))
                << thick << " m board, " << opts << ": " << err();
        }
}

// G499 (CB Ring map, 8 bases: houses turned on their plots): a building whose parts are all turned the same way bonds
// like the square-on one (the same bonds between its parts, in the turned frame), stands untouched, and a blast at the
// same spot of it breaks about as many bonds.
TEST(RigidBreakables, AHouseTurned30DegreesBondsStandsAndBreaksLikeTheSquareOnOne) {
    struct Result {
        size_t between = 0;
        double area = 0.0;
        size_t brokenStill = 0, brokenBlast = 0;
    };
    auto build = [](float degrees) {
        const glm::quat turn = glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
        std::vector<khy::StructurePart> parts;
        auto add = [&](glm::vec3 centre, glm::vec3 size, bool anchor, uint32_t seed) {
            khy::StructurePart p;
            p.centre = turn * centre;
            p.size = size;
            p.rotation = turn;
            p.anchor = anchor;
            p.chunk = anchor ? 0.0f : 0.5f;
            p.seed = seed;
            parts.push_back(p);
        };
        add(glm::vec3(0.0f, 0.15f, 0.0f), glm::vec3(3.0f, 0.3f, 0.3f), true, 1);  // footing, held
        add(glm::vec3(-0.75f, 1.3f, 0.0f), glm::vec3(1.5f, 2.0f, 0.2f), false, 2); // two wall panels on it, side by side
        add(glm::vec3(0.75f, 1.3f, 0.0f), glm::vec3(1.5f, 2.0f, 0.2f), false, 3);
        add(glm::vec3(0.0f, 2.45f, 0.0f), glm::vec3(3.0f, 0.3f, 0.3f), false, 4); // a beam across both
        std::vector<khy::RigidFracture::Material> mats(1);
        EXPECT_TRUE(khy::structureMaterial("brick", mats[0]));
        khy::StructureOptions so;
        so.exact = true;
        return khy::makeStructure(parts, mats, so);
    };
    auto run30 = [&](float degrees) {
        Result r;
        khy::RigidFracture f = build(degrees);
        for (const khy::RigidFracture::Bond& b : f.bonds)
            if (f.partOfChunk[b.a] != f.partOfChunk[b.b]) {
                ++r.between;
                r.area += double(b.area);
            }
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.armAfterSeconds = 0.5f;
        o.anchorBottom = -1.0f; // only the footing holds
        const auto id = sb.makeStructure(std::move(f), glm::vec3(0.0f), o, {}, "test");
        EXPECT_NE(id, 0u);
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
            }
        };
        step(120);
        r.brokenStill = sb.rigid().fracture(id)->brokenCount();
        const glm::quat turn = glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
        sb.rigid().blast({ { turn * glm::vec3(-0.75f, 1.2f, -0.4f), 2e6f, 1.6f, 9.0f } }); // into the left panel
        step(240);
        r.brokenBlast = sb.rigid().fracture(id)->brokenCount();
        return r;
    };
    const Result square = run30(0.0f), turned = run30(30.0f);
    std::printf("[ turned house ] square-on: %zu bonds between parts (%.3f m^2), %zu broken untouched, %zu after the blast; "
                "turned 30: %zu (%.3f m^2), %zu, %zu\n",
                square.between, square.area, square.brokenStill, square.brokenBlast, turned.between, turned.area, turned.brokenStill,
                turned.brokenBlast);
    ASSERT_GT(square.between, 10u);
    EXPECT_EQ(turned.between, square.between) << "the same pieces bond across the parts";
    EXPECT_NEAR(turned.area, square.area, 0.01 * square.area);
    EXPECT_EQ(square.brokenStill, 0u) << "it stands";
    EXPECT_EQ(turned.brokenStill, 0u) << "turned, it stands too";
    EXPECT_GT(square.brokenBlast, 0u);
    EXPECT_NEAR(double(turned.brokenBlast), double(square.brokenBlast), 0.15 * double(square.brokenBlast) + 3.0) << "and breaks the same";
}

// G499: a turned building's bonds cost about what the square-on one's do (blocks cut in pieces 12 cm across) (parts turned the same way are bonded in
// their shared frame; the any-angle face search, all pieces against all, is only for parts turned differently).
TEST(RigidBreakables, ATurnedWallOfManyBlocksBondsAsFastAsASquareOnOne) {
    auto build = [](float degrees, double& ms) {
        const glm::quat turn = glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
        std::vector<khy::StructurePart> parts;
        for (int y = 0; y < 10; ++y)
            for (int x = 0; x < 12; ++x) {
                khy::StructurePart p;
                p.centre = turn * glm::vec3(-3.0f + 0.5f * (float(x) + 0.5f) + 0.0001f * float(degrees), 0.15f + 0.3f * float(y), 0.0f);
                p.size = glm::vec3(0.5f, 0.3f, 0.2f);
                p.rotation = turn;
                p.anchor = y == 0;
                p.seed = uint32_t(1 + x + 12 * y);
                p.chunk = 0.12f;
                parts.push_back(p);
            }
        std::vector<khy::RigidFracture::Material> mats(1);
        EXPECT_TRUE(khy::structureMaterial("brick", mats[0]));
        khy::StructureOptions so;
        so.exact = true;
        const auto from = std::chrono::steady_clock::now();
        khy::RigidFracture f = khy::makeStructure(parts, mats, so);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        size_t between = 0;
        for (const khy::RigidFracture::Bond& b : f.bonds) between += f.partOfChunk[b.a] != f.partOfChunk[b.b];
        return between;
    };
    double squareMs = 0.0, turnedMs = 0.0;
    const size_t square = build(0.0f, squareMs), turned = build(30.0f, turnedMs);
    std::printf("[ turned wall ] 120 blocks: square-on %zu bonds between blocks in %.1f ms, turned 30 %zu in %.1f ms\n", square,
                squareMs, turned, turnedMs);
    EXPECT_GT(square, size_t(12 * 9 + 11 * 10)); // each block to the one above and the one beside, piece by piece
    EXPECT_NEAR(double(turned), double(square), 0.01 * double(square));
    // (before G499 the turned one took the any-angle search: 103 ms against 24 ms square-on, cloud)
    EXPECT_LT(turnedMs, 2.0 * squareMs + 20.0);
}

// G487: a wrecked house goes back to its static stand-in only once it has settled. awakeBodies counts the bodies of a breakable
// (and of its crumbs) still awake: one falling is not at rest, the same put to sleep is, and an id nobody made counts nothing.
TEST(RigidBreakables, AWreckIsAtRestOnlyWhenNoPieceOfItIsAwake) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    br.maxDebris = 100000;
    khy::RigidBreakables::Options o;
    o.density = 600.0f;
    const auto id = br.add(slab(glm::vec3(1.0f, 0.2f, 1.0f), 0.1f, 0.5f, 3u), glm::vec3(0.0f, 1.0f, 0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 2);
    EXPECT_GE(br.awakeBodies(id), 1u) << "falling: not at rest";
    br.sleep(id);
    EXPECT_EQ(br.awakeBodies(id), 0u) << "put to sleep where it is: at rest";
    EXPECT_EQ(br.awakeBodies(id + 1000), 0u) << "no such breakable: nothing awake";
}

// G697: an 8 t block set down gently on a wooden beam (no hit: it comes down at 0.3 m/s) breaks the beam under its
// weight once steady loads count (RigidBreakables::sustainedLoadMass, RigidWorld::contactLoads); without them the solve
// carries only the beam's own 70 kg and it stands under the block.
TEST(RigidBreakables, AHeavyBlockRestingOnABeamBreaksItOnceSteadyLoadsCount) {
    auto run = [](bool loads, size_t& pushed, float& most) {
        std::vector<khy::StructurePart> parts;
        auto add = [&](glm::vec3 centre, glm::vec3 size, bool anchor, uint32_t seed, float chunk) {
            khy::StructurePart p;
            p.centre = centre;
            p.size = size;
            p.anchor = anchor;
            p.seed = seed;
            p.chunk = chunk;
            p.grainAxis = 0;
            parts.push_back(p);
        };
        add(glm::vec3(-1.4f, 0.5f, 0.0f), glm::vec3(0.2f, 1.0f, 0.2f), true, 1, 0.0f); // two posts, held
        add(glm::vec3(1.4f, 0.5f, 0.0f), glm::vec3(0.2f, 1.0f, 0.2f), true, 2, 0.0f);
        add(glm::vec3(0.0f, 1.1f, 0.0f), glm::vec3(3.0f, 0.2f, 0.2f), false, 3, 0.3f); // the beam across, in pieces
        std::vector<khy::RigidFracture::Material> mats(1);
        EXPECT_TRUE(khy::structureMaterial("wood", mats[0]));
        khy::StructureOptions so;
        so.exact = true;
        khy::RigidWorld w(single());
        ground(w);
        khy::ScriptBreakables sb(w);
        sb.rigid().sustainedLoadMass = loads ? 100.0f : 0.0f;
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.armAfterSeconds = 0.5f;
        o.anchorBottom = -1.0f; // only the posts hold
        o.minHitSpeed = 3.0f;   // setting the block down is no hit
        const auto id = sb.makeStructure(khy::makeStructure(parts, mats, so), glm::vec3(0.0f), o, {}, "test");
        EXPECT_NE(id, 0u);
        auto step = [&](int n) {
            for (int i = 0; i < n; ++i) {
                w.step(1.0f / 60.0f);
                sb.update(1.0f / 60.0f, w.takeContacts());
                pushed = std::max(pushed, sb.rigid().sustainedLoadsLastStep());
                most = std::max(most, sb.rigid().sustainedLoadMostLastStep());
            }
        };
        step(60);
        const size_t before = sb.rigid().fracture(id)->brokenCount();
        EXPECT_EQ(before, 0u) << "the beam carries itself";
        khy::RigidWorld::BodyDesc block;
        block.shape = khy::RigidWorld::Shape::Box;
        block.halfExtents = glm::vec3(0.3f, 0.3f, 0.3f);
        block.position = glm::vec3(0.0f, 1.2f + 0.3f + 0.005f, 0.0f); // 5 mm over the beam's top
        block.mass = 8000.0f;
        w.add(block);
        step(240);
        return sb.rigid().fracture(id)->brokenCount() - before;
    };
    size_t pushedOn = 0, pushedOff = 0;
    float mostOn = 0.0f, mostOff = 0.0f;
    const size_t on = run(true, pushedOn, mostOn), off = run(false, pushedOff, mostOff);
    std::printf("[ steady loads ] with: %zu bonds broke, %zu pieces pushed, most %.1f kN; without: %zu, %zu, %.1f kN\n", on, pushedOn, double(mostOn / 1000.0f), off,
                pushedOff, double(mostOff / 1000.0f));
    EXPECT_EQ(off, 0u) << "without steady loads the beam stands under the block";
    EXPECT_EQ(pushedOff, 0u);
    EXPECT_GT(pushedOn, 0u) << "the block pushes on the beam";
    const float weight = 8000.0f * 9.81f;
    EXPECT_GT(mostOn, 0.25f * weight) << "with its weight, on one piece or shared by the two it stands on";
    EXPECT_LT(mostOn, 1.35f * weight);
    EXPECT_GT(on, 0u) << "and the beam gives under it";
}
