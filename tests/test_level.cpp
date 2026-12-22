// Blockout levels (khy/Level.h): save/load, snapping, shapes, the problems list (leaks and missing things), .map import.
#include "TestEnv.h"
#include "khy/Level.h"

#include <cmath>
#include <glm/glm.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <sstream>

using namespace khy;

namespace {

LevelBrush box(const char* name, glm::vec3 pos, glm::vec3 size) {
    LevelBrush b;
    b.name = name;
    b.position = pos;
    b.size = size;
    return b;
}

// A closed room: a floor, four walls and (when `roof`) a ceiling, 6 m inside, with a player start in it.
Level room(bool roof) {
    Level l;
    l.brushes.push_back(box("floor", { 0, -0.25f, 0 }, { 7, 0.5f, 7 }));
    l.brushes.push_back(box("wall +x", { 3.25f, 1.5f, 0 }, { 0.5f, 4, 7 }));
    l.brushes.push_back(box("wall -x", { -3.25f, 1.5f, 0 }, { 0.5f, 4, 7 }));
    l.brushes.push_back(box("wall +z", { 0, 1.5f, 3.25f }, { 7, 4, 0.5f }));
    l.brushes.push_back(box("wall -z", { 0, 1.5f, -3.25f }, { 7, 4, 0.5f }));
    if (roof) l.brushes.push_back(box("roof", { 0, 3.75f, 0 }, { 7, 0.5f, 7 }));
    LevelEntity start;
    start.classname = "info_player_start";
    start.position = { 0, 0, 0 };
    l.entities.push_back(start);
    return l;
}

int count(const std::vector<LevelProblem>& p, LevelProblem::Kind k, const char* word) {
    int n = 0;
    for (const LevelProblem& x : p)
        if (x.kind == k && x.text.find(word) != std::string::npos) ++n;
    return n;
}

// The planes of an axis-aligned brush from (lo) to (hi), in Quake's winding (the normal points out).
std::string quakeBox(glm::vec3 lo, glm::vec3 hi) {
    std::ostringstream o;
    auto face = [&](glm::vec3 p, glm::vec3 n) {
        glm::vec3 t1 = std::abs(n.x) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        glm::vec3 t2 = glm::cross(n, t1); // t2 x t1 = n  <=>  n x t1 = -t2 ... pick the pair whose b x a points out
        if (glm::dot(glm::cross(t2, t1), n) < 0) t2 = -t2;
        const glm::vec3 a = t1, b = t2, p2 = p + a, p3 = p + b;
        o << "( " << p.x << " " << p.y << " " << p.z << " ) ( " << p2.x << " " << p2.y << " " << p2.z << " ) ( " << p3.x << " " << p3.y << " " << p3.z << " ) wall 0 0 0 1 1\n";
    };
    face(lo, { -1, 0, 0 });
    face(hi, { 1, 0, 0 });
    face(lo, { 0, -1, 0 });
    face(hi, { 0, 1, 0 });
    face(lo, { 0, 0, -1 });
    face(hi, { 0, 0, 1 });
    return o.str();
}

} // namespace

TEST(Level, EveryShapeIsFoundByItsName) {
    for (const LevelShape shape : { LevelShape::Box, LevelShape::Wedge, LevelShape::Cylinder, LevelShape::Stairs }) {
        LevelShape back = LevelShape::Box;
        ASSERT_TRUE(levelShapeFromName(levelShapeName(shape), back)) << levelShapeName(shape);
        EXPECT_EQ(back, shape);
    }
    LevelShape kept = LevelShape::Stairs;
    EXPECT_FALSE(levelShapeFromName("pyramid", kept));
    EXPECT_FALSE(levelShapeFromName("", kept));
    EXPECT_FALSE(levelShapeFromName("Box", kept)) << "names are lower case";
    EXPECT_EQ(kept, LevelShape::Stairs) << "an unknown name changes nothing";
}

TEST(Level, SavesAndLoadsAndSnaps) {
    Level l = room(true);
    l.brushes[0].material = "steel";
    l.brushes[1].shape = LevelShape::Wedge;
    l.brushes[1].yaw = 90;
    const std::string file = (khy_test::tempRoot() / "khy_level_test.json").string();
    std::string why;
    ASSERT_TRUE(l.save(file, &why)) << why;
    Level back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    ASSERT_EQ(back.brushes.size(), l.brushes.size());
    EXPECT_EQ(back.brushes[0].material, "steel");
    EXPECT_EQ(back.brushes[1].shape, LevelShape::Wedge);
    EXPECT_FLOAT_EQ(back.brushes[1].yaw, 90.0f);
    ASSERT_EQ(back.entities.size(), 1u);
    EXPECT_EQ(back.entities[0].classname, "info_player_start");
    EXPECT_FLOAT_EQ(snapToGrid(1.26f, 0.5f), 1.5f);
    EXPECT_FLOAT_EQ(snapToGrid(1.26f, 0.0f), 1.26f);
    EXPECT_FALSE(back.fromJson("[1]", &why));
    EXPECT_FALSE(back.fromJson(R"({"brushes":[{"shape":"cone"}]})", &why));
}

// G43: a brush's collision layers (the Level panel's picker) are kept by name in the file; none: the defaults.
TEST(Level, ABrushKeepsItsCollisionLayers) {
    Level l = room(true);
    l.brushes[0].layers = { "Enemy" };
    l.brushes[0].collidesWith = { "Default", "Enemy" };
    std::string why;
    Level back;
    ASSERT_TRUE(back.fromJson(l.toJson(), &why)) << why;
    EXPECT_EQ(back.brushes[0].layers, (std::vector<std::string>{ "Enemy" }));
    EXPECT_EQ(back.brushes[0].collidesWith, (std::vector<std::string>{ "Default", "Enemy" }));
    EXPECT_TRUE(back.brushes[1].layers.empty());
    EXPECT_TRUE(back.brushes[1].collidesWith.empty());
    EXPECT_EQ(l.toJson().find("collidesWith", l.toJson().find("collidesWith") + 1), std::string::npos) << "only the brush that has them";
    EXPECT_FALSE(back.fromJson(R"({"brushes":[{"pos":[0,0,0],"size":[1,1,1],"layers":"Enemy"}]})", &why));
}

TEST(Level, PullingAFaceKeepsTheOppositeFaceStill) {
    LevelBrush b;
    b.position = glm::vec3(0, 1, 0);
    b.size = glm::vec3(2, 2, 2);
    // pull the +x face from x = 1 out to 3.1: snaps to 3, the -x face stays at -1
    ASSERT_TRUE(resizeBrushFace(b, 0, 1.0f, 3.1f, 0.5f));
    EXPECT_FLOAT_EQ(b.size.x, 4.0f);
    EXPECT_FLOAT_EQ(b.position.x - b.size.x * 0.5f, -1.0f);
    // push the -y face past the other side: never under one grid step
    ASSERT_TRUE(resizeBrushFace(b, 1, -1.0f, -5.0f, 0.5f));
    EXPECT_FLOAT_EQ(b.size.y, 0.5f);
    EXPECT_FLOAT_EQ(b.position.y + b.size.y * 0.5f, 2.0f);
    EXPECT_FALSE(resizeBrushFace(b, 1, -1.0f, -5.0f, 0.5f)) << "nothing changed, nothing to undo";
    // a turned brush grows along its own axis
    LevelBrush r;
    r.size = glm::vec3(2, 2, 2);
    r.yaw = 90.0f;
    ASSERT_TRUE(resizeBrushFace(r, 0, 1.0f, 2.0f, 0.5f));
    EXPECT_FLOAT_EQ(r.size.x, 3.0f);
    EXPECT_NEAR(r.position.z, -0.5f, 1e-4f) << "local x of a brush turned 90 degrees runs along -z";
}

// G934: Shift on a side's square pulls a new shape out of that side; the old one is left as it was.
TEST(Level, ExtrudingAFaceMakesANewBrushOnThatFace) {
    LevelBrush wall;
    wall.name = "wall";
    wall.position = glm::vec3(0, 1.5f, 0);
    wall.size = glm::vec3(4, 3, 0.5f);
    wall.material = "brick";
    // pull the +z face 1.1 m out: 1.0 m deep on a 0.5 grid, standing on that face
    const LevelBrush e = extrudeBrushFace(wall, 2, 1.0f, 1.1f, 0.5f);
    EXPECT_EQ(e.shape, LevelShape::Box);
    EXPECT_EQ(e.material, "brick");
    EXPECT_EQ(e.name, "wall extruded");
    EXPECT_TRUE(e.id.empty()) << "Level::ensureIds gives it its own id";
    EXPECT_FLOAT_EQ(e.size.x, 4.0f);
    EXPECT_FLOAT_EQ(e.size.y, 3.0f);
    EXPECT_FLOAT_EQ(e.size.z, 1.0f);
    EXPECT_FLOAT_EQ(e.position.z - e.size.z * 0.5f, 0.25f) << "its near side is the wall's face";
    // never thinner than one grid step; a wedge's face gives a box; a cut stays a cut
    LevelBrush ramp = wall;
    ramp.shape = LevelShape::Wedge;
    ramp.subtract = true;
    const LevelBrush thin = extrudeBrushFace(ramp, 1, -1.0f, 0.05f, 0.5f);
    EXPECT_EQ(thin.shape, LevelShape::Box);
    EXPECT_TRUE(thin.subtract);
    EXPECT_FLOAT_EQ(thin.size.y, 0.5f);
    EXPECT_FLOAT_EQ(thin.position.y + thin.size.y * 0.5f, 0.0f) << "under the -y face, touching it";
    // a cylinder pulled up stays a cylinder; a turned brush extrudes along its own axis
    LevelBrush post;
    post.shape = LevelShape::Cylinder;
    post.size = glm::vec3(1, 2, 1);
    post.yaw = 90.0f;
    EXPECT_EQ(extrudeBrushFace(post, 1, 1.0f, 1.0f, 0.5f).shape, LevelShape::Cylinder);
    const LevelBrush side = extrudeBrushFace(post, 0, 1.0f, 1.0f, 0.5f);
    EXPECT_EQ(side.shape, LevelShape::Box);
    EXPECT_NEAR(side.position.z, -1.0f, 1e-4f) << "local x of a brush turned 90 degrees runs along -z";
}

// G934: a side snaps onto a nearby piece's side (a Synty wall), as onto the grid.
TEST(Level, ABrushSnapsOntoTheSidesOfPiecesNearIt) {
    bool snapped = false;
    EXPECT_FLOAT_EQ(snapToEdges(2.07f, { 0.0f, 2.0f, 5.0f }, 0.2f, &snapped), 2.0f);
    EXPECT_TRUE(snapped);
    EXPECT_FLOAT_EQ(snapToEdges(3.0f, { 0.0f, 2.0f, 5.0f }, 0.2f, &snapped), 3.0f);
    EXPECT_FALSE(snapped);

    LevelBrush b;
    b.position = glm::vec3(0.0f, 1.0f, 0.0f);
    b.size = glm::vec3(2.0f, 2.0f, 2.0f); // x from -1 to 1
    LevelSnapBox wall{ glm::vec3(1.12f, 0.0f, -2.0f), glm::vec3(1.4f, 3.0f, 2.0f) }; // a wall 12 cm to its right
    LevelSnapBox away{ glm::vec3(10.0f, 0.0f, 10.0f), glm::vec3(11.0f, 1.0f, 11.0f) };
    const glm::vec3 move = snapBrushToBoxes(b, { away, wall }, 0.2f, glm::bvec3(true, false, true));
    EXPECT_NEAR(move.x, 0.12f, 1e-5f) << "its +x side onto the wall's near side";
    EXPECT_FLOAT_EQ(move.y, 0.0f) << "y was not asked for";
    EXPECT_FLOAT_EQ(move.z, 0.0f) << "no side within reach along z (the wall runs 1 m past both sides)";
    EXPECT_EQ(snapBrushToBoxes(b, { away }, 0.2f, glm::bvec3(true)), glm::vec3(0.0f)) << "a piece far away is not a snap";

    // a side resized onto exactly a piece's edge, off the grid
    ASSERT_TRUE(resizeBrushFaceTo(b, 0, 1.0f, 1.12f, 0.5f));
    EXPECT_NEAR(b.position.x + b.size.x * 0.5f, 1.12f, 1e-5f);
    EXPECT_NEAR(b.position.x - b.size.x * 0.5f, -1.0f, 1e-5f) << "the other side stays";
    glm::vec3 lo, hi;
    brushBounds(b, lo, hi);
    EXPECT_NEAR(hi.x, 1.12f, 1e-5f);
    EXPECT_NEAR(lo.y, 0.0f, 1e-5f);
}

TEST(Level, ShapesKnowWhatIsInsideThem) {
    LevelBrush b = box("b", { 0, 1, 0 }, { 2, 2, 2 });
    EXPECT_TRUE(brushContains(b, { 0.9f, 1.9f, 0.9f }));
    EXPECT_FALSE(brushContains(b, { 1.1f, 1, 0 }));
    b.shape = LevelShape::Cylinder;
    EXPECT_FALSE(brushContains(b, { 0.9f, 1, 0.9f })) << "the corner of a round post is empty";
    EXPECT_TRUE(brushContains(b, { 0.9f, 1, 0 }));
    b.shape = LevelShape::Wedge; // full height at +z, nothing at -z
    EXPECT_TRUE(brushContains(b, { 0, 0.2f, 0.5f }));
    EXPECT_FALSE(brushContains(b, { 0, 1.8f, -0.5f }));
    EXPECT_TRUE(brushContains(b, { 0, 1.8f, 0.9f }));
    b.shape = LevelShape::Box;
    b.yaw = 90; // turned: a long box swings its length onto the other axis
    b.size = { 4, 2, 1 };
    EXPECT_TRUE(brushContains(b, { 0, 1, 1.9f }));
    EXPECT_FALSE(brushContains(b, { 1.9f, 1, 0 }));
}

TEST(Level, AClosedRoomHasNoLeakAndAMissingRoofIsOne) {
    using K = LevelProblem::Kind;
    EXPECT_EQ(count(levelProblems(room(true)), K::Error, "LEAK"), 0);
    EXPECT_EQ(count(levelProblems(room(false)), K::Error, "LEAK"), 1);
}

TEST(Level, MissingThingsAndMistakesAreListed) {
    using K = LevelProblem::Kind;
    Level l = room(true);
    l.entities.clear();
    EXPECT_EQ(count(levelProblems(l), K::Error, "No player start"), 1);
    l = room(true);
    l.entities[0].position = { 3.25f, 0, 0 }; // inside the +x wall
    EXPECT_EQ(count(levelProblems(l), K::Error, "inside wall +x"), 1);
    l = room(true);
    l.brushes.push_back(box("flat", { 0, 0.5f, 0 }, { 1, 0, 1 }));
    l.brushes.push_back(l.brushes[0]);
    const auto p = levelProblems(l);
    EXPECT_EQ(count(p, K::Error, "no size"), 1);
    EXPECT_EQ(count(p, K::Warning, "duplicate"), 1);
    l = room(true);
    l.brushes.push_back(box("odd", { 0.1f, 0.5f, 0 }, { 1, 1, 1 }));
    EXPECT_EQ(count(levelProblems(l), K::Info, "off the"), 1);
}

TEST(Level, ATrenchBroomMapImportsAsBoxesAndEntities) {
    // 64 units = 2 m. A floor slab and a wall, and a start at (32, 32, 16).
    std::string map = "// Game: khy\n{\n\"classname\" \"worldspawn\"\n";
    map += "{\n" + quakeBox({ 0, 0, -16 }, { 128, 128, 0 }) + "}\n";
    map += "{\n" + quakeBox({ 0, 0, 0 }, { 128, 16, 96 }) + "}\n}\n";
    map += "{\n\"classname\" \"info_player_start\"\n\"origin\" \"32 32 16\"\n\"angle\" \"90\"\n}\n";
    Level l;
    std::string why;
    std::vector<std::string> report;
    ASSERT_TRUE(importMap(map, l, &why, &report)) << why;
    ASSERT_EQ(l.brushes.size(), 2u);
    // Z up -> Y up: the floor is 4 m x 0.5 m x 4 m, centred at (2, -0.25, -2)
    EXPECT_NEAR(l.brushes[0].size.x, 4.0f, 1e-3f);
    EXPECT_NEAR(l.brushes[0].size.y, 0.5f, 1e-3f);
    EXPECT_NEAR(l.brushes[0].size.z, 4.0f, 1e-3f);
    EXPECT_NEAR(l.brushes[0].position.x, 2.0f, 1e-3f);
    EXPECT_NEAR(l.brushes[0].position.y, -0.25f, 1e-3f);
    EXPECT_NEAR(l.brushes[0].position.z, -2.0f, 1e-3f);
    ASSERT_EQ(l.entities.size(), 1u);
    EXPECT_EQ(l.entities[0].classname, "info_player_start");
    EXPECT_NEAR(l.entities[0].position.x, 1.0f, 1e-3f);
    EXPECT_NEAR(l.entities[0].position.y, 0.5f, 1e-3f);
    EXPECT_NEAR(l.entities[0].position.z, -1.0f, 1e-3f);
    EXPECT_FLOAT_EQ(l.entities[0].yaw, 90.0f);
    EXPECT_TRUE(report.empty()) << report[0];
}

TEST(Level, AMapWithASlopeSaysItKeptTheBox) {
    // A 64-unit cube whose +z face is replaced by a plane tilted 45 degrees: the box that holds it is still the cube.
    std::ostringstream o;
    auto face = [&](glm::vec3 p, glm::vec3 n) {
        n = glm::normalize(n);
        glm::vec3 t1 = std::abs(n.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        t1 = glm::normalize(t1 - n * glm::dot(t1, n));
        glm::vec3 t2 = glm::cross(n, t1);
        if (glm::dot(glm::cross(t2, t1), n) < 0) t2 = -t2;
        const glm::vec3 p2 = p + t1, p3 = p + t2;
        o << "( " << p.x << " " << p.y << " " << p.z << " ) ( " << p2.x << " " << p2.y << " " << p2.z << " ) ( " << p3.x << " " << p3.y << " " << p3.z << " ) a 0 0 0 1 1\n";
    };
    o << "{\n\"classname\" \"worldspawn\"\n{\n";
    face({ 0, 0, 0 }, { -1, 0, 0 });
    face({ 64, 64, 64 }, { 1, 0, 0 });
    face({ 0, 0, 0 }, { 0, -1, 0 });
    face({ 64, 64, 64 }, { 0, 1, 0 });
    face({ 0, 0, 0 }, { 0, 0, -1 });
    face({ 0, 0, 64 }, { 0, 1, 1 });
    o << "}\n}\n";
    Level l;
    std::string why;
    std::vector<std::string> report;
    ASSERT_TRUE(importMap(o.str(), l, &why, &report)) << why;
    ASSERT_EQ(l.brushes.size(), 1u);
    EXPECT_NEAR(l.brushes[0].size.x, 2.0f, 1e-3f);
    ASSERT_EQ(report.size(), 1u);
    EXPECT_NE(report[0].find("not plain boxes"), std::string::npos);
    EXPECT_FALSE(importMap("{ \"classname\" ", l, &why));
}

TEST(Level, InstancesPlaceAnotherLevelTurnedWithFixUps) {
    Level base;
    LevelBrush wall;
    wall.name = "$team wall back";
    wall.position = glm::vec3(1.0f, 2.0f, 0.0f);
    wall.size = glm::vec3(0.3f, 4.0f, 10.0f);
    base.brushes.push_back(wall);
    LevelEntity start;
    start.classname = "info_player_start";
    start.position = glm::vec3(0.0f, 0.0f, 2.0f);
    start.props["team"] = "$team";
    base.entities.push_back(start);

    Level map;
    LevelEntity inst;
    inst.classname = "func_instance";
    inst.position = glm::vec3(10.0f, 0.0f, 0.0f);
    inst.yaw = 90.0f;
    inst.props["file"] = "base";
    inst.props["$team"] = "green";
    map.entities.push_back(inst);
    auto load = [&](const std::string& file, Level& out, std::string* error) {
        if (file != "base") {
            if (error) *error = "no " + file;
            return false;
        }
        out = base;
        return true;
    };
    std::string why;
    ASSERT_TRUE(expandLevelInstances(map, load, &why)) << why;
    ASSERT_EQ(map.brushes.size(), 1u);
    ASSERT_EQ(map.entities.size(), 1u); // the instance entity is gone, its copy's start is in
    EXPECT_EQ(map.brushes[0].name, "green wall back");
    // turned 90 degrees: local +x goes to world -z, local +z to world +x
    EXPECT_NEAR(map.brushes[0].position.x, 10.0f, 1e-4f);
    EXPECT_NEAR(map.brushes[0].position.y, 2.0f, 1e-4f);
    EXPECT_NEAR(map.brushes[0].position.z, -1.0f, 1e-4f);
    EXPECT_NEAR(map.brushes[0].yaw, 90.0f, 1e-4f);
    EXPECT_NEAR(map.entities[0].position.x, 12.0f, 1e-4f);
    EXPECT_EQ(map.entities[0].props["team"], "green");

    // a level that places itself is an error, not a hang
    LevelEntity self = inst;
    self.props["file"] = "base";
    base.entities.push_back(self);
    Level again;
    again.entities.push_back(inst);
    EXPECT_FALSE(expandLevelInstances(again, load, &why));
}

// Code review R29: Undo of Open put the old level back under the new level's name, so Save wrote it into the wrong file,
// and New kept the old name. The panel now takes the name along, asks differsFrom what is unsaved, and names a new level
// with freeLevelName.
TEST(Level, KnowsWhetherItDiffersFromItsFileAndNamesNewLevelsFreely) {
    const std::filesystem::path dir = std::filesystem::path(::testing::TempDir()) / "khy_level_names";
    std::filesystem::remove_all(dir);
    const std::string file = (dir / "fort.level.json").string();
    Level l = room(true);
    EXPECT_TRUE(l.differsFrom(file)) << "never saved";
    EXPECT_FALSE(Level().differsFrom(file)) << "an empty level with no file has nothing to lose";
    l.ensureIds();
    std::string why;
    ASSERT_TRUE(l.save(file, &why)) << why;
    EXPECT_FALSE(l.differsFrom(file));
    l.brushes.front().position.x += 1.0f;
    EXPECT_TRUE(l.differsFrom(file));
    EXPECT_TRUE(Level().differsFrom(file)) << "an empty level over a full file is a change";
    EXPECT_EQ(freeLevelName(dir.string(), "new_level"), "new_level");
    ASSERT_TRUE(l.save((dir / "new_level.level.json").string(), &why)) << why;
    EXPECT_EQ(freeLevelName(dir.string(), "new_level"), "new_level_2");
    EXPECT_EQ(freeLevelName(dir.string(), "fort"), "fort_2");
    std::filesystem::remove_all(dir);
}
