// What is inside a mesh that is not closed (G815, SHAPE-1 of the Kontact report, khy/SolidGrid.h): filled from the outside. An open
// crate (a Synty crate has no underside), a bucket open at the top, two boxes pushed through each other and a box with a small hole,
// and what the simple-shape fit makes of them now (it gave an open mesh no parts).
#include "khy/ShapeFit.h"
#include "khy/SolidGrid.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace {

struct Mesh {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> i;
};

// A closed box from lo to hi, faces wound outward; `skip` leaves one side out (0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z; -1 none).
void addBox(Mesh& m, glm::vec3 lo, glm::vec3 hi, int skip = -1) {
    const uint32_t base = uint32_t(m.p.size());
    for (int k = 0; k < 8; ++k) m.p.push_back({ (k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z });
    // two triangles a side, in the order -x, +x, -y, +y, -z, +z
    static const uint32_t f[6][6] = { { 0, 4, 2, 2, 4, 6 }, { 1, 3, 5, 3, 7, 5 }, { 0, 1, 4, 1, 5, 4 },
                                      { 2, 6, 3, 3, 6, 7 }, { 0, 2, 1, 1, 2, 3 }, { 4, 5, 6, 5, 7, 6 } };
    for (int s = 0; s < 6; ++s) {
        if (s == skip) continue;
        for (uint32_t v : f[s]) m.i.push_back(base + v);
    }
}

} // namespace

TEST(SolidGrid, AClosedBoxIsWatertightAndFilledToItsVolume) {
    Mesh m;
    addBox(m, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f });
    EXPECT_TRUE(khy::SolidGrid::watertight(m.p, m.i));
    const khy::SolidGrid g = khy::SolidGrid::build(m.p, m.i, 0.05f);
    ASSERT_FALSE(g.empty());
    EXPECT_EQ(g.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Inside);
    EXPECT_EQ(g.at(glm::vec3(0.8f, 0.5f, 0.0f)), khy::SolidGrid::Outside);
    EXPECT_NEAR(g.volume(), 1.0f, 0.2f) << "the shell counted half: a face on a voxel line puts its shell on one side";
}

TEST(SolidGrid, AnOpenCrateStandingOnTheFloorIsSolidAndABucketStaysHollow) {
    Mesh crate; // a Synty crate: no underside
    addBox(crate, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }, /*skip -y*/ 2);
    EXPECT_FALSE(khy::SolidGrid::watertight(crate.p, crate.i));
    const khy::SolidGrid shut = khy::SolidGrid::build(crate.p, crate.i, 0.05f, 0, 160, /*closeBottom=*/true);
    EXPECT_EQ(shut.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Inside) << "the floor shuts it";
    EXPECT_NEAR(shut.volume(), 1.0f, 0.25f);
    const khy::SolidGrid open = khy::SolidGrid::build(crate.p, crate.i, 0.05f);
    EXPECT_EQ(open.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Outside) << "without the floor the flood comes in from under it";

    Mesh bucket; // open at the top: its inside is reached from above, floor or not
    addBox(bucket, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }, /*skip +y*/ 3);
    const khy::SolidGrid b = khy::SolidGrid::build(bucket.p, bucket.i, 0.05f, 0, 160, /*closeBottom=*/true);
    EXPECT_EQ(b.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Outside);
    EXPECT_LT(b.volume(), 0.5f) << "only its walls";
    EXPECT_GT(b.count(khy::SolidGrid::Shell), 0u);
}

TEST(SolidGrid, TwoBoxesPushedThroughEachOtherAreOneSolid) {
    Mesh m;
    addBox(m, { -1.0f, 0.0f, -0.25f }, { 0.25f, 0.5f, 0.25f });
    addBox(m, { -0.25f, 0.0f, -0.25f }, { 1.0f, 0.5f, 0.25f });
    EXPECT_TRUE(khy::SolidGrid::watertight(m.p, m.i)) << "each box is closed";
    EXPECT_EQ(khy::SolidGrid::pieces(m.i, m.p.size()), 2u);
    const khy::SolidGrid g = khy::SolidGrid::build(m.p, m.i, 0.05f);
    EXPECT_EQ(g.at(glm::vec3(0.0f, 0.25f, 0.0f)), khy::SolidGrid::Inside) << "the overlap";
    EXPECT_EQ(g.at(glm::vec3(-0.6f, 0.25f, 0.0f)), khy::SolidGrid::Inside);
    EXPECT_EQ(g.at(glm::vec3(0.6f, 0.25f, 0.0f)), khy::SolidGrid::Inside);
    EXPECT_NEAR(g.volume(), 2.0f * 0.5f * 0.5f, 0.15f) << "the union, not the sum";
}

TEST(SolidGrid, ASmallHoleIsClosedByCloseGaps) {
    // A closed box whose +x side has a 6 cm square hole: two rings of triangles round it would be needed for a real hole, so the
    // side is left out and put back as four strips round a 6 cm gap.
    Mesh m;
    addBox(m, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }, /*skip +x*/ 1);
    const float x = 0.5f, h = 0.03f;
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        const uint32_t s = uint32_t(m.p.size());
        m.p.insert(m.p.end(), { a, b, c, d });
        for (uint32_t v : { 0u, 1u, 2u, 0u, 2u, 3u }) m.i.push_back(s + v);
    };
    quad({ x, 0.0f, -0.5f }, { x, 0.5f - h, -0.5f }, { x, 0.5f - h, 0.5f }, { x, 0.0f, 0.5f });
    quad({ x, 0.5f + h, -0.5f }, { x, 1.0f, -0.5f }, { x, 1.0f, 0.5f }, { x, 0.5f + h, 0.5f });
    quad({ x, 0.5f - h, -0.5f }, { x, 0.5f + h, -0.5f }, { x, 0.5f + h, -h }, { x, 0.5f - h, -h });
    quad({ x, 0.5f - h, h }, { x, 0.5f + h, h }, { x, 0.5f + h, 0.5f }, { x, 0.5f - h, 0.5f });
    const khy::SolidGrid leaky = khy::SolidGrid::build(m.p, m.i, 0.02f);
    EXPECT_EQ(leaky.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Outside) << "2 cm voxels: the 6 cm hole lets the flood in";
    const khy::SolidGrid shut = khy::SolidGrid::build(m.p, m.i, 0.02f, /*closeGaps=*/2);
    EXPECT_EQ(shut.at(glm::vec3(0.0f, 0.5f, 0.0f)), khy::SolidGrid::Inside) << "grown 2 voxels a side, it shuts";
    EXPECT_NEAR(shut.volume(), 1.0f, 0.2f) << "and the growth is given back";
}

TEST(SolidGrid, TheShapeFitGivesAnOpenCrateAndPushedThroughBoxesTheirParts) {
    Mesh crate;
    addBox(crate, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }, /*skip -y*/ 2);
    const auto c = khy::shapefit::fit(crate.p, crate.i);
    ASSERT_FALSE(c.parts.empty()) << "an open crate had no parts";
    EXPECT_GT(c.coverage, 0.9f);
    EXPECT_NEAR(c.solidVolume, 1.0f, 0.25f);

    Mesh two;
    addBox(two, { -1.0f, 0.0f, -0.25f }, { 0.25f, 0.5f, 0.25f });
    addBox(two, { -0.25f, 0.0f, -0.25f }, { 1.0f, 0.5f, 0.25f });
    const auto t = khy::shapefit::fit(two.p, two.i);
    ASSERT_FALSE(t.parts.empty());
    EXPECT_GT(t.coverage, 0.9f);
    EXPECT_NEAR(t.solidVolume, 0.5f, 0.1f) << "the overlap counted once, and not left out";
    bool overlapCovered = false;
    for (const auto& p : t.parts) overlapCovered |= p.sdf(glm::vec3(0.0f, 0.25f, 0.0f)) <= 0.0f;
    EXPECT_TRUE(overlapCovered);
}
