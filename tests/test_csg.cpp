// Solid modelling (khy/Csg.h) and the level baker (bakeLevel, 158-39): joins and cuts keep the right volume, a cut
// door makes a hole you can see through, and the baked model has a mesh per material.
#include "TestEnv.h"
#include "khy/Csg.h"
#include "khy/Hlod.h"
#include "khy/Level.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <map>
#include <tuple>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace khy;

namespace {

LevelBrush brush(LevelShape shape, glm::vec3 pos, glm::vec3 size, bool cut = false, const char* material = "") {
    LevelBrush b;
    b.shape = shape;
    b.position = pos;
    b.size = size;
    b.subtract = cut;
    b.material = material;
    return b;
}

csg::Solid cube(glm::vec3 pos, glm::vec3 size) { return brushSolid(brush(LevelShape::Box, pos, size)); }

// The volume of a baked model, from its triangles.
double modelVolume(const ModelData& m) {
    double v = 0.0;
    for (const ModelMesh& mesh : m.meshes)
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const glm::dvec3 a(mesh.vertices[mesh.indices[i]].position), b(mesh.vertices[mesh.indices[i + 1]].position), c(mesh.vertices[mesh.indices[i + 2]].position);
            v += glm::dot(a, glm::cross(b, c));
        }
    return v / 6.0;
}

// Does a ray from `from` along `dir` hit a triangle of the model?
bool rayHits(const ModelData& m, glm::vec3 from, glm::vec3 dir) {
    for (const ModelMesh& mesh : m.meshes)
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const glm::vec3 a = mesh.vertices[mesh.indices[i]].position, b = mesh.vertices[mesh.indices[i + 1]].position, c = mesh.vertices[mesh.indices[i + 2]].position;
            const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(dir, e2);
            const float det = glm::dot(e1, p);
            if (std::abs(det) < 1e-9f) continue;
            const glm::vec3 t = from - a;
            const float u = glm::dot(t, p) / det;
            const glm::vec3 q = glm::cross(t, e1);
            const float v = glm::dot(dir, q) / det, d = glm::dot(e2, q) / det;
            if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f && d > 0.0f) return true;
        }
    return false;
}

// How many triangles use each edge (by place, across all meshes, either direction): 2 for every edge of a closed,
// crack-free mesh. Returns the number of edges that are not shared by exactly two.
int openEdges(const ModelData& m) {
    using P = std::tuple<int, int, int>;
    auto key = [](const glm::vec3& v) { return P{ int(std::lround(v.x * 1000.0f)), int(std::lround(v.y * 1000.0f)), int(std::lround(v.z * 1000.0f)) }; };
    std::map<std::pair<P, P>, int> uses;
    for (const ModelMesh& mesh : m.meshes)
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
            for (int e = 0; e < 3; ++e) {
                P a = key(mesh.vertices[mesh.indices[i + size_t(e)]].position), b = key(mesh.vertices[mesh.indices[i + size_t((e + 1) % 3)]].position);
                if (b < a) std::swap(a, b);
                if (a != b) ++uses[{ a, b }];
            }
    int open = 0;
    for (const auto& [edge, n] : uses) open += n != 2;
    return open;
}

} // namespace

TEST(Csg, EveryShapeIsClosedAndHoldsItsVolume) {
    const glm::vec3 size(2.0f, 3.0f, 4.0f);
    EXPECT_NEAR(csg::volume(brushSolid(brush(LevelShape::Box, {}, size))), 24.0, 1e-4);
    EXPECT_NEAR(csg::volume(brushSolid(brush(LevelShape::Wedge, {}, size))), 12.0, 1e-4);
    EXPECT_NEAR(csg::volume(brushSolid(brush(LevelShape::Stairs, {}, size))), 24.0 * 4.5 / 8.0, 1e-4) << "steps 1/8 .. 8/8 of the height";
    const double round = 3.14159265 * 1.0 * 2.0 * 3.0;                                                // an ellipse of radii 1 and 2, 3 high
    EXPECT_NEAR(csg::volume(brushSolid(brush(LevelShape::Cylinder, {}, size))), round, round * 0.03); // 16 sides lose ~2.5%
    LevelBrush turned = brush(LevelShape::Wedge, { 5, 1, -2 }, size);
    turned.yaw = 37.0f;
    EXPECT_NEAR(csg::volume(brushSolid(turned)), 12.0, 1e-3) << "turning and moving keeps the faces outward";
}

TEST(Csg, JoinCutAndOverlapGiveTheRightVolume) {
    const csg::Solid a = cube({ 0, 0, 0 }, glm::vec3(2.0f)), b = cube({ 1, 1, 1 }, glm::vec3(2.0f)); // they share a 1x1x1 corner
    EXPECT_NEAR(csg::volume(csg::unite(a, b)), 15.0, 1e-3);
    EXPECT_NEAR(csg::volume(csg::subtract(a, b)), 7.0, 1e-3);
    EXPECT_NEAR(csg::volume(csg::intersect(a, b)), 1.0, 1e-3);
    // Two blocks side by side join without the wall between them: only the outside is left.
    const csg::Solid left = cube({ -1, 0, 0 }, glm::vec3(2.0f)), right = cube({ 1, 0, 0 }, glm::vec3(2.0f));
    const csg::Solid both = csg::unite(left, right);
    EXPECT_NEAR(csg::volume(both), 16.0, 1e-3);
    EXPECT_NEAR(csg::area(both), 2.0 * (4 * 2 + 4 * 2 + 2 * 2), 1e-3) << "the shared face is gone";
    EXPECT_NEAR(csg::volume(csg::subtract(a, cube({ 9, 9, 9 }, glm::vec3(1.0f)))), 8.0, 1e-4) << "a cut that misses changes nothing";
}

TEST(Csg, ADoorCutInAWallIsAHoleYouSeeThrough) {
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.5f, 0 }, { 4.0f, 3.0f, 0.5f }, false, "brick"));
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.0f, 0 }, { 1.0f, 2.0f, 2.0f }, true, "wood"));
    std::string report;
    const ModelData m = bakeLevel(level, &report);
    EXPECT_NEAR(modelVolume(m), 4.0 * 3.0 * 0.5 - 1.0 * 2.0 * 0.5, 1e-3);
    EXPECT_FALSE(rayHits(m, { 0, 1.0f, -5.0f }, { 0, 0, 1 })) << "through the door";
    EXPECT_TRUE(rayHits(m, { 1.5f, 1.0f, -5.0f }, { 0, 0, 1 })) << "beside it is wall";
    EXPECT_TRUE(rayHits(m, { 0, 2.5f, -5.0f }, { 0, 0, 1 })) << "above it too";
    ASSERT_EQ(m.meshes.size(), 2u) << "the wall's brick and the door's sides in the cut's material";
    EXPECT_EQ(m.materials[m.meshes[0].material].name, "brick");
    EXPECT_EQ(m.materials[m.meshes[1].material].name, "wood");
    EXPECT_NE(report.find("1 cuts"), std::string::npos) << report;
    EXPECT_FALSE(levelSolidAt(level, { 0, 1.0f, 0 }));
    EXPECT_TRUE(levelSolidAt(level, { 1.5f, 1.0f, 0 }));
}

TEST(Csg, TheOrderOfBrushesMatters) {
    // A cut only carves what came before it: a pillar placed after the cut stands in the hole.
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, 0, 0 }, glm::vec3(4.0f)));
    level.brushes.push_back(brush(LevelShape::Box, { 0, 0, 0 }, glm::vec3(2.0f), true));
    level.brushes.push_back(brush(LevelShape::Cylinder, { 0, 0, 0 }, { 1.0f, 2.0f, 1.0f }));
    EXPECT_NEAR(modelVolume(bakeLevel(level)), 64.0 - 8.0 + csg::volume(brushSolid(level.brushes[2])), 1e-3);
    EXPECT_TRUE(levelSolidAt(level, { 0, 0, 0 }));
    EXPECT_FALSE(levelSolidAt(level, { 0.8f, 0, 0.8f }));
}

TEST(Csg, CutsAreSavedAndACutThatMissesIsNamed) {
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, 0, 0 }, glm::vec3(2.0f)));
    level.brushes.push_back(brush(LevelShape::Wedge, { 0, 0, 0 }, glm::vec3(1.0f), true));
    level.brushes.push_back(brush(LevelShape::Box, { 20, 0, 0 }, glm::vec3(1.0f), true));
    level.brushes[2].name = "stray cut";
    Level back;
    ASSERT_TRUE(back.fromJson(level.toJson()));
    ASSERT_EQ(back.brushes.size(), 3u);
    EXPECT_FALSE(back.brushes[0].subtract);
    EXPECT_TRUE(back.brushes[1].subtract);
    EXPECT_EQ(level.toJson().find("\"op\": \"add\""), std::string::npos) << "adding is the default and is left out";
    std::string error;
    EXPECT_FALSE(back.fromJson(R"({"brushes": [{"op": "carve"}]})", &error));
    EXPECT_NE(error.find("add or subtract"), std::string::npos) << error;
    int stray = 0, other = 0;
    for (const LevelProblem& p : levelProblems(level))
        if (p.text.find("cuts nothing") != std::string::npos) (p.brush == 2 ? stray : other)++;
    EXPECT_EQ(stray, 1);
    EXPECT_EQ(other, 0);
}

TEST(Csg, ACutDoorLetsTheLeakCheckOut) {
    // A closed room; then a door cut in a wall opens it, and the problems list finds the leak.
    Level level;
    auto add = [&](glm::vec3 pos, glm::vec3 size) { level.brushes.push_back(brush(LevelShape::Box, pos, size)); };
    add({ 0, -0.25f, 0 }, { 7, 0.5f, 7 });
    add({ 3.25f, 1.5f, 0 }, { 0.5f, 4, 7 });
    add({ -3.25f, 1.5f, 0 }, { 0.5f, 4, 7 });
    add({ 0, 1.5f, 3.25f }, { 7, 4, 0.5f });
    add({ 0, 1.5f, -3.25f }, { 7, 4, 0.5f });
    add({ 0, 3.75f, 0 }, { 7, 0.5f, 7 });
    LevelEntity start;
    start.classname = "info_player_start";
    start.position = { 0, 0.5f, 0 };
    level.entities.push_back(start);
    auto leaks = [&] {
        for (const LevelProblem& p : levelProblems(level))
            if (p.text.find("LEAK") != std::string::npos) return true;
        return false;
    };
    EXPECT_FALSE(leaks());
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.0f, 3.25f }, { 1.0f, 2.0f, 1.0f }, true));
    EXPECT_TRUE(leaks());
}

TEST(Csg, ABakedLevelSavesAsObjAndIsQuick) {
    // A street of 12 rooms with a door each: 84 brushes. It bakes well under the editor's patience.
    Level level;
    for (int r = 0; r < 12; ++r) {
        const float x = float(r) * 8.0f;
        level.brushes.push_back(brush(LevelShape::Box, { x, -0.25f, 0 }, { 7, 0.5f, 7 }, false, "concrete"));
        for (int w = 0; w < 4; ++w) {
            const bool alongX = w < 2;
            const float s = (w % 2) ? 1.0f : -1.0f;
            level.brushes.push_back(brush(LevelShape::Box, alongX ? glm::vec3(x, 1.5f, s * 3.25f) : glm::vec3(x + s * 3.25f, 1.5f, 0), alongX ? glm::vec3(7, 4, 0.5f) : glm::vec3(0.5f, 4, 7), false, "brick"));
        }
        level.brushes.push_back(brush(LevelShape::Box, { x, 3.75f, 0 }, { 7, 0.5f, 7 }, false, "concrete"));
        level.brushes.push_back(brush(LevelShape::Box, { x, 1.0f, -3.25f }, { 1.2f, 2.0f, 1.0f }, true, "wood"));
    }
    const auto t0 = std::chrono::steady_clock::now();
    std::string report;
    const ModelData m = bakeLevel(level, &report);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_LT(ms, 2000.0) << report;
    EXPECT_GT(m.triangleCount(), 12u * 40u) << report;
    const std::filesystem::path file = khy_test::tempRoot() / "khy_csg_test" / "street.obj";
    std::string error;
    ASSERT_TRUE(hlodWriteObj(m, file, &error)) << error;
    std::ifstream in(file);
    std::stringstream ss;
    ss << in.rdbuf();
    EXPECT_NE(ss.str().find("usemtl"), std::string::npos);
    in.close(); // Windows can't remove a file that is open
    std::filesystem::remove_all(file.parent_path());
}

TEST(Csg, PhysicsBoxesLeaveTheDoorOpen) {
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.5f, 0 }, { 4.0f, 3.0f, 0.5f }));
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.0f, 0 }, { 1.0f, 2.0f, 2.0f }, true));
    const std::vector<LevelBox> boxes = levelCollisionBoxes(level);
    EXPECT_EQ(boxes.size(), 3u) << "left of the door, right of it, above it";
    double v = 0.0;
    for (const LevelBox& b : boxes) {
        v += double(b.size.x) * double(b.size.y) * double(b.size.z);
        const glm::vec3 lo = b.position - b.size * 0.5f, hi = b.position + b.size * 0.5f;
        EXPECT_FALSE(lo.x < 0.0f && hi.x > 0.0f && lo.y < 1.0f && hi.y > 1.0f) << "nothing in the doorway";
        EXPECT_EQ(b.brush, 0);
    }
    EXPECT_NEAR(v, 6.0 - 1.0, 1e-4);
    level.brushes[0].yaw = 30.0f; // a wall turned under an unturned door stays whole
    EXPECT_EQ(levelCollisionBoxes(level).size(), 1u);
}

TEST(Csg, AWeldedBakeHasNoCracks) {
    // A wall with a door and a window, a floor it stands on and a round post: before the weld the faces beside the
    // cuts end in the middle of their neighbours' edges (T-junctions) and pixels show through there.
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, -0.25f, 0 }, { 7, 0.5f, 7 }, false, "concrete"));
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.5f, 3.25f }, { 7, 4, 0.5f }, false, "brick"));
    level.brushes.push_back(brush(LevelShape::Box, { -1, 1, 3.25f }, { 1, 2, 1 }, true, "wood"));
    level.brushes.push_back(brush(LevelShape::Box, { 1.5f, 2, 3.25f }, { 1.5f, 1, 1 }, true, "wood"));
    level.brushes.push_back(brush(LevelShape::Cylinder, { 1.5f, 1.5f, -1 }, { 0.8f, 3, 0.8f }));
    level.brushes.push_back(brush(LevelShape::Stairs, { -2, 1, -1 }, { 1.5f, 2, 3 }));
    const ModelData m = bakeLevel(level);
    EXPECT_EQ(openEdges(m), 0) << "every edge belongs to exactly two triangles";
    double v = 0.0;
    for (const LevelBrush& b : level.brushes) v += (b.subtract ? -1.0 : 1.0) * csg::volume(brushSolid(b));
    EXPECT_NEAR(modelVolume(m), v, 1e-3) << "the weld adds corners, never moves the surface";
    // Corners are shared: a flat face's triangles reuse its vertices.
    size_t corners = 0, used = 0;
    for (const ModelMesh& mesh : m.meshes) {
        corners += mesh.vertices.size();
        used += mesh.indices.size();
    }
    EXPECT_LT(corners * 2, used);
}

TEST(Csg, WeldPutsCornersOnTheEdgesTheyTouch) {
    // A big square face and two small ones along its top edge: the big face takes their shared corner.
    csg::Solid s;
    s.push_back(csg::polygon({ { 0, 0, 0 }, { 2, 0, 0 }, { 2, 2, 0 }, { 0, 2, 0 } }));
    s.push_back(csg::polygon({ { 0, 2, 0 }, { 1, 2, 0 }, { 1, 3, 0 }, { 0, 3, 0 } }));
    s.push_back(csg::polygon({ { 1, 2, 0 }, { 2, 2, 0 }, { 2, 3, 0 }, { 1, 3, 0 } }));
    s[0].points[2] += glm::vec3(0.0002f, 0, 0); // a corner a hair off, as a cut leaves it
    csg::weld(s);
    ASSERT_EQ(s[0].points.size(), 5u) << "(1, 2, 0) added to the top edge";
    EXPECT_EQ(s[0].points[3], glm::vec3(1, 2, 0));
    EXPECT_EQ(s[0].points[2], s[2].points[1]) << "corners closer than the tolerance are one point";
}

TEST(Csg, PhysicsBoxesCarveTurnedWalls) {
    // A wall turned 30 degrees with a door cut at the same turn, and one a quarter turn on: both leave the doorway open.
    for (const float doorYaw : { 30.0f, 120.0f }) {
        Level level;
        level.brushes.push_back(brush(LevelShape::Box, { 2, 1.5f, 1 }, { 4.0f, 3.0f, 0.5f }));
        level.brushes[0].yaw = 30.0f;
        LevelBrush door = brush(LevelShape::Box, { 2, 1.0f, 1 }, doorYaw == 30.0f ? glm::vec3(1.0f, 2.0f, 2.0f) : glm::vec3(2.0f, 2.0f, 1.0f), true);
        door.yaw = doorYaw;
        level.brushes.push_back(door);
        const std::vector<LevelBox> boxes = levelCollisionBoxes(level);
        ASSERT_EQ(boxes.size(), 3u) << doorYaw;
        double v = 0.0;
        for (const LevelBox& b : boxes) {
            v += double(b.size.x) * double(b.size.y) * double(b.size.z);
            EXPECT_FLOAT_EQ(b.yaw, 30.0f);
            LevelBrush asBrush = brush(LevelShape::Box, b.position, b.size);
            asBrush.yaw = b.yaw;
            EXPECT_FALSE(brushContains(asBrush, { 2, 1.0f, 1 })) << "nothing in the doorway";
            EXPECT_TRUE(levelSolidAt(level, b.position)) << "each box is inside the wall";
        }
        EXPECT_NEAR(v, 6.0 - 1.0, 1e-4) << doorYaw;
    }
    // A door at another angle leaves the wall whole.
    Level level;
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.5f, 0 }, { 4.0f, 3.0f, 0.5f }));
    level.brushes.push_back(brush(LevelShape::Box, { 0, 1.0f, 0 }, { 1.0f, 2.0f, 2.0f }, true));
    level.brushes[1].yaw = 20.0f;
    EXPECT_EQ(levelCollisionBoxes(level).size(), 1u);
}

// G45: a Level panel wedge, cylinder or stairs collides as itself, not as the box round it, so things roll down ramps.
TEST(Csg, LevelRampsAndStepsCollideAsThemselves) {
    Level level;
    level.brushes.push_back(brush(LevelShape::Stairs, { 0, 1, 0 }, { 2, 2, 4 }));
    std::vector<LevelBox> boxes = levelCollisionBoxes(level);
    ASSERT_EQ(boxes.size(), 8u) << "a box per step";
    double v = 0.0;
    for (const LevelBox& b : boxes) {
        v += double(b.size.x) * double(b.size.y) * double(b.size.z);
        EXPECT_TRUE(b.points.empty());
        EXPECT_TRUE(levelSolidAt(level, b.position)) << "each step's box is inside the stairs";
    }
    EXPECT_NEAR(v, csg::volume(brushSolid(level.brushes[0])), 1e-3) << "the steps fill the stairs exactly";
    level.brushes[0] = brush(LevelShape::Wedge, { 0, 1, 0 }, { 2, 2, 4 });
    level.brushes[0].yaw = 90.0f;
    boxes = levelCollisionBoxes(level);
    ASSERT_EQ(boxes.size(), 1u);
    ASSERT_EQ(boxes[0].points.size(), 6u) << "a wedge's six corners";
    EXPECT_FLOAT_EQ(boxes[0].yaw, 90.0f);
    for (const glm::vec3& p : boxes[0].points) {
        // Each corner, turned and placed as the brush, is on the wedge (pulled 1 cm toward its middle: inside).
        const float rad = glm::radians(boxes[0].yaw);
        const glm::vec3 q = p * 0.99f;
        const glm::vec3 world = boxes[0].position + glm::vec3(q.x * std::cos(rad) + q.z * std::sin(rad), q.y, -q.x * std::sin(rad) + q.z * std::cos(rad));
        EXPECT_TRUE(brushContains(level.brushes[0], world)) << p.x << " " << p.y << " " << p.z;
    }
    level.brushes[0] = brush(LevelShape::Cylinder, { 0, 1, 0 }, { 2, 2, 2 });
    boxes = levelCollisionBoxes(level);
    ASSERT_EQ(boxes.size(), 1u);
    EXPECT_EQ(boxes[0].points.size(), 32u) << "16 sides, top and bottom";
    // A cut through a wedge leaves it whole (its hull is exact; a box out of it is not).
    level.brushes[0] = brush(LevelShape::Wedge, { 0, 1, 0 }, { 2, 2, 4 });
    level.brushes.push_back(brush(LevelShape::Box, { 0, 0.5f, 1.5f }, { 0.5f, 1, 0.5f }, true));
    boxes = levelCollisionBoxes(level);
    ASSERT_EQ(boxes.size(), 1u);
    EXPECT_EQ(boxes[0].points.size(), 6u);
}
