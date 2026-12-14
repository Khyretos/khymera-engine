// The shape cook (G816, SHAPE-2 of the Kontact report, khy/ShapeCook.h): a model's collision from its own mesh in one step. A made-up
// crane base: a tower box with bolts inside it, stairs and a rail beside it (attachments, kept apart), a bar of two boxes end to end
// (merged into one box), an L of two boxes (kept two: the wrap round both would stick out), and an open crate.
#include "khy/ShapeCook.h"
#include "khy/SolidGrid.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Mesh {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> i;
    std::vector<std::string> names; // one per triangle
};

// A box from lo to hi, faces wound outward, named; `skip` leaves one side out (0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z; -1 none).
void addBox(Mesh& m, glm::vec3 lo, glm::vec3 hi, const std::string& name, int skip = -1) {
    const uint32_t base = uint32_t(m.p.size());
    for (int k = 0; k < 8; ++k) m.p.push_back({(k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z});
    static const uint32_t f[6][6] = {{0, 4, 2, 2, 4, 6}, {1, 3, 5, 3, 7, 5}, {0, 1, 4, 1, 5, 4}, {2, 6, 3, 3, 6, 7}, {0, 2, 1, 1, 2, 3}, {4, 5, 6, 5, 7, 6}};
    for (int s = 0; s < 6; ++s) {
        if (s == skip) continue;
        for (uint32_t v : f[s]) m.i.push_back(base + v);
        m.names.push_back(name);
        m.names.push_back(name);
    }
}

// A ramp (a wedge): its foot along x at z0, rising to height h at z1, across x0..x1.
void addRamp(Mesh& m, float x0, float x1, float z0, float z1, float h, const std::string& name) {
    const uint32_t b = uint32_t(m.p.size());
    m.p.insert(m.p.end(), {{x0, 0, z0}, {x1, 0, z0}, {x0, 0, z1}, {x1, 0, z1}, {x0, h, z1}, {x1, h, z1}});
    const uint32_t f[8][3] = {{0, 2, 1}, {1, 2, 3}, {2, 4, 3}, {3, 4, 5}, {0, 1, 4}, {1, 5, 4}, {0, 4, 2}, {1, 3, 5}};
    for (const auto& t : f) {
        for (uint32_t v : t) m.i.push_back(b + v);
        m.names.push_back(name);
    }
}

Mesh craneBase() {
    Mesh m;
    addBox(m, {-1.0f, 0.0f, -1.0f}, {1.0f, 3.0f, 1.0f}, "Tower");
    for (int k = 0; k < 3; ++k) addBox(m, {-0.6f + 0.5f * float(k), 1.0f, 0.5f}, {-0.5f + 0.5f * float(k), 1.1f, 0.6f}, "Bolt"); // inside it
    addRamp(m, -0.4f, 0.4f, 1.0f, 3.0f, 1.5f, "Stairs_01");                          // up to its side, from 2 m out
    addBox(m, {-1.2f, 3.0f, -1.03f}, {1.2f, 3.9f, -0.97f}, "Rail");                  // along its top edge, past both ends
    addBox(m, {4.0f, 0.0f, -0.2f}, {5.0f, 0.4f, 0.2f}, "Bar");                       // a bar of two boxes end to end
    addBox(m, {4.99f, 0.0f, -0.2f}, {6.0f, 0.4f, 0.2f}, "Bar");                     // (1 cm in: its own island)
    addBox(m, {-6.0f, 0.0f, -0.2f}, {-4.0f, 0.4f, 0.2f}, "L");                      // an L
    addBox(m, {-4.01f, 0.0f, -0.2f}, {-3.6f, 0.4f, 2.0f}, "L");
    return m;
}

// A quad a b c d, turned so its face points along `out`.
void addQuad(Mesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out, const std::string& name) {
    if (glm::dot(glm::cross(b - a, c - a), out) < 0.0f) std::swap(b, d);
    const uint32_t base = uint32_t(m.p.size());
    m.p.insert(m.p.end(), {a, b, c, d});
    for (uint32_t v : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(base + v);
    m.names.push_back(name);
    m.names.push_back(name);
}

// A tipper's tray: open at the top, 1.2 x 0.5 x 0.8 m, 4 cm walls and floor, outer faces, inner faces and the rim all one welded
// island (as a Synty tray model is).
Mesh tray() {
    Mesh m;
    const glm::vec3 lo(-0.6f, 0.0f, -0.4f), hi(0.6f, 0.5f, 0.4f);
    const float t = 0.04f;
    const glm::vec3 il(lo.x + t, t, lo.z + t), ih(hi.x - t, hi.y, hi.z - t);
    auto box5 = [&](glm::vec3 l, glm::vec3 h, float sign) { // five sides (no top); sign -1 = faces turned into the hollow
        addQuad(m, {l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, l.y, h.z}, {l.x, l.y, h.z}, glm::vec3(0, -1, 0) * sign, "Tray");
        addQuad(m, {l.x, l.y, l.z}, {l.x, h.y, l.z}, {l.x, h.y, h.z}, {l.x, l.y, h.z}, glm::vec3(-1, 0, 0) * sign, "Tray");
        addQuad(m, {h.x, l.y, l.z}, {h.x, h.y, l.z}, {h.x, h.y, h.z}, {h.x, l.y, h.z}, glm::vec3(1, 0, 0) * sign, "Tray");
        addQuad(m, {l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, h.y, l.z}, {l.x, h.y, l.z}, glm::vec3(0, 0, -1) * sign, "Tray");
        addQuad(m, {l.x, l.y, h.z}, {h.x, l.y, h.z}, {h.x, h.y, h.z}, {l.x, h.y, h.z}, glm::vec3(0, 0, 1) * sign, "Tray");
    };
    box5(lo, hi, 1.0f);
    box5(il, ih, -1.0f);
    const float y = hi.y; // the rim: four strips between the outer and the inner top edges
    addQuad(m, {lo.x, y, lo.z}, {hi.x, y, lo.z}, {ih.x, y, il.z}, {il.x, y, il.z}, {0, 1, 0}, "Tray");
    addQuad(m, {lo.x, y, hi.z}, {hi.x, y, hi.z}, {ih.x, y, ih.z}, {il.x, y, ih.z}, {0, 1, 0}, "Tray");
    addQuad(m, {lo.x, y, lo.z}, {lo.x, y, hi.z}, {il.x, y, ih.z}, {il.x, y, il.z}, {0, 1, 0}, "Tray");
    addQuad(m, {hi.x, y, lo.z}, {hi.x, y, hi.z}, {ih.x, y, ih.z}, {ih.x, y, il.z}, {0, 1, 0}, "Tray");
    return m;
}

} // namespace

TEST(ShapeCook, NamesThatSayAttachment) {
    EXPECT_TRUE(khy::shapecook::attachmentName("SM_Bld_Crane_Stairs_01"));
    EXPECT_TRUE(khy::shapecook::attachmentName("HandRail"));
    EXPECT_TRUE(khy::shapecook::attachmentName("Ladder"));
    EXPECT_FALSE(khy::shapecook::attachmentName("Tower"));
}

TEST(ShapeCook, ACraneBaseKeepsItsStairsAndRailApartAndFitsItsFacesWithinTheError) {
    const Mesh m = craneBase();
    const khy::shapecook::Result r = khy::shapecook::cook(m.p, m.i, m.names);
    std::printf("[cook] crane base: %zu pieces -> %zu parts (%zu boxes, %zu wraps, %zu attachments), out %.1f mm, in %.1f mm, %.0f ms\n",
                r.pieces, r.parts.size(), r.boxes, r.wraps, r.attachments, double(r.worstOut * 1000.0f), double(r.worstIn * 1000.0f), r.ms);
    EXPECT_EQ(r.pieces, 10u);
    EXPECT_EQ(r.attachments, 2u) << "the stairs and the rail";
    EXPECT_EQ(r.parts.size(), 6u) << "tower (bolts merged in), stairs, rail, the bar as one, the L as two";
    for (const auto& p : r.parts) {
        if (p.name == "Stairs_01" || p.name == "Rail") {
            EXPECT_TRUE(p.attachment) << p.name;
            EXPECT_EQ(p.pieces.size(), 1u) << p.name << " merged with nothing";
        }
        if (p.name == "Stairs_01") {
            EXPECT_FALSE(p.box()) << "a ramp is a wrap: its box would fill the space under it";
        }
        if (p.name == "Tower") {
            EXPECT_TRUE(p.box());
            EXPECT_EQ(p.pieces.size(), 4u) << "the tower and its three bolts";
        }
        if (p.name == "Bar") {
            EXPECT_EQ(p.pieces.size(), 2u);
            EXPECT_TRUE(p.box()) << "two boxes end to end are one box";
            EXPECT_NEAR(p.shape.half.x, 1.0f, 0.01f);
        }
        if (p.name == "L") {
            EXPECT_EQ(p.pieces.size(), 1u) << "the wrap round an L fills its corner";
        }
    }
    EXPECT_LE(r.worstOut, 0.02f + 0.005f) << "no part sticks out past the real faces by more than the error (plus a sample's slack)";
    EXPECT_LE(r.worstIn, 0.002f);
}

TEST(ShapeCook, PastThePartLimitItMergesAnywayAndSaysHowFarItSticksOut) {
    const Mesh m = craneBase();
    khy::shapecook::Options o;
    o.maxParts = 4;
    const khy::shapecook::Result r = khy::shapecook::cook(m.p, m.i, m.names, o);
    EXPECT_EQ(r.parts.size(), 4u) << "two attachments and two structure parts";
    EXPECT_EQ(r.attachments, 2u);
    EXPECT_GT(r.worstOut, o.maxError) << "the forced merges stick out, and the result says so";
}

TEST(ShapeCook, AnOpenCrateIsOneBoxThatFollowsItsFaces) {
    Mesh m;
    addBox(m, {-0.5f, 0.0f, -0.5f}, {0.5f, 0.8f, 0.5f}, "Crate", /*no underside*/ 2);
    const khy::shapecook::Result r = khy::shapecook::cook(m.p, m.i, m.names);
    ASSERT_EQ(r.parts.size(), 1u);
    EXPECT_TRUE(r.parts[0].box());
    EXPECT_NEAR(r.parts[0].shape.half.y * 2.0f, 0.8f, 0.005f);
    EXPECT_LE(r.worstOut, 0.005f);
}

TEST(ShapeCook, OutsideByIsZeroInsideAndTheDistanceToTheFacesOutside) {
    Mesh m;
    addBox(m, {-0.5f, 0.0f, -0.5f}, {0.5f, 1.0f, 0.5f}, "Box");
    const khy::SolidGrid g = khy::SolidGrid::build(m.p, m.i, 0.02f);
    EXPECT_EQ(khy::shapecook::outsideBy({0.0f, 0.5f, 0.0f}, m.p, m.i, g), 0.0f);
    EXPECT_NEAR(khy::shapecook::outsideBy({0.0f, 1.3f, 0.0f}, m.p, m.i, g), 0.3f, 1e-4f);
    EXPECT_NEAR(khy::shapecook::outsideBy({0.51f, 0.5f, 0.0f}, m.p, m.i, g), 0.01f, 1e-4f) << "in the shell, on the outer side";
    EXPECT_EQ(khy::shapecook::outsideBy({0.49f, 0.5f, 0.0f}, m.p, m.i, g), 0.0f) << "in the shell, on the inner side";
}

// Gate 18: a point on the floor an open crate stands on, under its solid, is not outside it (and a hair under the floor neither).
TEST(ShapeCook, TheFloorUnderAnOpenCrateIsNotOutsideIt) {
    Mesh m;
    addBox(m, {-0.5f, 0.0f, -0.5f}, {0.5f, 0.8f, 0.5f}, "Crate", /*no underside*/ 2);
    const khy::SolidGrid g = khy::SolidGrid::build(m.p, m.i, 0.01f, 1, 160, /*closeBottom=*/true);
    // gate 21: the floor's own voxels under the crate's solid are solid (closeGaps' layer over the floor looked past)
    EXPECT_EQ(g.at(glm::vec3(0.0f, 0.005f, 0.05f)), khy::SolidGrid::Inside);
    EXPECT_EQ(g.at(glm::vec3(0.0f, 0.4f, 0.05f)), khy::SolidGrid::Inside);
    EXPECT_EQ(g.at(glm::vec3(0.8f, 0.005f, 0.05f)), khy::SolidGrid::Outside) << "the floor beside it is not";
    EXPECT_EQ(khy::shapecook::outsideBy({0.0f, 0.0f, 0.05f}, m.p, m.i, g, 0.0f), 0.0f);
    EXPECT_EQ(khy::shapecook::outsideBy({0.0f, -1e-5f, 0.05f}, m.p, m.i, g, 0.0f), 0.0f);
    EXPECT_NEAR(khy::shapecook::outsideBy({0.0f, 1.0f, 0.0f}, m.p, m.i, g, 0.0f), 0.2f, 1e-3f) << "over it is still outside";
}

TEST(ShapeCook, AHollowTrayIsCutIntoItsFloorAndWallsAndKeepsItsHollowOpen) {
    // One island round an empty middle: its wrap would be a lid 46 cm over the hollow (a load could never go in). Cut into boxes
    // on its own voxels, each shrunk onto the faces.
    const Mesh m = tray();
    const khy::shapecook::Result r = khy::shapecook::cook(m.p, m.i, m.names);
    std::printf("[cook] tray: %zu pieces -> %zu parts (%zu boxes, %zu wraps), out %.1f mm, in %.1f mm, %.0f ms\n", r.pieces, r.parts.size(), r.boxes,
                r.wraps, double(r.worstOut * 1000.0f), double(r.worstIn * 1000.0f), r.ms);
    EXPECT_EQ(r.pieces, 1u);
    EXPECT_GE(r.parts.size(), 5u) << "a floor and four walls at least";
    EXPECT_LE(r.parts.size(), 10u);
    const glm::vec3 hollow(0.0f, 0.3f, 0.0f);
    for (const auto& p : r.parts) EXPECT_GT(p.shape.sdf(hollow), 0.1f) << "no part over the hollow's middle";
    EXPECT_LE(r.worstOut, 0.02f + 0.005f);
    EXPECT_LE(r.worstIn, 0.01f) << "every corner of the tray within 1 cm of a part";
}
