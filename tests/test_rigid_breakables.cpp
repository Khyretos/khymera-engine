// ENG-F34: pre-cut objects breaking on Jolt (kke::RigidFracture, kke::RigidBreakables).
#include "kke/DevTools.h"
#include "kke/EditorWatch.h"
#include "kke/RigidBreakables.h"
#include "kke/RigidFracture.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"
#include "kke/ScriptVM.h"
#include "kke/VoronoiFracture.h"
#include "kke/VoxelTets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <set>
#include <vector>
#include "TestOptional.h"

namespace {

kke::RigidFracture slab(glm::vec3 size, float cell, float chunk, uint32_t seed, float strength = 400.0f) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const kke::TetMeshData mesh = kke::voxelizeToTets(p, idx, cell, 100000).mesh;
    kke::FractureSeedOptions o;
    o.chunkSize = chunk;
    o.seed = seed;
    const kke::BakedFracture baked = kke::bakeFracture(mesh, o);
    return kke::makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, strength);
}

kke::RigidWorld::Settings single() {
    kke::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(kke::RigidWorld& w) {
    kke::RigidWorld::BodyDesc g;
    g.shape = kke::RigidWorld::Shape::Box;
    g.motion = kke::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

kke::RigidWorld::BodyId ball(kke::RigidWorld& w, glm::vec3 at, glm::vec3 velocity, float mass) {
    kke::RigidWorld::BodyDesc b;
    b.shape = kke::RigidWorld::Shape::Sphere;
    b.radius = 0.12f;
    b.mass = mass;
    b.position = at;
    b.velocity = velocity;
    return w.add(b);
}

// Steps the world and the breakables together, like a game's frame.
void run(kke::RigidWorld& w, kke::RigidBreakables& br, int steps) {
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        br.step(1.0f / 60.0f, w.takeContacts());
    }
}

} // namespace

TEST(RigidFracture, PiecesBondsAndCrackFacesAddUp) {
    const kke::RigidFracture f = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3);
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
    kke::RigidFracture f = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 100.0f);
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
    kke::RigidFracture g2 = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 1.0f);
    EXPECT_EQ(g2.damage(glm::vec3(0.0f), 1000.0f, 5.0f, { 0 }), 0u); // one piece alone has no bonds among `chunks`
    // Same cut, same pieces and bonds: the same on every machine.
    const kke::RigidFracture again = slab(glm::vec3(1.0f, 1.0f, 0.2f), 0.05f, 0.25f, 3, 100.0f);
    ASSERT_EQ(again.bonds.size(), f.bonds.size());
    for (size_t i = 0; i < f.bonds.size(); ++i) {
        EXPECT_EQ(again.bonds[i].a, f.bonds[i].a);
        EXPECT_EQ(again.bonds[i].b, f.bonds[i].b);
    }
}

TEST(RigidWorld, CompoundBodiesFallAsOne) {
    kke::RigidWorld w(single());
    ground(w);
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Compound;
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
    ASSERT_NE(b, kke::RigidWorld::kNoBody);
    EXPECT_NEAR(w.mass(b), 2000.0f, 100.0f); // two cubic metres of water
    EXPECT_NEAR(w.centerOfMass(b).x, 1.5f, 0.05f);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(w.position(b).y, 0.3f);
    EXPECT_GT(w.position(b).y, -0.3f);
    d.parts = { { { 0, 0, 0 } } };
    EXPECT_EQ(w.add(d), kke::RigidWorld::kNoBody); // a part needs 4 points
}

TEST(RigidBreakables, AWallStandsUntilABallBreaksIt) {
    kke::RigidWorld w(single());
    ground(w);
    kke::RigidBreakables br(w);
    kke::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.4f; // a short reach, so groups of pieces are left to break again
    kke::RigidFracture f = slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5);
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

TEST(RigidBreakables, DebrisKnocksThingsOverAndBreaksAgain) {
    kke::RigidWorld w(single());
    ground(w);
    kke::RigidBreakables br(w);
    kke::RigidBreakables::Options o;
    o.density = 2000.0f;
    o.strength = 60.0f;
    o.radius = 0.4f; // a short reach, so groups of pieces are left to break again
    const auto wall = br.add(slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
    // A light crate right behind it.
    kke::RigidWorld::BodyDesc crate;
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
    const kke::RigidFracture& wf = *br.fracture(wall);
    auto at = [&](uint32_t c) { return glm::vec3(br.chunkTransform(wall, c) * glm::vec4(wf.chunks[c].centre, 1.0f)); };
    bool aimed = false;
    glm::vec3 target(0.0f), from(0.0f);
    for (int up = 90; up >= 30 && !aimed; up -= 15)
        for (int round = 0; round < (up == 90 ? 1 : 8) && !aimed; ++round)
            for (const kke::RigidFracture::Bond& bd : wf.bonds) {
                const auto body = br.bodyOf(wall, bd.a);
                if (bd.broken() || body != br.bodyOf(wall, bd.b)) continue;
                const float e = glm::radians(float(up)), az = glm::radians(45.0f * float(round));
                const glm::vec3 dir(std::cos(e) * std::cos(az), std::sin(e), std::cos(e) * std::sin(az));
                const glm::vec3 joint = 0.5f * (at(bd.a) + at(bd.b));
                const kke::RigidWorld::RayHit hit = w.raycastWithDebris(joint + dir * 1.5f, -dir, 3.0f);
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
        kke::RigidWorld w(single());
        ground(w);
        kke::RigidBreakables br(w);
        kke::RigidBreakables::Options o;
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
    kke::RigidWorld w(single());
    ground(w);
    kke::RigidBreakables br(w);
    br.maxDebris = 4;
    kke::RigidBreakables::Options o;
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

TEST(ScriptBreakables, LuaWallsBreakAndDrawTheirInsides) {
    kke::RigidWorld w(single());
    ground(w);
    kke::ScriptBreakables sb(w);
    kke::ScriptVM vm;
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
    std::vector<kke::Vertex> v, gv;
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
    kke::RigidWorld w(single());
    ground(w);
    kke::RigidBreakables br(w);
    kke::RigidBreakables::Options o;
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
    kke::RigidWorld hw(single()), cw(single());
    ground(hw);
    ground(cw);
    kke::RigidBreakables host(hw), client(cw);
    kke::RigidBreakables::Options o;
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
    kke::RigidWorld hw(single()), cw(single());
    ground(hw);
    ground(cw);
    kke::ScriptBreakables host(hw), client(cw);
    kke::ScriptVM vm;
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
    ASSERT_TRUE(vm.runString("wall = breakable.box{ pos = Vec(0, 0.6, 0), size = Vec(1.2, 1.2, 0.2), material = 'glass', seed = 7, chunk = 0.3 }",
                             "sv_level.lua"))
        << err();
    ASSERT_FALSE(desc.empty());
    EXPECT_EQ(host.idOfNet(0x8001), 1u);
    const auto d = kke::script_net::decodeRigidBox(desc);
    KKE_ASSERT_HAS_VALUE(d);
    EXPECT_EQ(d->look, 1); // glass
    EXPECT_EQ(d->seed, 7u);
    const uint32_t copy = client.make(*d, "(host)");
    ASSERT_NE(copy, 0u);
    EXPECT_EQ(client.rigid().breakableSeed(copy), host.rigid().breakableSeed(1));
    EXPECT_EQ(client.rigid().fracture(copy)->chunks.size(), host.rigid().fracture(1)->chunks.size());
    // Damaged descriptions are refused, never built.
    std::vector<uint8_t> bad = desc;
    bad.resize(bad.size() / 2);
    EXPECT_FALSE(kke::script_net::decodeRigidBox(bad).has_value());
    EXPECT_FALSE(kke::script_net::decodeRigidBox({}).has_value());
    kke::script_net::RigidBoxSpawn huge = *d;
    huge.size = glm::vec3(500.0f);
    EXPECT_FALSE(kke::script_net::decodeRigidBox(kke::script_net::encode(huge)).has_value());
    // Reloading the script takes it away everywhere.
    host.release("sv_level.lua");
    EXPECT_EQ(gone, std::vector<uint16_t>{ 0x8001 });
}

// Every set of breakables lists itself for the editor's "Soft and breakable"
// group while it lives (task 158-4: the destruction demo's walls were missing).
TEST(ScriptBreakables, ASetListsItselfForTheEditorWhileItLives) {
    if (!kke::dev::kEnabled) GTEST_SKIP() << "the editor lists are compiled out of this build";
    kke::RigidWorld w(single());
    // By address only: the set it names is gone at the end.
    auto listed = [](std::uintptr_t set) {
        for (const kke::editor::watch::Breakables& b : kke::editor::watch::breakables())
            if (reinterpret_cast<std::uintptr_t>(b.set) == set) return true;
        return false;
    };
    std::uintptr_t gone = 0;
    {
        kke::ScriptBreakables sb(w);
        gone = reinterpret_cast<std::uintptr_t>(&sb);
        EXPECT_TRUE(listed(gone));
        kke::editor::watch::setOwner(&sb, "Walls");
        for (const kke::editor::watch::Breakables& b : kke::editor::watch::breakables()) {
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
        kke::RigidWorld w(single());
        ground(w);
        kke::RigidBreakables br(w);
        kke::RigidBreakables::Options o;
        o.density = 2000.0f;
        o.strength = 60.0f;
        o.radius = 0.6f;
        if (!solid) o.solidAfter = -1.0f; // as before: singles stay rubble
        kke::RigidFracture f = slab(glm::vec3(1.2f, 1.2f, 0.2f), 0.06f, 0.3f, 5);
        const size_t pieces = f.chunks.size();
        const auto wall = br.add(std::move(f), glm::vec3(0.0f, 0.61f, 0.0f), glm::quat(1, 0, 0, 0), o);
        run(w, br, 60);
        ball(w, glm::vec3(0.1f, 0.9f, 2.0f), glm::vec3(0.0f, 0.0f, -24.0f), 10.0f);
        run(w, br, 10);
        EXPECT_GT(br.debrisCount(), 0u) << "falling pieces are rubble";
        run(w, br, 300);
        // The highest single piece lying on the ground, away from the wall's foot.
        kke::RigidWorld::BodyId best = kke::RigidWorld::kNoBody;
        glm::vec3 top(0.0f);
        for (uint32_t c = 0; c < pieces; ++c) {
            const auto b = br.bodyOf(wall, c);
            if (b == kke::RigidWorld::kNoBody || w.velocity(b).y < -0.05f) continue;
            const glm::vec3 at = glm::vec3(br.chunkTransform(wall, c) * glm::vec4(br.fracture(wall)->chunks[c].centre, 1.0f));
            if (std::abs(at.z) < 0.25f) continue; // still at the wall
            const kke::RigidWorld::RayHit h = w.raycastWithDebris(glm::vec3(at.x, 3.0f, at.z), glm::vec3(0, -1, 0), 4.0f);
            if (h.hit && h.body == b && h.point.y > top.y && h.point.y < 0.4f) {
                best = b;
                top = h.point;
            }
        }
        ASSERT_NE(best, kke::RigidWorld::kNoBody) << "no piece lying out in the open";
        ASSERT_GT(top.y, 0.04f) << "the piece is too flat to test standing on";
        const kke::RigidWorld::RayHit seen = w.raycast(top + glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), 2.0f);
        // A character lowered onto it: it stands on the piece, or sinks through to the ground.
        kke::RigidWorld::CharacterDesc cd;
        cd.radius = 0.05f; // narrow, so it lands on this piece and not its neighbours
        cd.height = 1.0f;
        cd.stepUp = 0.0f;
        cd.position = top + glm::vec3(0, 0.3f, 0);
        const auto ch = w.addCharacter(cd);
        run(w, br, 90);
        const float feet = w.characterPosition(ch).y;
        std::printf("[ rubble ] solid %d: %zu made solid, piece top %.3f m, ray sees it %d, feet at %.3f m\n", int(solid), br.solidifiedPieces(), top.y,
                    int(seen.hit && seen.body == best), feet);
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
