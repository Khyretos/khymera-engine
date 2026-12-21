// Structures that carry their own weight (khy::makeStructure,
// RigidBreakables::Options::structural, docs/BREAKABLES.md "Weight and supports").
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptVM.h"
#include "khy/Mesh.h"

#include "TimingBudget.h"

#include <lua.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <vector>

namespace {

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

struct Stats {
    size_t breaks = 0;
    double worstMs = 0.0, totalMs = 0.0;
    int steps = 0;
};

void run(khy::RigidWorld& w, khy::RigidBreakables& br, int steps, Stats* st = nullptr) {
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        br.step(1.0f / 60.0f, w.takeContacts());
        if (st) {
            st->breaks += br.stressBreaksLastStep();
            st->worstMs = std::max(st->worstMs, br.stressMsLastStep());
            st->totalMs += br.stressMsLastStep();
            ++st->steps;
        }
    }
}

khy::RigidFracture::Material mat(const char* name) {
    khy::RigidFracture::Material m;
    EXPECT_TRUE(khy::structureMaterial(name, m)) << name;
    return m;
}

// A stone hall bay: two columns 3 m tall, a slab 4 m long on them.
khy::RigidFracture hall(std::vector<uint32_t>* slabChunks) {
    std::vector<khy::StructurePart> parts;
    khy::StructurePart col;
    col.size = glm::vec3(0.5f, 3.0f, 0.5f);
    col.chunk = 0.3f;
    col.centre = glm::vec3(-1.5f, 1.5f, 0.0f);
    col.seed = 1;
    parts.push_back(col);
    col.centre.x = 1.5f;
    col.seed = 2;
    parts.push_back(col);
    khy::StructurePart slab;
    slab.size = glm::vec3(4.0f, 0.3f, 1.2f);
    slab.centre = glm::vec3(0.0f, 3.15f, 0.0f);
    slab.chunk = 0.6f;
    slab.seed = 3;
    parts.push_back(slab);
    khy::RigidFracture f = khy::makeStructure(parts, { mat("stone") });
    if (slabChunks)
        for (uint32_t c = 0; c < f.chunks.size(); ++c)
            if (f.chunks[c].centre.y > 3.0f) slabChunks->push_back(c);
    return f;
}

khy::RigidBreakables::Options structural() {
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.2f;
    return o;
}

} // namespace

TEST(Structure, BoxesThatTouchAreBondedWhereTheirFacesMeet) {
    std::vector<uint32_t> slab;
    const khy::RigidFracture f = hall(&slab);
    ASSERT_GT(f.chunks.size(), 10u);
    ASSERT_FALSE(slab.empty());
    // Bonds between the slab and each column, over about the column's top (0.5 x 0.5 m).
    float left = 0.0f, right = 0.0f;
    for (const auto& b : f.bonds) {
        const bool aSlab = f.chunks[b.a].centre.y > 3.0f, bSlab = f.chunks[b.b].centre.y > 3.0f;
        if (aSlab == bSlab) continue;
        EXPECT_NEAR(std::fabs(b.normal.y), 1.0f, 1e-4f);
        (b.centre.x < 0.0f ? left : right) += b.area;
    }
    EXPECT_NEAR(left, 0.25f, 0.03f);
    EXPECT_NEAR(right, 0.25f, 0.03f);
    // Bonds inside a box have a normal from their crack faces.
    for (const auto& b : f.bonds) EXPECT_NEAR(glm::length(b.normal), 1.0f, 1e-3f);
}

TEST(Structure, AHallStandsUnderItsOwnWeightAndStaysPut) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    const auto id = br.add(hall(nullptr), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), structural());
    ASSERT_NE(id, 0u);
    Stats st;
    run(w, br, 180, &st);
    EXPECT_EQ(st.breaks, 0u);
    EXPECT_EQ(br.bodyCount(id), 1u);
    const khy::RigidFracture* f = br.fracture(id);
    for (uint32_t c = 0; c < f->chunks.size(); ++c) EXPECT_TRUE(br.anchored(id, c)) << c;
    // Well inside its limits: the worst bond carries under half of what it can.
    const std::vector<float> s = br.chunkStress(id);
    EXPECT_LT(*std::max_element(s.begin(), s.end()), 0.5f);
    std::printf("[ hall ] %zu pieces, %zu bonds: solver %.3f ms worst step, %.4f ms average (of 16.7 ms at 60 fps)\n", f->chunks.size(),
                f->bonds.size(), st.worstMs, st.totalMs / st.steps);
}

TEST(Structure, KnockOutAColumnAndTheSlabComesDown) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    std::vector<uint32_t> slab;
    const auto id = br.add(hall(&slab), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), structural());
    run(w, br, 30);
    // A charge in the left column, a metre up: it takes out a metre and a half of it.
    const size_t blasted = br.blast(glm::vec3(-1.5f, 1.2f, 0.0f), 4.0e6f, 1.0f);
    EXPECT_GT(blasted, 0u);
    Stats st;
    run(w, br, 240, &st);
    // The slab lost half its support: it bent at the right column and came down.
    EXPECT_GT(st.breaks, 0u);
    size_t fell = 0;
    for (uint32_t c : slab) {
        const glm::vec3 now = glm::vec3(br.chunkTransform(id, c) * glm::vec4(br.fracture(id)->chunks[c].centre, 1.0f));
        if (!br.anchored(id, c) && now.y < 2.5f) ++fell;
    }
    EXPECT_GT(fell, slab.size() / 2) << fell << " of " << slab.size();
    // The right column still stands at its foot.
    bool footStands = false;
    for (uint32_t c = 0; c < br.fracture(id)->chunks.size(); ++c) {
        const auto& ch = br.fracture(id)->chunks[c];
        if (ch.centre.x > 1.0f && ch.centre.y < 0.5f && br.anchored(id, c)) footStands = true;
    }
    EXPECT_TRUE(footStands);
    std::printf("[ collapse ] %zu bonds gave under weight; solver %.3f ms worst step, %.4f ms average\n", st.breaks, st.worstMs, st.totalMs / st.steps);
}

TEST(Structure, WithoutWeightTheSameHitLeavesTheSlabStanding) {
    // The old behaviour (structural off) is kept: the bonded rest is one
    // body resting on what is left, nothing gives by itself.
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.armAfterSeconds = 0.2f;
    const auto id = br.add(hall(nullptr), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
    run(w, br, 30);
    br.blast(glm::vec3(-1.5f, 1.2f, 0.0f), 4.0e6f, 1.0f);
    Stats st;
    run(w, br, 60, &st);
    EXPECT_EQ(st.breaks, 0u);
    EXPECT_EQ(br.stress(id), nullptr);
    EXPECT_FALSE(br.anchored(id, 0));
}

TEST(Structure, StoneStaysStuckToItsSteelFrame) {
    // A steel frame (two columns, a beam) filled with a stone wall.
    std::vector<khy::StructurePart> parts;
    khy::StructurePart p;
    p.material = 1; // steel
    p.size = glm::vec3(0.2f, 3.2f, 0.2f);
    p.centre = glm::vec3(-1.6f, 1.6f, 0.0f);
    parts.push_back(p);
    p.centre.x = 1.6f;
    parts.push_back(p);
    p.size = glm::vec3(3.0f, 0.2f, 0.2f);
    p.centre = glm::vec3(0.0f, 3.1f, 0.0f);
    parts.push_back(p);
    khy::StructurePart wall;
    wall.material = 0; // stone
    wall.size = glm::vec3(3.0f, 3.0f, 0.2f);
    wall.centre = glm::vec3(0.0f, 1.5f, 0.0f);
    wall.chunk = 0.35f;
    wall.seed = 7;
    parts.push_back(wall);
    khy::StructureOptions so;
    so.maxPiecesPerPart = 120;
    khy::RigidFracture f = khy::makeStructure(parts, { mat("stone"), mat("steel") }, so);
    size_t stone = 0, steelStone = 0;
    for (const auto& b : f.bonds) steelStone += f.chunks[b.a].material != f.chunks[b.b].material;
    for (const auto& c : f.chunks) stone += c.material == 0;
    ASSERT_GT(steelStone, 6u);
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o = structural();
    // Only the frame's feet are held: the wall stands on the ground but isn't built into it.
    o.anchorBottom = -1.0f;
    for (auto& c : f.chunks)
        if (c.material == 1 && c.centre.y < 1.7f) c.anchor = true;
    const auto id = br.add(std::move(f), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
    Stats st;
    run(w, br, 60, &st);
    EXPECT_EQ(st.breaks, 0u) << "the frame holds the wall up by itself";
    // Blow out the middle of the wall.
    const size_t blasted = br.blast(glm::vec3(0.0f, 1.4f, 0.0f), 3.0e6f, 1.3f);
    EXPECT_GT(blasted, 0u);
    run(w, br, 240, &st);
    const khy::RigidFracture* g = br.fracture(id);
    size_t stoneFell = 0, stoneStuck = 0;
    bool steelStands = true;
    for (uint32_t c = 0; c < g->chunks.size(); ++c) {
        const bool fixed = br.anchored(id, c);
        if (g->chunks[c].material == 1) steelStands = steelStands && fixed;
        else if (fixed) ++stoneStuck;
        else ++stoneFell;
    }
    EXPECT_TRUE(steelStands);
    EXPECT_GT(stoneFell, stone / 3) << stoneFell << " of " << stone;
    EXPECT_GT(stoneStuck, 0u) << "stone next to the frame stays on it";
    // What is stuck is next to the frame (or along the foot of the wall,
    // joined to the frame's feet), not in the middle where the blast was.
    for (uint32_t c = 0; c < g->chunks.size(); ++c)
        if (g->chunks[c].material == 0 && br.anchored(id, c)) {
            const glm::vec3 at = g->chunks[c].centre;
            EXPECT_TRUE(std::fabs(at.x) > 0.7f || at.y > 2.2f || at.y < 0.5f) << "stuck stone at " << at.x << ", " << at.y;
        }
}

TEST(Structure, WeakenItAndItFallsUnderItsOwnWeight) {
    // A fire (or a game's "sturdiness" knob) takes the strength away: the
    // slab can't span its columns any more and breaks where it bends most.
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    std::vector<uint32_t> slab;
    const auto id = br.add(hall(&slab), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), structural());
    Stats st;
    run(w, br, 30, &st);
    EXPECT_EQ(st.breaks, 0u);
    br.setStrengthScale(id, 0.01f);
    run(w, br, 180, &st);
    EXPECT_GT(st.breaks, 0u);
    size_t fell = 0;
    for (uint32_t c : slab) fell += !br.anchored(id, c);
    EXPECT_GT(fell, 0u);
}

TEST(Structure, LuaBuildsAHallThatComesDownWhenItsColumnGoes) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    ASSERT_TRUE(vm.runString(R"(
        hall = breakable.structure{ pos = Vec(0, 0, 0), arm = 0.2, parts = {
            { pos = Vec(-1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), material = "stone", chunk = 0.3 },
            { pos = Vec(1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), material = "stone", chunk = 0.3 },
            { pos = Vec(0, 3.15, 0), size = Vec(4, 0.3, 1.2), material = "concrete", chunk = 0.6 },
            { pos = Vec(0, 3.4, 0), size = Vec(4, 0.2, 0.2), material = "steel" } } }
        assert(breakable.pieces(hall) == 1 and not breakable.broken(hall))
    )", "level.lua")) << err();
    EXPECT_FALSE(vm.runString("breakable.structure{ parts = { { material = 'cheese' } } }", "level.lua"));
    EXPECT_NE(err().find("unknown material 'cheese'"), std::string::npos) << err();
    EXPECT_FALSE(vm.runString("breakable.structure{ }", "level.lua"));
    std::vector<khy::Vertex> v, gv;
    std::vector<uint32_t> idx, gidx;
    sb.appendMeshes(v, idx, gv, gidx);
    ASSERT_GT(v.size(), 0u);
    // Steel is drawn darker than the stone and concrete.
    bool dark = false, light = false;
    for (const khy::Vertex& x : v) (x.color.r < 0.35f ? dark : light) = true;
    EXPECT_TRUE(dark && light);
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    ASSERT_TRUE(vm.runString("assert(not breakable.broken(hall)); assert(breakable.stress(hall) > 0 and breakable.stress(hall) < 1)", "level.lua")) << err();
    // breakable.standing: all of it held up, about the 3.1 m^3 it was built with.
    ASSERT_TRUE(vm.runString("local s, t = breakable.standing(hall); assert(t > 2.8 and t < 3.2, t); assert(s > 0.99 * t, s)", "level.lua")) << err();
    // Weaken it a hundredfold: it can't carry itself any more.
    ASSERT_TRUE(vm.runString("breakable.sturdiness(hall, 0.01)", "level.lua")) << err();
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    ASSERT_TRUE(vm.runString("assert(breakable.broken(hall))", "level.lua")) << err();
    ASSERT_TRUE(vm.runString("local s, t = breakable.standing(hall); assert(s < t, s .. ' of ' .. t)", "level.lua")) << err();
    EXPECT_FALSE(vm.runString("breakable.sturdiness(hall, 0)", "level.lua"));
    // breakable.slowestHit: reads 0 (every touch counts) until set; settable live (G480).
    ASSERT_TRUE(vm.runString("assert(breakable.slowestHit(hall) == 0); assert(breakable.slowestHit(hall, 1.5) == 1.5)", "level.lua")) << err();
    EXPECT_FALSE(vm.runString("breakable.slowestHit(hall, -1)", "level.lua"));
    sb.release("level.lua");
    EXPECT_EQ(sb.count(), 0u);
}

TEST(Structure, LuaBricksBlownOutOfASteelFrameFallAndSomeStayStuck) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    khy::ScriptVM vm;
    sb.bind(vm);
    auto err = [&] { return vm.errors().empty() ? std::string() : vm.errors().back().message; };
    // As docs/cookbook/recipes/collapse.lua: only the frame is built into the ground.
    ASSERT_TRUE(vm.runString(R"(
        wall = breakable.structure{ pos = Vec(0, 0, 0), ground = false, arm = 0.2, parts = {
            { pos = Vec(-1.6, 1.5, 0), size = Vec(0.2, 3, 0.2), material = "steel", anchor = true },
            { pos = Vec(1.6, 1.5, 0), size = Vec(0.2, 3, 0.2), material = "steel", anchor = true },
            { pos = Vec(0, 3.1, 0), size = Vec(3.4, 0.2, 0.2), material = "steel" },
            { pos = Vec(0, 1.5, 0), size = Vec(3, 3, 0.2), material = "brick", chunk = 0.3 } } }
    )", "level.lua")) << err();
    auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
        }
    };
    run(60);
    ASSERT_TRUE(vm.runString("assert(not breakable.broken(wall), 'stands by itself'); s0 = breakable.stress(wall); assert(s0 < 1, s0)", "level.lua")) << err();
    // From in front of it, throwing what comes loose (bricks freed but not
    // thrown would just stand there stacked: a blast without push).
    ASSERT_TRUE(vm.runString("assert(breakable.blast(Vec(0, 1.6, 0.4), 1.0, 3e6, 15) > 0)", "level.lua")) << err();
    run(240);
    const khy::RigidBreakables& rb = sb.rigid();
    vm.pushEnv("level.lua");
    lua_getfield(vm.state(), -1, "wall");
    const uint32_t id = uint32_t(lua_tointeger(vm.state(), -1));
    lua_pop(vm.state(), 2);
    ASSERT_NE(id, 0u);
    const khy::RigidFracture* g = rb.fracture(id);
    size_t fell = 0, stuck = 0, bricks = 0, dropped = 0, inReach = 0, inReachOut = 0;
    const glm::vec3 blastAt(0.0f, 1.6f, 0.4f);
    const float blastRadius = 1.0f;
    for (uint32_t c = 0; c < g->chunks.size(); ++c) {
        if (g->materials[g->chunks[c].material].name != "brick") continue;
        ++bricks;
        (rb.anchored(id, c) ? stuck : fell) += 1;
        // Really thrown out, not just let go of: 4 s after the blast it is elsewhere.
        const glm::vec3 at = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(g->chunks[c].centre, 1.0f));
        const bool out = !rb.chunkPresent(id, c) || glm::length(at - g->chunks[c].centre) > 0.3f;
        dropped += out;
        if (glm::length(g->chunks[c].centre - blastAt) < blastRadius) {
            ++inReach;
            inReachOut += out;
        }
    }
    const std::vector<float> stress = rb.chunkStress(id);
    const float worst = stress.empty() ? 0.0f : *std::max_element(stress.begin(), stress.end());
    std::printf("[ lua wall ] %zu bricks: %zu let go (%zu thrown out), %zu stuck; in the blast's reach %zu, %zu thrown out; worst joint %.0f%%\n",
                bricks, fell, dropped, stuck, inReach, inReachOut, double(worst) * 100.0);
    EXPECT_GT(fell, bricks / 4);
    // A hole: a good share of the bricks within the blast's reach is
    // thrown out; the rest of what let go stays stacked on what is below it
    // (loose bricks in a frame do stand). Counted where the blast was, not
    // against the whole wall (task 107c): whether a freed brick flies or
    // slumps depends on how the loose bricks still hang together (the push
    // goes to each loose piece whose centre is in reach), and that pile is
    // chaotic, so its count follows the compiler's and the CPU's floating
    // point. Whole wall, thrown out: GCC 13 21 of 52, GCC 16 13 of ~52,
    // GCC 13 now 8 of 64 (AVX2 and low-end alike), GCC 16 low-end-pc 6 of
    // 64, which failed the old "an eighth of the wall" bar. In reach (GCC 13,
    // both builds): 7 of 15.
    ASSERT_GT(inReach, 4u);
    EXPECT_GE(inReachOut * 4, inReach) << "a hole is blown in it: at least a quarter of the bricks in reach thrown out";
    EXPECT_GE(dropped, inReachOut);
    EXPECT_GT(stuck, 0u);
    ASSERT_TRUE(vm.runString("assert(breakable.stress(wall) <= 1, breakable.stress(wall))", "level.lua")) << err();
}

namespace {

// A floor of a frame building as the destruction demo builds it: four
// columns, and a 7.4 m slab cut into big flat pieces on them.
khy::RigidFracture floorFrame(float slabChunk) {
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("concrete", mats[0]);
    std::vector<khy::StructurePart> parts;
    for (int i = 0; i < 4; ++i) {
        khy::StructurePart c;
        c.centre = glm::vec3((i & 1) ? 3.5f : -3.5f, 1.5f, (i & 2) ? 3.5f : -3.5f);
        c.size = glm::vec3(0.4f, 3.0f, 0.4f);
        c.chunk = 0.75f;
        c.seed = uint32_t(11 + i);
        parts.push_back(c);
    }
    khy::StructurePart slab;
    slab.centre = glm::vec3(0.0f, 3.125f, 0.0f);
    slab.size = glm::vec3(7.4f, 0.25f, 7.4f);
    slab.chunk = slabChunk;
    slab.seed = 15;
    parts.push_back(slab);
    return khy::makeStructure(parts, mats);
}

} // namespace

TEST(Structure, BigFlatSlabPiecesStillMakeABody) {
    // Jolt's hull builder gave up on some of these pieces at its 1 mm
    // tolerance ("point had an error of 0.139"), which refused the whole
    // building; RigidWorld now builds such a hull again a little coarser.
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables rb(w);
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    size_t made = 0;
    for (const float chunk : { 1.2f, 1.4f, 1.6f }) {
        const uint32_t id = rb.add(floorFrame(chunk), glm::vec3(float(made) * 12.0f, 0.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
        made += id != 0;
    }
    EXPECT_EQ(made, 3u);
}

TEST(Structure, PulverizeTakesOutWhatAChargeCutLooseAndLeavesTheRest) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables rb(w);
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.0f;
    const uint32_t id = rb.add(floorFrame(1.4f), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    ASSERT_NE(id, 0u);
    for (int i = 0; i < 10; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    const size_t before = rb.bodyCount(id);
    // A charge half way up one column, reaching its foot and its head:
    // the shaft comes loose and goes to dust.
    const glm::vec3 at(-3.5f, 1.5f, -3.5f);
    ASSERT_GT(rb.blast(at, 2500.0f, 1.6f), 0u);
    const size_t loose = rb.bodyCount(id);
    EXPECT_GT(loose, before) << "the column broke";
    std::vector<glm::vec3> dust;
    const size_t gone = rb.pulverize(at, 0.65f, 2, &dust);
    EXPECT_GT(gone, 0u);
    EXPECT_EQ(dust.size(), gone);
    for (const glm::vec3& d : dust) EXPECT_LT(glm::length(d - at), 0.65f);
    EXPECT_EQ(rb.bodyCount(id), loose - gone);
    // Nothing held is taken, nor anything far away: the other columns and the slab stand.
    EXPECT_EQ(rb.pulverize(glm::vec3(3.5f, 1.5f, 3.5f), 0.65f), 0u) << "an untouched column is held, not loose";
    size_t held = 0;
    const khy::RigidFracture* f = rb.fracture(id);
    for (uint32_t c = 0; c < f->chunks.size(); ++c) held += rb.anchored(id, c);
    EXPECT_GT(held, 0u);
}

namespace {

// A 2 m glass pane standing on the ground (its bottom pieces held).
uint32_t pane(khy::RigidBreakables& rb, float breakThrough) {
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("glass", mats[0]);
    khy::StructurePart p;
    p.centre = glm::vec3(0.0f, 1.0f, 0.0f);
    p.size = glm::vec3(2.0f, 2.0f, 0.06f);
    p.chunk = 0.2f;
    khy::StructureOptions so;
    so.cell = 0.03f;
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.0f;
    o.breakThrough = breakThrough;
    return rb.add(khy::makeStructure({ p }, mats, so), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
}

} // namespace

TEST(Structure, WhatBreaksAPaneGoesOnThroughIt) {
    float beyond[2] = { 0.0f, 0.0f };
    for (int on = 0; on < 2; ++on) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidBreakables rb(w);
        ASSERT_NE(pane(rb, on ? 0.7f : 0.0f), 0u);
        // A 20 kg ball at 12 m/s into the middle of it.
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.radius = 0.2f;
        b.mass = 20.0f;
        b.position = glm::vec3(0.0f, 1.0f, 1.5f);
        b.velocity = glm::vec3(0.0f, 0.0f, -12.0f);
        const auto ball = w.add(b);
        for (int i = 0; i < 40; ++i) {
            w.step(1.0f / 60.0f);
            rb.step(1.0f / 60.0f, w.takeContacts());
        }
        beyond[on] = -w.position(ball).z;
    }
    std::printf("[ through ] ball ends %.2f m past the pane bouncing, %.2f m going through\n", double(beyond[0]), double(beyond[1]));
    // Without it the step bounces the ball back off the pane it has just
    // broken; with it, it pushes on into the hole (the pieces still held
    // round it and the shards slow it down: glass this thick stops a 20 kg
    // ball at 12 m/s within a few cm; a car dices a shop window instead,
    // RigidBreakables::shatter).
    EXPECT_LT(beyond[0], -0.3f) << "bounced back";
    EXPECT_GT(beyond[1], 0.0f) << "went into the pane's plane and past it";
    EXPECT_GT(beyond[1] - beyond[0], 0.5f);
}

TEST(Structure, ShatterDicesAPaneAndLetsGoOfAllOfIt) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables rb(w);
    const uint32_t id = pane(rb, 0.0f);
    ASSERT_NE(id, 0u);
    const size_t pieces = rb.fracture(id)->chunks.size();
    ASSERT_GT(pieces, 4u);
    EXPECT_TRUE(rb.anchored(id, 0) || rb.bodyCount(id) == 1u);
    EXPECT_EQ(rb.shatter(id, glm::vec3(0.0f, 0.0f, -1.0f), 2.0f), pieces);
    EXPECT_EQ(rb.bodyCount(id), pieces);
    for (uint32_t c = 0; c < pieces; ++c) EXPECT_FALSE(rb.anchored(id, c));
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    // It fell out of its frame: nothing of it is up where the top was.
    float top = 0.0f;
    for (uint32_t c = 0; c < pieces; ++c)
        if (rb.chunkPresent(id, c)) top = std::max(top, glm::vec3(rb.chunkTransform(id, c) * glm::vec4(rb.fracture(id)->chunks[c].centre, 1.0f)).y);
    EXPECT_LT(top, 1.2f);
}

// Flat outside faces are merged into rectangles: the same surface (area,
// facing) in far fewer triangles than two per voxel face.
TEST(Structure, FlatFacesAreMergedIntoFewTrianglesWithTheSameSurface) {
    auto surface = [](const khy::RigidFracture& f, size_t* tris, glm::vec3* facing) {
        float area = 0.0f;
        *tris = 0;
        *facing = glm::vec3(0.0f);
        for (const khy::RigidFracture::Chunk& c : f.chunks)
            for (size_t t = 0; t + 2 < c.outerFaces.size(); t += 3) {
                const glm::vec3 n = glm::cross(c.outerFaces[t + 1] - c.outerFaces[t], c.outerFaces[t + 2] - c.outerFaces[t]);
                area += 0.5f * glm::length(n);
                *facing += glm::abs(n) * 0.5f;
                ++*tris;
            }
        return area;
    };
    for (float chunk : { 0.0f, 0.5f }) {
        khy::StructurePart p;
        p.size = glm::vec3(2.0f, 1.0f, 0.3f);
        p.chunk = chunk;
        p.seed = 4;
        khy::StructureOptions merged, plain;
        plain.mergeFaces = false;
        size_t tm = 0, tp = 0;
        glm::vec3 fm(0.0f), fp(0.0f);
        const float am = surface(khy::makeStructure({ p }, { mat("stone") }, merged), &tm, &fm);
        const float ap = surface(khy::makeStructure({ p }, { mat("stone") }, plain), &tp, &fp);
        EXPECT_NEAR(am, ap, 1e-3f * ap) << "chunk " << chunk;
        EXPECT_NEAR(glm::length(fm - fp), 0.0f, 1e-3f * ap) << "chunk " << chunk;
        std::printf("chunk %.1f: %zu triangles merged, %zu plain\n", double(chunk), tm, tp);
        if (chunk == 0.0f) {
            // A part left whole is its box, never voxels, so merged or not it is two triangles a side.
            EXPECT_EQ(tm, 12u) << "one box: two triangles a side";
            EXPECT_EQ(tp, 12u) << "whole, unmerged: still its box";
        } else {
            EXPECT_LT(tm * 2, tp) << "chunk " << chunk;
        }
    }
}

namespace {

// The floor frame of PulverizeTakesOut..., standing and settled.
uint32_t settledFrame(khy::RigidWorld& w, khy::RigidBreakables& rb) {
    ground(w);
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.0f;
    const uint32_t id = rb.add(floorFrame(1.4f), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    for (int i = 0; i < 10; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    return id;
}

} // namespace

// Charges set off together break what they would one by one, but the
// frame (one body) is split once, not once per charge.
TEST(Structure, ChargesTogetherBreakTheSameAndSplitTheFrameOnce) {
    const std::vector<glm::vec3> at = { { -3.5f, 1.5f, -3.5f }, { 3.5f, 1.5f, -3.5f }, { -3.5f, 1.5f, 3.5f } };
    size_t brokeOne = 0, splitsOne = 0, bodiesOne = 0;
    {
        khy::RigidWorld w(single());
        khy::RigidBreakables rb(w);
        const uint32_t id = settledFrame(w, rb);
        ASSERT_NE(id, 0u);
        for (const glm::vec3& a : at) brokeOne += rb.blast(a, 2500.0f, 1.6f);
        splitsOne = rb.splitsLastStep();
        bodiesOne = rb.bodyCount(id);
    }
    khy::RigidWorld w(single());
    khy::RigidBreakables rb(w);
    const uint32_t id = settledFrame(w, rb);
    std::vector<khy::RigidBreakables::Blast> blasts;
    blasts.reserve(at.size());
    for (const glm::vec3& a : at) blasts.push_back({ a, 2500.0f, 1.6f, 0.0f });
    const size_t broke = rb.blast(blasts);
    EXPECT_EQ(broke, brokeOne);
    EXPECT_EQ(rb.bodyCount(id), bodiesOne) << "the same pieces came apart";
    EXPECT_GT(splitsOne, rb.splitsLastStep()) << "one by one: the frame is rebuilt after each";
    EXPECT_GT(broke, 0u);
}

// A charge at a column's foot can take the held foot too (evenHeld).
TEST(Structure, PulverizeEvenHeldTakesTheFootOut) {
    khy::RigidWorld w(single());
    khy::RigidBreakables rb(w);
    const uint32_t id = settledFrame(w, rb);
    ASSERT_NE(id, 0u);
    const glm::vec3 foot(-3.5f, 0.3f, -3.5f);
    // Every joint of the pieces at the foot goes (a cutting charge).
    const khy::RigidFracture* f = rb.fracture(id);
    std::vector<std::pair<uint32_t, uint32_t>> cut;
    std::vector<uint32_t> footPieces;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        if (glm::length(centre - foot) > 0.6f) continue;
        footPieces.push_back(c);
        for (uint32_t k : f->bondsOfChunk[c]) cut.emplace_back(f->bonds[k].a, f->bonds[k].b);
    }
    ASSERT_FALSE(footPieces.empty());
    bool held = false;
    for (uint32_t c : footPieces) held = held || rb.anchored(id, c);
    ASSERT_TRUE(held) << "the foot stands on the ground";
    rb.applyBrokenBorders(id, cut);
    EXPECT_EQ(rb.pulverize(foot, 0.6f, 2), [&] {
        size_t loose = 0;
        for (uint32_t c : footPieces) loose += rb.chunkPresent(id, c) && !rb.anchored(id, c);
        return loose;
    }()) << "without evenHeld only what is loose goes";
    for (uint32_t c : footPieces) {
        if (rb.chunkPresent(id, c)) {
            EXPECT_TRUE(rb.anchored(id, c));
        }
    }
    EXPECT_GT(rb.pulverize(foot, 0.6f, 2, nullptr, true), 0u);
    for (uint32_t c : footPieces) EXPECT_FALSE(rb.chunkPresent(id, c)) << "the foot is gone";
}

// A breakable rebuilt after a split reuses its pieces' hulls: the same
// compound added again is the same shape (mass) and builds no new hull.
TEST(Structure, ACompoundBuiltAgainReusesItsPartsHulls) {
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Compound;
    d.mass = 0.0f;
    for (int i = 0; i < 3; ++i) {
        std::vector<glm::vec3> box;
        box.reserve(static_cast<size_t>(8));
        for (int k = 0; k < 8; ++k) box.push_back(glm::vec3(float(i) + float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1)) * 0.5f);
        d.parts.push_back(box);
    }
    const auto a = w.add(d);
    ASSERT_NE(a, khy::RigidWorld::kNoBody);
    EXPECT_EQ(w.partHullCount(), 3u);
    d.parts.pop_back(); // fewer pieces, as after a break
    d.position = glm::vec3(0.0f, 3.0f, 0.0f);
    const auto b = w.add(d);
    ASSERT_NE(b, khy::RigidWorld::kNoBody);
    EXPECT_EQ(w.partHullCount(), 3u) << "no new hulls";
    EXPECT_NEAR(w.mass(b), w.mass(a) * 2.0f / 3.0f, w.mass(a) * 1e-3f);
}

// CB soak 2026-11-26: a house of 1 300 pieces rebuilt after each sledge hit copied, hashed and compared every piece's
// points (~1 200 each) to find their hulls again, 4.7 ms, and kept every piece's points for good. By key
// (BodyDesc::partRefs + partKeys) the same compound is the same shape, and a key seen before builds no hull.
TEST(Structure, ACompoundByKeyIsTheSameShapeAndBuildsNoHullTwice) {
    khy::RigidWorld w(single());
    std::vector<std::vector<glm::vec3>> boxes;
    for (int i = 0; i < 3; ++i) {
        std::vector<glm::vec3> box;
        box.reserve(8);
        for (int k = 0; k < 8; ++k) box.push_back(glm::vec3(float(i) + float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1)) * 0.5f);
        boxes.push_back(box);
    }
    khy::RigidWorld::BodyDesc byPoints;
    byPoints.shape = khy::RigidWorld::Shape::Compound;
    byPoints.parts = boxes;
    khy::RigidWorld::BodyDesc byKey;
    byKey.shape = khy::RigidWorld::Shape::Compound;
    for (size_t i = 0; i < boxes.size(); ++i) {
        byKey.partRefs.push_back(&boxes[i]);
        byKey.partKeys.push_back(100 + i);
    }
    const auto a = w.add(byPoints);
    byKey.position = glm::vec3(0.0f, 3.0f, 0.0f);
    const auto b = w.add(byKey);
    ASSERT_NE(a, khy::RigidWorld::kNoBody);
    ASSERT_NE(b, khy::RigidWorld::kNoBody);
    EXPECT_NEAR(w.mass(b), w.mass(a), w.mass(a) * 1e-4f) << "the same shape either way";
    const size_t hulls = w.partHullCount();
    byKey.partRefs.pop_back(); // fewer pieces, as after a break
    byKey.partKeys.pop_back();
    byKey.position = glm::vec3(0.0f, 6.0f, 0.0f);
    const auto c = w.add(byKey);
    ASSERT_NE(c, khy::RigidWorld::kNoBody);
    EXPECT_EQ(w.partHullCount(), hulls) << "no new hulls";
    EXPECT_NEAR(w.mass(c), w.mass(a) * 2.0f / 3.0f, w.mass(a) * 1e-3f);
    // Keys and pointers that don't match: refused, not a crash.
    byKey.partKeys.pop_back();
    EXPECT_EQ(w.add(byKey), khy::RigidWorld::kNoBody);
}

namespace {

// A brick wall, 1.2 x 1.2 x 0.24 m in pieces ~0.3 m, standing on the ground.
uint32_t brickWall(khy::ScriptBreakables& sb, const glm::vec3& at = glm::vec3(0.0f)) {
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("brick", mats[0]);
    khy::StructurePart p;
    p.centre = glm::vec3(0.0f, 0.6f, 0.0f);
    p.size = glm::vec3(1.2f, 1.2f, 0.24f);
    p.chunk = 0.3f;
    p.seed = 9;
    khy::StructureOptions so;
    so.cell = 0.04f;
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    o.armAfterSeconds = 0.0f;
    khy::RigidFracture f = khy::makeStructure({ p }, mats, so);
    std::vector<glm::vec3> colors(f.chunks.size(), glm::vec3(0.6f, 0.3f, 0.2f));
    return sb.makeStructure(std::move(f), at, o, std::move(colors), "test");
}

float volumeOf(const khy::RigidBreakables& rb, uint32_t id) {
    const khy::RigidFracture* f = rb.fracture(id);
    float v = 0.0f;
    for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
        if (rb.chunkPresent(id, c)) v += f->chunks[c].volume;
    return v;
}

} // namespace

// A piece crumbles into smaller pieces cut from its own shape, where it
// was, and the wall goes on without it.
TEST(Structure, APieceCrumblesIntoSmallerPiecesOfItsShape) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    const uint32_t wall = brickWall(sb);
    ASSERT_NE(wall, 0u);
    khy::RigidBreakables& rb = sb.rigid();
    // A piece in the middle of the wall.
    const khy::RigidFracture* f = rb.fracture(wall);
    uint32_t mid = 0;
    float best = 1e9f;
    for (uint32_t c = 0; c < f->chunks.size(); ++c) {
        const float d = glm::length(f->chunks[c].centre - glm::vec3(0.0f, 0.6f, 0.0f));
        if (d < best) {
            best = d;
            mid = c;
        }
    }
    const float pieceVolume = f->chunks[mid].volume;
    const glm::vec3 where = glm::vec3(rb.chunkTransform(wall, mid) * glm::vec4(f->chunks[mid].centre, 1.0f));
    const float wallBefore = volumeOf(rb, wall);
    const uint32_t crumbs = sb.crumble(wall, mid, 0.08f, 1.0f);
    ASSERT_NE(crumbs, 0u);
    EXPECT_FALSE(rb.chunkPresent(wall, mid)) << "the piece is gone from the wall";
    EXPECT_NEAR(volumeOf(rb, wall), wallBefore - pieceVolume, 1e-4f);
    const khy::RigidFracture* g = rb.fracture(crumbs);
    ASSERT_NE(g, nullptr);
    EXPECT_GE(g->chunks.size(), 4u) << "smaller pieces";
    EXPECT_EQ(rb.bodyCount(crumbs), g->chunks.size()) << "each loose on its own";
    // Their volume is the piece's (the voxels hug its shape), and they sit where it was.
    EXPECT_NEAR(volumeOf(rb, crumbs), pieceVolume, 0.3f * pieceVolume);
    glm::vec3 centre(0.0f);
    float vol = 0.0f;
    for (uint32_t c = 0; c < g->chunks.size(); ++c) {
        const float v = g->chunks[c].volume;
        centre += glm::vec3(rb.chunkTransform(crumbs, c) * glm::vec4(g->chunks[c].centre, 1.0f)) * v;
        vol += v;
        // Thrown out from the middle (spread 1 m/s).
        const glm::vec3 out = glm::vec3(rb.chunkTransform(crumbs, c) * glm::vec4(g->chunks[c].centre, 1.0f)) - where;
        if (glm::length(out) > 0.02f) {
            EXPECT_GT(glm::dot(w.velocity(rb.bodyOf(crumbs, c)), out), 0.0f);
        }
    }
    EXPECT_LT(glm::length(centre / vol - where), 0.03f);
    EXPECT_EQ(rb.fracture(crumbs)->materials.size(), 1u);
    EXPECT_EQ(rb.fracture(crumbs)->materials[0].name, "brick");
    // Too small to cut again into pieces that big.
    EXPECT_EQ(sb.crumble(crumbs, 0, 0.25f), 0u);
}

// A loose piece that lands hard crumbles by itself (crumbleSpeed); once
// its last pieces are gone, so is the object they made.
TEST(Structure, ALooseLumpLandingHardCrumblesByItself) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    sb.crumbleSpeed = 6.0f;
    sb.crumbleSmallest = 0.05f;
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("stone", mats[0]);
    khy::StructurePart p;
    p.size = glm::vec3(0.4f);
    p.chunk = 0.0f; // one lump
    khy::StructureOptions so;
    so.cell = 0.05f;
    khy::RigidBreakables::Options o;
    o.armAfterSeconds = 0.0f;
    khy::RigidFracture f = khy::makeStructure({ p }, mats, so);
    const uint32_t lump = sb.makeStructure(std::move(f), glm::vec3(0.0f, 4.0f, 0.0f), o, { glm::vec3(0.5f) }, "test");
    ASSERT_NE(lump, 0u);
    const size_t before = sb.count();
    for (int i = 0; i < 90; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    EXPECT_FALSE(sb.rigid().chunkPresent(lump, 0)) << "it broke up on landing (~8.8 m/s from 4 m)";
    EXPECT_EQ(sb.count(), before + 1) << "into one object of crumbs";
    // A soft landing (from 0.5 m, ~3 m/s) leaves it whole.
    khy::RigidFracture f2 = khy::makeStructure({ p }, mats, so);
    const uint32_t soft = sb.makeStructure(std::move(f2), glm::vec3(3.0f, 0.7f, 0.0f), o, { glm::vec3(0.5f) }, "test");
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        sb.update(1.0f / 60.0f, w.takeContacts());
    }
    EXPECT_TRUE(sb.rigid().chunkPresent(soft, 0));
    // Crumbs gone, crumb object gone.
    sb.rigid().maxDebris = 0;
    sb.rigid().pulverize(glm::vec3(0.0f), 10.0f, 1);
    sb.update(1.0f / 60.0f, w.takeContacts());
    EXPECT_EQ(sb.count(), before + 1) << "the crumbs' object went with its last piece (the soft lump's stays)";
}

// The hull a crumb is drawn as: closed, facing out, the box's own volume.
TEST(Structure, AConvexHullOfABoxIsItsSixFacesFacingOut) {
    khy::RigidWorld w(single()); // Jolt set up
    std::vector<glm::vec3> pts;
    pts.reserve(static_cast<size_t>(8));
    for (int i = 0; i < 8; ++i) pts.push_back(glm::vec3(i & 1 ? 0.5f : -0.5f, i & 2 ? 0.25f : -0.25f, i & 4 ? 1.0f : -1.0f));
    pts.push_back(glm::vec3(0.1f, 0.0f, 0.2f)); // inside: left out
    const std::vector<glm::vec3> tris = khy::convexHullTriangles(pts, 1e-4f);
    ASSERT_EQ(tris.size() % 3, 0u);
    EXPECT_EQ(tris.size() / 3, 12u) << "two triangles a face";
    float volume = 0.0f;
    for (size_t t = 0; t < tris.size(); t += 3) {
        const glm::vec3 n = glm::cross(tris[t + 1] - tris[t], tris[t + 2] - tris[t]);
        EXPECT_GT(glm::dot(n, (tris[t] + tris[t + 1] + tris[t + 2]) / 3.0f), 0.0f) << "faces out";
        volume += glm::dot(tris[t], glm::cross(tris[t + 1], tris[t + 2])) / 6.0f;
    }
    EXPECT_NEAR(volume, 1.0f * 0.5f * 2.0f, 1e-4f);
    EXPECT_TRUE(khy::convexHullTriangles({ glm::vec3(0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f) }, 1e-4f).empty()) << "flat: no hull";
}

// Taking many pieces at once splits the wall once and leaves the same
// wall as taking them one by one.
TEST(Structure, TakingPiecesTogetherLeavesTheSameWallAsOneByOne) {
    khy::RigidWorld w1(single()), w2(single());
    ground(w1);
    ground(w2);
    khy::ScriptBreakables a(w1), b(w2);
    const uint32_t wa = brickWall(a), wb = brickWall(b);
    ASSERT_NE(wa, 0u);
    ASSERT_NE(wb, 0u);
    const khy::RigidFracture* f = a.rigid().fracture(wa);
    std::vector<uint32_t> take;
    for (uint32_t c = 0; c < f->chunks.size() && take.size() < 6; ++c)
        if (std::fabs(f->chunks[c].centre.x) < 0.6f && f->chunks[c].centre.y > 0.3f) take.push_back(c);
    ASSERT_GE(take.size(), 3u);
    EXPECT_EQ(a.rigid().takeChunks(wa, take), take.size());
    for (uint32_t c : take) EXPECT_TRUE(b.rigid().takeChunk(wb, c));
    EXPECT_NEAR(volumeOf(a.rigid(), wa), volumeOf(b.rigid(), wb), 1e-5f);
    EXPECT_EQ(a.rigid().bodyCount(wa), b.rigid().bodyCount(wb));
    for (uint32_t c : take) EXPECT_FALSE(a.rigid().chunkPresent(wa, c));
    EXPECT_EQ(a.rigid().takeChunks(wa, take), 0u) << "gone already";
}

// Drawing: the second call with nothing moved says so (nothing to send to
// the GPU) and hands out the same triangles; a piece taken changes them.
TEST(Structure, MeshesAreOnlyNewWhenSomethingChanged) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    const uint32_t wall = brickWall(sb);
    ASSERT_NE(wall, 0u);
    std::vector<khy::Vertex> v1, v2, g;
    std::vector<uint32_t> i1, i2, gi;
    EXPECT_TRUE(sb.appendMeshes(v1, i1, g, gi));
    EXPECT_FALSE(sb.appendMeshes(v2, i2, g, gi));
    ASSERT_EQ(v1.size(), v2.size());
    EXPECT_EQ(i1, i2);
    for (size_t k = 0; k < v1.size(); ++k) ASSERT_EQ(v1[k].position, v2[k].position);
    ASSERT_TRUE(sb.rigid().takeChunk(wall, 0));
    v2.clear();
    i2.clear();
    EXPECT_TRUE(sb.appendMeshes(v2, i2, g, gi));
    EXPECT_NE(v1.size(), v2.size());
    sb.clear();
    v2.clear();
    i2.clear();
    EXPECT_TRUE(sb.appendMeshes(v2, i2, g, gi)) << "cleared: the empty lists are new too";
    EXPECT_TRUE(v2.empty());
}

// CB soak 2026-11-26: every frame looked at all 3 700 pieces of the houses for a few loose stones (1.5-2 ms in the
// cloud). A breakable with nothing awake and the same version, and a standing piece of one, are now skipped. The
// skip must not miss a change: a hit on one wall and a piece taken out of the other still come out, and only theirs.
TEST(Structure, StillWallsArentLookedAtAgainButTheirChangesStillShow) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ScriptBreakables sb(w);
    const uint32_t a = brickWall(sb), b = brickWall(sb, glm::vec3(5.0f, 0.0f, 0.0f));
    ASSERT_TRUE(a && b);
    std::vector<khy::ScriptBreakables::BucketChange> changed;
    std::map<uint64_t, size_t> shown;
    auto take = [&] { // breakable -> buckets that changed
        if (sb.meshBuckets(changed)) shown.clear();
        std::map<uint32_t, int> of;
        for (const auto& c : changed) {
            ++of[uint32_t(c.key >> 32)];
            if (!c.verts || c.verts->empty()) shown.erase(c.key);
            else shown[c.key] = c.verts->size();
        }
        return of;
    };
    auto total = [&] {
        size_t n = 0;
        for (const auto& [k, v] : shown) n += v;
        return n;
    };
    auto settle = [&] {
        for (int i = 0; i < 240; ++i) {
            w.step(1.0f / 60.0f);
            sb.update(1.0f / 60.0f, w.takeContacts());
            take();
        }
    };
    take();
    settle();
    const size_t whole = total();
    EXPECT_GT(whole, 0u);
    EXPECT_TRUE(take().empty()) << "all still: nothing to send";
    // A sledge's hit on wall a: a's buckets change, b's don't.
    const khy::RigidBreakables::CrackHit hit = sb.rigid().crackHit(glm::vec3(0.0f, 0.6f, -0.12f), glm::vec3(0.0f, 0.0f, 1.0f), 5e5f, 0.5f);
    ASSERT_EQ(hit.object, a);
    auto afterHit = take();
    EXPECT_GT(afterHit[a], 0);
    EXPECT_EQ(afterHit.count(b), 0u) << "the other wall is not sent again";
    settle();
    // A piece taken out of b: only b's.
    const size_t before = total();
    ASSERT_TRUE(sb.rigid().takeChunk(b, 0));
    auto afterTake = take();
    EXPECT_GT(afterTake[b], 0);
    EXPECT_EQ(afterTake.count(a), 0u);
    EXPECT_NE(total(), before) << "the piece is gone, its neighbours' broken faces showing";
}

namespace {

// A steel beam sticking out 3 m from a steel post held by the ground (task 27): cut into pieces along it so it can
// bend between them.
khy::RigidFracture cantilever(std::vector<uint32_t>& beam) {
    std::vector<khy::StructurePart> parts;
    khy::StructurePart post;
    post.size = glm::vec3(0.3f, 2.0f, 0.3f);
    post.centre = glm::vec3(0.0f, 1.0f, 0.0f);
    post.anchor = true;
    parts.push_back(post);
    khy::StructurePart b;
    b.size = glm::vec3(3.0f, 0.25f, 0.25f);
    b.centre = glm::vec3(1.65f, 1.85f, 0.0f);
    b.chunk = 0.25f; // pieces about as long as the beam is thick: places to bend every 25 cm or so
    b.seed = 5;
    parts.push_back(b);
    khy::StructureOptions so;
    so.maxPiecesPerPart = 24;
    so.bend = true;
    khy::RigidFracture f = khy::makeStructure(parts, { mat("steel") }, so);
    for (uint32_t c = 0; c < f.chunks.size(); ++c)
        if (f.chunks[c].centre.x > 0.3f) beam.push_back(c);
    return f;
}

// Where the beam's far end is now (the piece furthest out).
glm::vec3 tipOf(const khy::RigidBreakables& br, khy::RigidBreakables::ObjectId id, const std::vector<uint32_t>& beam) {
    uint32_t far = beam.front();
    for (uint32_t c : beam)
        if (br.fracture(id)->chunks[c].centre.x > br.fracture(id)->chunks[far].centre.x) far = c;
    return glm::vec3(br.chunkTransform(id, far) * glm::vec4(br.fracture(id)->chunks[far].centre, 1.0f));
}

} // namespace

TEST(Structure, SteelBendsWhereItIsHitAndHoldsThenGivesWhenBentFar) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    std::vector<uint32_t> beam;
    khy::RigidFracture f = cantilever(beam);
    ASSERT_GT(beam.size(), 3u) << "the beam is in pieces it can bend between";
    const auto id = br.add(std::move(f), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), structural());
    run(w, br, 120);
    const glm::vec3 rest = tipOf(br, id, beam);
    EXPECT_NEAR(rest.y, 1.85f, 0.02f) << "it carries its own weight, straight";
    EXPECT_EQ(br.bends(id).holding, 0u);

    // A light blow (a bat) does nothing to steel.
    br.strike(id, glm::vec3(1.0f, 1.85f, 0.0f), glm::vec3(0.0f, -50.0f, 0.0f), 0.3f);
    run(w, br, 60);
    EXPECT_EQ(br.bends(id).holding, 0u);
    EXPECT_NEAR(tipOf(br, id, beam).y, 1.85f, 0.02f);

    // A big one (a wrecking ball) down on it near the post: it bends there, and the beam holds on, kinked.
    br.strike(id, glm::vec3(0.6f, 1.85f, 0.0f), glm::vec3(0.0f, -10000.0f, 0.0f), 0.3f);
    run(w, br, 180);
    const khy::RigidBreakables::Bends bent = br.bends(id);
    EXPECT_GT(bent.holding, 0u) << "bent, not broken";
    EXPECT_EQ(bent.gave, 0u);
    const glm::vec3 kinked = tipOf(br, id, beam);
    run(w, br, 120);
    EXPECT_NEAR(tipOf(br, id, beam).y, kinked.y, 0.02f) << "and stays bent: it does not spring back or flap";
    EXPECT_LT(kinked.y, rest.y - 0.1f) << "the end sags: it is bent";
    EXPECT_GT(kinked.y, 0.6f) << "but it still sticks out, held at the bend";
    EXPECT_GT(bent.most, 3.0f);
    EXPECT_LT(bent.most, 55.0f);
    std::printf("[ steel   ] bent %.1f deg at %zu place(s); the end went from %.2f m to %.2f m up\n", double(bent.most), bent.holding,
                double(rest.y), double(kinked.y));

    // Hit again and again: it bends further until it gives, and the end comes down.
    for (int i = 0; i < 12 && br.bends(id).gave == 0; ++i) {
        br.strike(id, glm::vec3(1.5f, tipOf(br, id, beam).y * 0.5f + 0.9f, 0.0f), glm::vec3(0.0f, -15000.0f, 0.0f), 0.4f);
        run(w, br, 60);
    }
    EXPECT_GT(br.bends(id).gave, 0u) << "bent past bendGive, it gave";
    run(w, br, 180);
    EXPECT_LT(tipOf(br, id, beam).y, 0.5f) << "and the end lies on the ground";
}


// The bonds between parts are kept for the next build of the same structure (G376: CB's base walls found them again
// at every start): a build that takes them from the keep has exactly the bonds of the one that found them.
TEST(Structure, BondsBetweenPartsKeptForTheNextBuildAreTheSameBonds) {
    // Somewhere no earlier run built it, so the first build finds its bonds itself.
    std::random_device rd;
    const glm::vec3 at(float(rd() % 100000) * 0.01f, 0.0f, float(rd() % 100000) * 0.01f);
    std::vector<khy::StructurePart> parts;
    khy::StructurePart col;
    col.size = glm::vec3(0.5f, 3.0f, 0.5f);
    col.chunk = 0.3f;
    col.centre = at + glm::vec3(-1.5f, 1.5f, 0.0f);
    col.seed = 1;
    parts.push_back(col);
    col.centre = at + glm::vec3(1.5f, 1.5f, 0.0f);
    col.seed = 2;
    parts.push_back(col);
    khy::StructurePart slab;
    slab.size = glm::vec3(4.0f, 0.3f, 1.2f);
    slab.centre = at + glm::vec3(0.0f, 3.15f, 0.0f);
    slab.chunk = 0.6f;
    slab.seed = 3;
    parts.push_back(slab);
    khy::StructurePart brace; // turned, and joined to the left column
    brace.size = glm::vec3(1.0f, 0.2f, 0.2f);
    brace.centre = at + glm::vec3(-0.9f, 2.6f, 0.0f);
    brace.rotation = glm::quat(glm::radians(glm::vec3(0.0f, 0.0f, 30.0f)));
    brace.joins = { 0 };
    parts.push_back(brace);
    const khy::RigidFracture found = khy::makeStructure(parts, { mat("stone") });
    const khy::RigidFracture kept = khy::makeStructure(parts, { mat("stone") });
    ASSERT_GT(found.bonds.size(), 20u);
    ASSERT_EQ(kept.bonds.size(), found.bonds.size());
    int between = 0;
    for (size_t k = 0; k < found.bonds.size(); ++k) {
        const auto& x = found.bonds[k];
        const auto& y = kept.bonds[k];
        EXPECT_EQ(x.a, y.a);
        EXPECT_EQ(x.b, y.b);
        EXPECT_EQ(x.area, y.area);
        EXPECT_EQ(x.centre, y.centre);
        EXPECT_EQ(x.normal, y.normal);
        EXPECT_EQ(x.health, y.health);
        between += found.partOfChunk[x.a] != found.partOfChunk[x.b];
    }
    EXPECT_GT(between, 3); // slab on both columns, the brace's join
}

// G710 (Kees: "Application not responding" near town 1): a garden's fence boards were handed in turned (rails turned a
// quarter round against the posts), and parts turned differently were bonded by every piece's outer faces against every
// other's: 30 garden parts took 172-194 s on the main thread. The search now only looks at faces whose boxes meet. The
// same fence built square-on (the face grid) must give bonds between the same parts, and the turned one bonds quickly.
TEST(Structure, ThirtyTurnedFenceBoardsBondInMillisecondsBetweenTheSamePartsAsSquareOn) {
    std::random_device rd;
    auto fence = [](const glm::vec3& at, bool turned) {
        std::vector<khy::StructurePart> parts;
        for (int k = 0; k < 10; ++k) { // posts, square to the world
            khy::StructurePart post;
            post.size = glm::vec3(0.2f, 1.2f, 0.2f);
            post.centre = at + glm::vec3(float(k), 0.6f, 0.0f);
            post.chunk = 0.15f;
            post.seed = uint32_t(1 + k);
            parts.push_back(post);
        }
        auto rail = [&](float x, float y, float z, uint32_t seed) {
            khy::StructurePart r;
            r.chunk = 0.15f;
            r.seed = seed;
            r.centre = at + glm::vec3(x, y, z);
            if (turned) { // a board along its own z, turned a quarter round to run along x
                r.size = glm::vec3(0.02f, 0.1f, 0.9f);
                r.rotation = glm::quat(glm::vec3(0.0f, glm::half_pi<float>(), 0.0f));
            } else {
                r.size = glm::vec3(0.9f, 0.1f, 0.02f);
            }
            parts.push_back(r);
        };
        for (int k = 0; k < 9; ++k) { // two rails on the front of every gap, 5 cm of each end on a post's face, 10 cm apart
            rail(float(k) + 0.5f, 0.9f, 0.11f, uint32_t(100 + k));
            rail(float(k) + 0.5f, 0.3f, 0.11f, uint32_t(200 + k));
        }
        rail(0.5f, 0.9f, -0.11f, 300u); // and two on the back of the first
        rail(0.5f, 0.3f, -0.11f, 301u);
        return parts;
    };
    auto between = [](const khy::RigidFracture& f) {
        std::set<std::pair<uint32_t, uint32_t>> pairs;
        for (const auto& b : f.bonds) {
            const uint32_t pa = f.partOfChunk[b.a], pb = f.partOfChunk[b.b];
            if (pa != pb) pairs.insert({ std::min(pa, pb), std::max(pa, pb) });
        }
        return pairs;
    };
    // Somewhere no earlier run built it (bonds are kept for the same parts in the same places); the first build of each
    // cuts the boards into pieces, kept, so the timed build below is the bonding.
    auto somewhere = [&] { return glm::vec3(float(rd() % 100000) * 0.01f, 0.0f, float(rd() % 100000) * 0.01f); };
    const std::vector<khy::StructurePart> warmTurned = fence(somewhere(), true), warmSquare = fence(somewhere(), false);
    ASSERT_EQ(warmTurned.size(), 30u);
    (void)khy::makeStructure(warmTurned, { mat("wood") });
    (void)khy::makeStructure(warmSquare, { mat("wood") });
    // Timed as the fastest of 3 builds, each somewhere new (so its bonds are found, not kept), and the limit loosened by
    // how loaded this machine is just after (TimingBudget.h: it failed once in 6 parallel shards at 50 ms, 36 ms alone).
    khy::RigidFracture turned;
    const double turnedMs = khy_test::fastestRun(3, [&] {
        const std::vector<khy::StructurePart> parts = fence(somewhere(), true);
        const auto t0 = std::chrono::steady_clock::now();
        turned = khy::makeStructure(parts, { mat("wood") });
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    });
    const double slow = khy_test::machineSlownessNow(khy_test::kReferenceLoopMs); // under the same load, just after
    const std::vector<khy::StructurePart> squareParts = fence(somewhere(), false);
    const auto t1 = std::chrono::steady_clock::now();
    const khy::RigidFracture square = khy::makeStructure(squareParts, { mat("wood") });
    const double squareMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    const auto turnedPairs = between(turned), squarePairs = between(square);
    const double limit = khy_test::timingLimitMs(50.0) * slow;
    std::printf("[ G710 ] 30 fence boards: turned %.1f ms (%zu pieces, %zu part pairs bonded), square-on %.1f ms (%zu part pairs); limit %.0f ms (machine %.1fx)\n",
                turnedMs, turned.chunks.size(), turnedPairs.size(), squareMs, squarePairs.size(), limit, slow);
    EXPECT_EQ(turnedPairs.size(), 40u) << "every rail end on its post: 20 rails x 2 ends";
    EXPECT_EQ(turnedPairs, squarePairs) << "turned or square-on, the same parts are bonded";
    EXPECT_LT(turnedMs, limit) << "30 turned boards bond in milliseconds (were minutes in a town 1 garden)";
}

// G710: a turned part's outside is merged into rectangles square to its own axes, as a square-on part's is to the
// world's (a turned 2 cm board cut at 1 cm kept every voxel face: one piece of 43 200 corners took 4.2 s to mesh).
// The same board turned 30 degrees has the same outside as square-on, turned.
TEST(Structure, ATurnedBoardsOutsideIsMergedLikeASquareOnOne) {
    khy::StructurePart board;
    board.size = glm::vec3(0.9f, 0.1f, 0.02f);
    board.centre = glm::vec3(3.0f, 1.0f, -2.0f);
    board.chunk = 0.15f;
    board.seed = 7;
    const khy::RigidFracture square = khy::makeStructure({ board }, { mat("wood") });
    board.rotation = glm::quat(glm::vec3(0.0f, glm::radians(30.0f), 0.0f));
    const khy::RigidFracture turned = khy::makeStructure({ board }, { mat("wood") });
    ASSERT_EQ(turned.chunks.size(), square.chunks.size());
    size_t corners = 0;
    for (size_t c = 0; c < square.chunks.size(); ++c) {
        const auto& s = square.chunks[c].outerFaces;
        const auto& t = turned.chunks[c].outerFaces;
        ASSERT_EQ(t.size(), s.size()) << "piece " << c;
        for (size_t k = 0; k < s.size(); ++k) {
            const glm::vec3 want = board.rotation * (s[k] - board.centre) + board.centre;
            EXPECT_LT(glm::length(t[k] - want), 1e-4f) << "piece " << c << " corner " << k;
        }
        corners += t.size();
    }
    // Unmerged, the board's outside alone is 2 triangles a 1 cm square: 2 x (90 x 10 + 90 x 2 + 10 x 2) squares.
    const size_t voxelFaces = 2 * 3 * 2 * (90 * 10 + 90 * 2 + 10 * 2);
    std::printf("[ G710 ] turned board: %zu outside corners in %zu pieces (unmerged about %zu)\n", corners, turned.chunks.size(), voxelFaces);
    EXPECT_LT(corners * 2, voxelFaces) << "merged into rectangles";
}

// A build says how much it took from the kept cuts (13 Dec f520: a first start's 92 ms tree cut and a later start's
// kept one were read as the profiler's cost): the first build of a new part cuts it, the next takes it kept.
TEST(Structure, ABuildSaysWhichPartsItTookFromTheKeptCuts) {
    std::random_device rd;
    khy::StructurePart p;
    p.size = glm::vec3(1.0f + float(rd() % 100000) * 1e-5f, 0.6f, 0.4f); // a size no earlier run cut
    p.chunk = 0.3f;
    p.seed = 9;
    const khy::RigidFracture first = khy::makeStructure({ p }, { mat("stone") });
    const khy::RigidFracture again = khy::makeStructure({ p }, { mat("stone") });
    EXPECT_EQ(first.partsKept, 0u);
    EXPECT_FALSE(first.bondsKept);
    EXPECT_EQ(again.partsKept, 1u);
    EXPECT_TRUE(again.bondsKept);
}

// A part that stays whole (chunk 0: a tree's crown) is its box, not voxels: one piece, its six faces as 12 triangles,
// its volume the box's, and built in milliseconds (KD f520, ea95a8fbd: a 4 x 5 x 4 m crown took 92 ms at a 10 cm cell).
TEST(Structure, APartThatStaysWholeIsItsBoxNotVoxels) {
    std::random_device rd;
    khy::StructurePart trunk;
    trunk.size = glm::vec3(0.4f, 3.0f, 0.4f);
    trunk.centre = glm::vec3(float(rd() % 10000) * 0.01f, 1.5f, 0.0f);
    trunk.chunk = 0.45f;
    trunk.seed = 5;
    khy::StructurePart crown;
    crown.size = glm::vec3(4.0f, 5.0f, 4.0f);
    crown.centre = trunk.centre + glm::vec3(0.0f, 1.5f + 2.5f, 0.0f);
    crown.chunk = 0.0f;
    crown.seed = 6;
    const auto t0 = std::chrono::steady_clock::now();
    const khy::RigidFracture f = khy::makeStructure({ trunk, crown }, { mat("wood"), mat("wood") });
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    size_t crownPieces = 0, crownTriangles = 0;
    float crownVolume = 0.0f;
    for (size_t c = 0; c < f.chunks.size(); ++c)
        if (f.partOfChunk[c] == 1) {
            ++crownPieces;
            crownTriangles += f.chunks[c].outerFaces.size() / 3;
            crownVolume += f.chunks[c].volume;
        }
    bool joined = false;
    for (const auto& b : f.bonds) joined = joined || (f.partOfChunk[b.a] != f.partOfChunk[b.b]);
    std::printf("[ whole part ] crown: %zu piece(s), %zu outside triangles, %.2f m3; tree built in %.1f ms\n", crownPieces,
                crownTriangles, double(crownVolume), ms);
    EXPECT_EQ(crownPieces, 1u);
    EXPECT_EQ(crownTriangles, 12u) << "its six faces";
    EXPECT_NEAR(crownVolume, 80.0f, 0.5f);
    EXPECT_TRUE(joined) << "the crown is bonded to the trunk it stands on";
    EXPECT_LT(ms, khy_test::timingLimitMs(40.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs));
}

// Two parts left whole, one on the other but shifted along so their faces overlap by a quarter: each face is two big
// triangles, no middle of one lies on the other, and the bond still comes out by the overlap (0.5 x 1 m).
TEST(Structure, TwoWholeBoxesHalfOverEachOtherAreBondedByTheirOverlap) {
    std::random_device rd;
    const glm::vec3 at(float(rd() % 100000) * 0.01f, 0.0f, 0.0f);
    khy::StructurePart a;
    a.size = glm::vec3(2.0f, 0.3f, 1.0f);
    a.centre = at + glm::vec3(0.0f, 0.15f, 0.0f);
    khy::StructurePart b = a;
    b.centre = at + glm::vec3(1.5f, 0.45f, 0.0f);
    const khy::RigidFracture f = khy::makeStructure({ a, b }, { mat("stone") });
    ASSERT_EQ(f.chunks.size(), 2u);
    ASSERT_EQ(f.bonds.size(), 1u);
    EXPECT_NEAR(f.bonds[0].area, 0.5f, 0.01f);
    EXPECT_NEAR(f.bonds[0].centre.x, at.x + 0.75f, 0.01f);
    EXPECT_NEAR(std::fabs(f.bonds[0].normal.y), 1.0f, 1e-4f);
}

// A part held by the world and left whole (CB's footings) keeps the voxel cut and its bonds (BUILD 24e0bcc6a: as boxes
// bonded by face overlap CB's houses came down less in the same smash); a loose one is its box.
TEST(Structure, AnAnchoredWholePartKeepsItsVoxelCut) {
    khy::StructurePart p;
    p.size = glm::vec3(0.6f, 0.3f, 0.6f);
    khy::StructureOptions plain;
    plain.mergeFaces = false;
    auto triangles = [&](const khy::StructurePart& part) {
        const khy::RigidFracture f = khy::makeStructure({ part }, { mat("stone") }, plain);
        size_t n = 0;
        for (const auto& c : f.chunks) n += c.outerFaces.size() / 3;
        EXPECT_EQ(f.chunks.size(), 1u);
        return n;
    };
    EXPECT_EQ(triangles(p), 12u) << "loose: its box";
    p.anchor = true;
    EXPECT_GT(triangles(p), 12u) << "held by the world: voxels, as before";
}
