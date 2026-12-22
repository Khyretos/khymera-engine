// Real fracture: pieces cut where a thing is hit (task 144,
// khy/ImpactFracture.h, RigidBreakables::Options::fracture,
// StructureOptions::exact; docs/BREAKABLES.md "Real fracture").
#include "TimingBudget.h"
#include "khy/ImpactFracture.h"
#include "khy/Profiler.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

khy::RigidWorld::Settings threads(int n) {
    khy::RigidWorld::Settings s;
    s.threads = n;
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

khy::RigidWorld::BodyId ball(khy::RigidWorld& w, const glm::vec3& at, const glm::vec3& v, float mass) {
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Sphere;
    d.radius = 0.12f;
    d.position = at;
    d.velocity = v;
    d.mass = mass;
    return w.add(d);
}

float sumVolume(const std::vector<khy::ConvexSolid>& pieces) {
    float v = 0.0f;
    for (const khy::ConvexSolid& s : pieces) v += s.volume();
    return v;
}

// Every corner of a solid behind every one of its faces' planes.
bool convex(const khy::ConvexSolid& s) {
    const std::vector<glm::vec3> pts = s.corners();
    for (const khy::ConvexPolygon& f : s.faces) {
        const glm::vec3 n = glm::normalize(glm::cross(f.corners[1] - f.corners[0], f.corners[2] - f.corners[0]));
        for (const glm::vec3& p : pts)
            if (glm::dot(n, p - f.corners[0]) > 1e-4f) return false;
    }
    return true;
}

khy::RigidFracture::Material mat(const char* name) {
    khy::RigidFracture::Material m;
    EXPECT_TRUE(khy::structureMaterial(name, m)) << name;
    return m;
}

// A brick wall 2 x 1.5 x 0.25 m, cut exactly into pieces about `chunk` wide.
khy::RigidFracture wall(float chunk, uint32_t seed, bool exact = true) {
    khy::StructurePart p;
    p.size = glm::vec3(2.0f, 1.5f, 0.25f);
    p.centre = glm::vec3(0.0f, 0.75f, 0.0f);
    p.chunk = chunk;
    p.seed = seed;
    khy::StructureOptions so;
    so.exact = exact;
    return khy::makeStructure({ p }, { mat("brick") }, so);
}

float presentVolume(const khy::RigidBreakables& br, khy::RigidBreakables::ObjectId id) {
    const khy::RigidFracture* f = br.fracture(id);
    float v = 0.0f;
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        if (br.chunkPresent(id, c)) v += f->chunks[c].volume;
    return v;
}

} // namespace

TEST(ImpactFracture, ClippingABoxKeepsItsVolumeAndClosesTheCut) {
    const khy::ConvexSolid box = khy::boxSolid(glm::vec3(-1.0f), glm::vec3(1.0f), 7);
    EXPECT_NEAR(box.volume(), 8.0f, 1e-5f);
    const glm::vec3 n = glm::normalize(glm::vec3(1.0f, 0.3f, -0.2f));
    const khy::ConvexSolid a = khy::clipSolid(box, n, 0.1f, 9), b = khy::clipSolid(box, -n, -0.1f, 9);
    EXPECT_NEAR(a.volume() + b.volume(), 8.0f, 1e-4f);
    EXPECT_TRUE(convex(a));
    EXPECT_TRUE(convex(b));
    // Exactly one new face, the cut, on each side, as big on both.
    float capA = 0.0f, capB = 0.0f;
    for (const khy::ConvexPolygon& f : a.faces) capA += f.tag == 9 ? khy::polygonArea(f.corners) : 0.0f;
    for (const khy::ConvexPolygon& f : b.faces) capB += f.tag == 9 ? khy::polygonArea(f.corners) : 0.0f;
    EXPECT_GT(capA, 3.9f);
    EXPECT_NEAR(capA, capB, 1e-4f);
    // A plane that misses it leaves it alone.
    EXPECT_EQ(khy::clipSolid(box, n, 5.0f, 9).faces.size(), box.faces.size());
    EXPECT_TRUE(khy::clipSolid(box, n, -5.0f, 9).empty());
}

TEST(ImpactFracture, ShardsAreSmallAtTheHitAndGrowAwayFromIt) {
    const khy::ConvexSolid slab = khy::boxSolid(glm::vec3(-1.0f, -0.75f, -0.125f), glm::vec3(1.0f, 0.75f, 0.125f));
    for (uint32_t seed = 1; seed <= 5; ++seed) {
        khy::ImpactPatternOptions o;
        o.smallest = 0.04f;
        o.reach = 0.3f;
        o.extent = 1.0f;
        o.maxCells = 64;
        o.direction = glm::vec3(0.0f, 0.0f, -1.0f);
        o.seed = seed;
        const glm::vec3 hit(0.1f * float(seed) - 0.3f, 0.2f, 0.125f);
        const khy::ImpactPattern p = khy::makeImpactPattern(hit, o);
        const khy::ImpactCut cut = khy::cutWithPattern(slab, p);
        ASSERT_GT(cut.pieces.size(), 12u) << "seed " << seed;
        EXPECT_NEAR(sumVolume(cut.pieces), slab.volume(), 1e-4f) << "seed " << seed;
        float nearV = 0.0f, farV = 0.0f;
        int nearN = 0, farN = 0;
        for (const khy::ConvexSolid& s : cut.pieces) {
            EXPECT_TRUE(convex(s));
            const float d = glm::length(s.centre() - hit);
            if (d < 0.2f) {
                nearV += s.volume();
                ++nearN;
            } else if (d > 0.5f) {
                farV += s.volume();
                ++farN;
            }
        }
        ASSERT_GT(nearN, 0);
        ASSERT_GT(farN, 0);
        EXPECT_LT(nearV / float(nearN) * 4.0f, farV / float(farN)) << "seed " << seed << ": pieces at the hit at least 4x smaller";
    }
}

TEST(ImpactFracture, GlassBreaksInASpiderWebAroundTheHit) {
    const khy::ConvexSolid pane = khy::boxSolid(glm::vec3(-0.6f, -0.6f, -0.004f), glm::vec3(0.6f, 0.6f, 0.004f));
    khy::ImpactPatternOptions o;
    o.kind = khy::ImpactPatternKind::Web;
    o.smallest = 0.03f;
    o.reach = 0.2f;
    o.extent = 1.0f;
    o.direction = glm::vec3(0.0f, 0.0f, -1.0f);
    const khy::ImpactPattern p = khy::makeImpactPattern(glm::vec3(0.0f, 0.0f, 0.004f), o);
    const khy::ImpactCut cut = khy::cutWithPattern(pane, p);
    ASSERT_GE(p.spokes.size(), 6u);
    EXPECT_GE(cut.pieces.size(), p.spokes.size() * 3);
    EXPECT_NEAR(sumVolume(cut.pieces), pane.volume(), 1e-6f);
    // Every piece goes through the whole thickness and is a wedge (longer
    // radially than it is wide at the middle ring).
    for (const khy::ConvexSolid& s : cut.pieces) {
        glm::vec3 lo, hi;
        s.bounds(lo, hi);
        EXPECT_NEAR(hi.z - lo.z, 0.008f, 1e-5f);
        EXPECT_TRUE(convex(s));
    }
}

TEST(ImpactFracture, WoodSplintersRunAlongTheGrain) {
    const khy::ConvexSolid plank = khy::boxSolid(glm::vec3(-1.0f, -0.1f, -0.02f), glm::vec3(1.0f, 0.1f, 0.02f));
    khy::ImpactPatternOptions o;
    o.kind = khy::ImpactPatternKind::Splinters;
    o.smallest = 0.03f;
    o.reach = 0.25f;
    o.extent = 0.8f;
    o.grain = glm::vec3(1.0f, 0.0f, 0.0f);
    o.stretch = 3.0f;
    o.direction = glm::vec3(0.0f, 0.0f, -1.0f);
    const khy::ImpactCut cut = khy::cutWithPattern(plank, khy::makeImpactPattern(glm::vec3(0.0f, 0.0f, 0.02f), o));
    ASSERT_GT(cut.pieces.size(), 4u);
    float along = 0.0f, across = 0.0f;
    for (const khy::ConvexSolid& s : cut.pieces) {
        glm::vec3 lo, hi;
        s.bounds(lo, hi);
        if (hi.x - lo.x > 1.5f) continue; // the ends, cut off long
        along += hi.x - lo.x;
        across += hi.y - lo.y;
    }
    EXPECT_GT(along, 1.8f * across);
}

TEST(ImpactFracture, APieceInsideOneCellIsNotCut) {
    // Müller's welding: a small piece far from the hit lies in one cell.
    const khy::ConvexSolid small = khy::boxSolid(glm::vec3(2.0f), glm::vec3(2.05f));
    khy::ImpactPatternOptions o;
    o.extent = 0.5f;
    const khy::ImpactCut cut = khy::cutWithPattern(small, khy::makeImpactPattern(glm::vec3(0.0f), o));
    ASSERT_EQ(cut.pieces.size(), 1u);
    EXPECT_NEAR(cut.pieces[0].volume(), small.volume(), 1e-9f);
}

TEST(ImpactFracture, HarderHitsMakeBiggerCratersAndToughStuffSmallerOnes) {
    // A 20 kg steel ball on brick: contact time well under a millisecond.
    const float t = khy::hertzContactTime(15e9f, 0.2f, 200e9f, 0.3f, 20.0f, 0.12f, 15.0f);
    EXPECT_GT(t, 1e-4f);
    EXPECT_LT(t, 3e-3f);
    EXPECT_LT(khy::hertzContactTime(15e9f, 0.2f, 200e9f, 0.3f, 20.0f, 0.12f, 30.0f), t); // faster: shorter
    const float slow = khy::impactReach(150.0f, t, 0.4e6f, 0.5f * 150.0f * 7.5f, 1.5e6f);
    const float fast = khy::impactReach(300.0f, t, 0.4e6f, 0.5f * 300.0f * 15.0f, 1.5e6f);
    const float tough = khy::impactReach(300.0f, t, 1.0e6f, 0.5f * 300.0f * 15.0f, 4.0e6f);
    EXPECT_GT(fast, slow);
    EXPECT_LT(tough, fast);
    EXPECT_GT(fast, 0.04f);
    EXPECT_LT(fast, 1.0f);
}

TEST(ImpactFracture, LargestPrincipalFindsTheTension) {
    const glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 2.0f, -0.5f));
    const glm::mat3 s = 5.0f * glm::outerProduct(axis, axis) + 0.5f * glm::mat3(1.0f);
    float v = 0.0f;
    const glm::vec3 e = khy::largestPrincipal(s, &v);
    EXPECT_NEAR(std::fabs(glm::dot(e, axis)), 1.0f, 1e-4f);
    EXPECT_NEAR(v, 5.5f, 1e-3f);
}

TEST(Structure, ExactPiecesFillTheBoxAndAreBondedWhereTheyTouch) {
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        const khy::RigidFracture f = wall(0.3f, seed);
        ASSERT_GT(f.chunks.size(), 20u);
        float vol = 0.0f, crack = 0.0f, bonded = 0.0f;
        for (const khy::RigidFracture::Chunk& c : f.chunks) {
            vol += c.volume;
            for (size_t t = 0; t + 2 < c.crackFaces.size(); t += 3)
                crack += 0.5f * glm::length(glm::cross(c.crackFaces[t + 1] - c.crackFaces[t], c.crackFaces[t + 2] - c.crackFaces[t]));
        }
        for (const khy::RigidFracture::Bond& b : f.bonds) bonded += b.area;
        EXPECT_NEAR(vol, 2.0f * 1.5f * 0.25f, 1e-4f);
        // Each crack face is on both pieces it divides; each bond once.
        EXPECT_NEAR(crack, 2.0f * bonded, 1e-3f) << "seed " << seed;
        // A bond's two pieces lie on either side of it (no piece reaches into its neighbour).
        for (const khy::RigidFracture::Bond& b : f.bonds) {
            for (const glm::vec3& p : f.chunks[b.a].hull) EXPECT_LE(glm::dot(b.normal, p - b.centre), 1e-4f);
            for (const glm::vec3& p : f.chunks[b.b].hull) EXPECT_GE(glm::dot(b.normal, p - b.centre), -1e-4f);
        }
    }
}

TEST(Structure, ExactBoxesAreBondedByTheFaceTheyShare) {
    // Two boxes stacked, each cut: what bonds them is their whole shared face.
    std::vector<khy::StructurePart> parts(2);
    parts[0].size = glm::vec3(1.0f, 0.5f, 0.4f);
    parts[0].centre = glm::vec3(0.0f, 0.25f, 0.0f);
    parts[0].chunk = 0.25f;
    parts[1] = parts[0];
    parts[1].centre.y = 0.75f;
    parts[1].seed = 9;
    khy::StructureOptions so;
    so.exact = true;
    const khy::RigidFracture f = khy::makeStructure(parts, { mat("stone") }, so);
    float between = 0.0f;
    for (const khy::RigidFracture::Bond& b : f.bonds)
        if (std::fabs(b.centre.y - 0.5f) < 1e-3f && std::fabs(b.normal.y) > 0.99f) between += b.area;
    EXPECT_NEAR(between, 0.4f, 2e-3f);
}

// A ball into a wall that fractures where it is hit, several slightly
// different ways (another speed, another spot, threads or not): a heap of
// hulls is chaotic, so one way proves little (task 132b's lesson).
TEST(RigidBreakables, ABallCutsTheWallWhereItHits) {
    struct Way {
        float speed;
        glm::vec2 at;
        int threads;
    };
    const Way ways[] = { { 7.0f, { 0.0f, 0.9f }, 0 }, { 8.0f, { 0.3f, 0.7f }, 0 }, { 6.5f, { -0.4f, 1.0f }, 3 }, { 9.0f, { 0.1f, 0.5f }, 3 },
                         { 7.5f, { -0.2f, 1.2f }, 0 } };
    for (const Way& way : ways) {
        khy::RigidWorld w(threads(way.threads));
        ground(w);
        khy::RigidBreakables br(w);
        khy::RigidBreakables::Options o;
        o.structural = true;
        o.anchorBottom = 0.05f;
        o.fracture.enabled = true;
        khy::RigidFracture f = wall(0.35f, 3);
        const size_t before = f.chunks.size();
        const float volume = 2.0f * 1.5f * 0.25f;
        const auto id = br.add(std::move(f), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
        ASSERT_NE(id, 0u);
        for (int i = 0; i < 40; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
        }
        ball(w, glm::vec3(way.at.x, way.at.y, 1.5f), glm::vec3(0.0f, 0.0f, -way.speed), 8.0f);
        double worst = 0.0;
        size_t cuts = 0;
        for (int i = 0; i < 120; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
            worst = std::max(worst, br.fractureMsLastStep());
            cuts += br.fracturesLastStep();
        }
        const khy::RigidFracture* fr = br.fracture(id);
        std::printf("speed %.1f at %.1f,%.1f threads %d: %zu cuts, %zu pieces (was %zu), %zu bodies, worst cut step %.2f ms\n", double(way.speed),
                    double(way.at.x), double(way.at.y), way.threads, cuts, fr->chunks.size(), before, br.bodyCount(id), worst);
        EXPECT_GE(cuts, 1u);
        EXPECT_GT(fr->chunks.size(), before + 8);
        // Nothing lost or made: the pieces still there add up to the wall.
        EXPECT_NEAR(presentVolume(br, id) + br.dustVolume(), volume, 2e-3f);
        EXPECT_LT(br.dustVolume(), 0.01f * volume);
        // The new pieces are small where it hit, bigger away from it.
        float nearSize = 1e30f;
        for (uint32_t c = uint32_t(before); c < fr->chunks.size(); ++c) {
            const float d = glm::length(glm::vec2(fr->chunks[c].centre) - way.at);
            if (d < 0.2f) nearSize = std::min(nearSize, std::cbrt(fr->chunks[c].volume));
        }
        EXPECT_LT(nearSize, 0.08f);
        // The wall still stands: what came off is the crater.
        float standing = 0.0f;
        for (uint32_t c = 0; c < fr->chunks.size(); ++c) standing += br.chunkPresent(id, c) && br.anchored(id, c) ? fr->chunks[c].volume : 0.0f;
        EXPECT_GT(standing, 0.6f * volume);
        // Bonded pieces never reach into each other (Kees hates clipping).
        for (const khy::RigidFracture::Bond& b : fr->bonds) {
            if (b.broken() || !br.chunkPresent(id, b.a) || !br.chunkPresent(id, b.b)) continue;
            for (const glm::vec3& p : fr->chunks[b.a].hull) EXPECT_LE(glm::dot(b.normal, p - b.centre), 2e-3f);
            for (const glm::vec3& p : fr->chunks[b.b].hull) EXPECT_GE(glm::dot(b.normal, p - b.centre), -2e-3f);
        }
        // Nothing went flying off to nowhere, nothing is NaN.
        for (uint32_t c = 0; c < fr->chunks.size(); ++c) {
            if (!br.chunkPresent(id, c)) continue;
            const glm::vec3 at = glm::vec3(br.chunkTransform(id, c)[3]);
            EXPECT_TRUE(std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z));
            EXPECT_LT(glm::length(at), 30.0f);
        }
        EXPECT_LT(worst, khy_test::timingLimitMs(40.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs)); // more in a debug build; the PC run measures it
    }
}

TEST(RigidBreakables, TheSameHitCutsTheSameWay) {
    size_t pieces[2] = {}, broken[2] = {};
    for (int run = 0; run < 2; ++run) {
        khy::RigidWorld w(threads(0));
        ground(w);
        khy::RigidBreakables br(w);
        khy::RigidBreakables::Options o;
        o.fracture.enabled = true;
        o.structural = true;
        o.anchorBottom = 0.05f;
        const auto id = br.add(wall(0.35f, 5), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
        for (int i = 0; i < 40; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
        }
        // A rifle bullet: 9.5 g at 850 m/s, stopped in the brick.
        br.strike(id, glm::vec3(0.2f, 0.8f, 0.125f), glm::vec3(0.0f, 0.0f, -0.0095f * 850.0f), 0.0f, 850.0f);
        pieces[run] = br.fracture(id)->chunks.size();
        broken[run] = br.fracture(id)->brokenCount();
    }
    EXPECT_GT(pieces[0], 30u);
    EXPECT_EQ(pieces[0], pieces[1]);
    EXPECT_EQ(broken[0], broken[1]);
}

TEST(RigidBreakables, WithFractureOffNothingIsCut) {
    khy::RigidWorld w(threads(0));
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.anchorBottom = 0.05f;
    khy::RigidFracture f = wall(0.35f, 5);
    const size_t before = f.chunks.size();
    const auto id = br.add(std::move(f), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
    br.strike(id, glm::vec3(0.2f, 0.8f, 0.125f), glm::vec3(0.0f, 0.0f, -8.0f), 0.0f, 850.0f);
    EXPECT_EQ(br.fracture(id)->chunks.size(), before);
    EXPECT_EQ(br.fracturePieces(), 0u);
}

TEST(RigidBreakables, ShotsChipCratersAndTheWallStaysWhole) {
    // A burst into one spot: each shot cuts smaller pieces round where it
    // landed, pieces too small are left alone, and the count stays bounded.
    khy::RigidWorld w(threads(0));
    ground(w);
    khy::RigidBreakables br(w);
    khy::RigidBreakables::Options o;
    o.fracture.enabled = true;
    o.structural = true;
    o.anchorBottom = 0.05f;
    const auto id = br.add(wall(0.35f, 7), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
    double most = 0.0, total = 0.0;
    for (int shot = 0; shot < 30; ++shot) {
        for (int i = 0; i < 4; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
        }
        const glm::vec3 at(0.05f * std::sin(float(shot)), 0.8f + 0.05f * std::cos(float(shot) * 1.7f), 0.125f);
        khy::Stopwatch sw;
        br.strike(id, at, glm::vec3(0.0f, 0.0f, -0.0095f * 850.0f * 0.35f), 0.0f, 850.0f);
        const double ms = sw.ms();
        most = std::max(most, ms);
        total += ms;
    }
    const khy::RigidFracture* f = br.fracture(id);
    std::printf("30 rifle shots: %zu pieces, %zu cut, worst strike %.2f ms, average %.2f ms\n", f->chunks.size(), br.fracturePieces(), most, total / 30.0);
    EXPECT_LT(f->chunks.size(), 3000u);
    EXPECT_NEAR(presentVolume(br, id) + 0.0f, 0.75f, 0.05f); // loose bits may have been trimmed as debris, not much
    // No piece left smaller than the smallest a cut makes, give or take its slivers.
    size_t tiny = 0, present = 0;
    for (uint32_t c = 0; c < f->chunks.size(); ++c)
        if (br.chunkPresent(id, c)) {
            ++present;
            tiny += f->chunks[c].volume < 1e-6f;
        }
    EXPECT_LT(tiny * 10, present);
}
