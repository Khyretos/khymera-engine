// ED3: the live editor's undo stack and its saved placements (khy/EditorEdits.h).

#include "TestEnv.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIconNames.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using khy::EditorOverrides;
using khy::PlacedOverride;
using khy::UndoStack;

TEST(EditorEdits, UndoAndRedoWalkTheStepsAndANewStepDropsTheRedos) {
    int value = 0;
    UndoStack undo;
    auto set = [&](int from, int to) { return UndoStack::Step{ "set " + std::to_string(to), [&value, from] { value = from; }, [&value, to] { value = to; } }; };
    value = 1;
    undo.push(set(0, 1));
    value = 2;
    undo.push(set(1, 2));
    EXPECT_EQ(undo.undoLabel(), "set 2");
    EXPECT_TRUE(undo.undo());
    EXPECT_EQ(value, 1);
    EXPECT_TRUE(undo.undo());
    EXPECT_EQ(value, 0);
    EXPECT_FALSE(undo.undo());
    EXPECT_TRUE(undo.redo());
    EXPECT_EQ(value, 1);
    value = 5;
    undo.push(set(1, 5)); // the old "set 2" can no longer be redone
    EXPECT_FALSE(undo.canRedo());
    EXPECT_TRUE(undo.undo());
    EXPECT_EQ(value, 1);
}

TEST(EditorEdits, DirtyFollowsTheSavePointThroughUndoAndRedo) {
    UndoStack undo;
    EXPECT_FALSE(undo.dirty());
    undo.push({ "a", nullptr, nullptr });
    EXPECT_TRUE(undo.dirty());
    undo.markSaved();
    EXPECT_FALSE(undo.dirty());
    undo.undo();
    EXPECT_TRUE(undo.dirty());
    undo.redo();
    EXPECT_FALSE(undo.dirty());
    undo.undo();
    undo.push({ "b", nullptr, nullptr }); // the saved state can't come back now
    EXPECT_TRUE(undo.dirty());
    undo.undo();
    EXPECT_TRUE(undo.dirty());
}

// G602: opening a level put a step on the stack, so the editor said "1 unsaved change" with nothing changed.
TEST(EditorEdits, OpeningSomethingKeepsASavedSceneSavedButCanBeUndone) {
    UndoStack undo;
    undo.pushOpened({ "Open level arena", nullptr, nullptr });
    EXPECT_FALSE(undo.dirty()) << "opening is no change";
    EXPECT_EQ(undo.unsavedSteps(), 0u);
    EXPECT_TRUE(undo.canUndo()) << "undo still brings back what was open";
    undo.push({ "move", nullptr, nullptr });
    undo.pushOpened({ "Open level ring", nullptr, nullptr });
    EXPECT_TRUE(undo.dirty()) << "an unsaved change before the open stays unsaved";
}

// Code review R41: a timeline that no longer existed failed every Save, and the kinds after it were then skipped. R31: the
// question before closing and Save go by the same list.
TEST(EditorEdits, SaveWritesEveryKindWhateverHappenedToTheOneBefore) {
    bool timeline = true, cloth = true, level = true, city = false;
    std::vector<khy::UnsavedKind> kinds{
        { "timeline", [&] { return timeline; }, [](std::string* m) { *m = "Timeline 3 not saved: the disk is full"; return false; } },
        { "cloth", [&] { return cloth; }, [&](std::string* m) { cloth = false; *m = "Saved the cloth"; return true; } },
        { "level", [&] { return level; }, [&](std::string*) { level = false; return true; } },
        { "city", [&] { return city; }, [](std::string*) { ADD_FAILURE() << "nothing changed there"; return true; } },
    };
    EXPECT_EQ(khy::unsavedNames(kinds), "timeline, cloth, level");
    std::string said;
    EXPECT_FALSE(khy::saveUnsaved(kinds, &said)) << "one failed, so nothing says Saved";
    EXPECT_EQ(said, "Timeline 3 not saved: the disk is full; Saved the cloth");
    EXPECT_FALSE(cloth) << "saved, though the timeline before it failed";
    EXPECT_FALSE(level);
    EXPECT_EQ(khy::unsavedNames(kinds), "timeline");
    timeline = false;
    EXPECT_TRUE(khy::saveUnsaved(kinds, &said));
    EXPECT_EQ(said, "");
}

// Shadow desktop 19 Dec (Scenes 3): Don't Save left a script tile's change in place, and it was written at the tab switch.
// revertToSaved takes every change since the save back (or brings back undone ones), and says when the save is gone.
TEST(EditorEdits, DontSaveTakesTheChangesBackToTheSave) {
    UndoStack undo;
    int tile = 0;
    const auto step = [&](int from, int to) { return UndoStack::Step{ "tile", [&tile, from] { tile = from; }, [&tile, to] { tile = to; } }; };
    tile = 1;
    undo.push(step(0, 1));
    undo.markSaved(); // saved with the tile at 1
    tile = 2;
    undo.push(step(1, 2));
    tile = 3;
    undo.push(step(2, 3));
    EXPECT_TRUE(undo.revertToSaved());
    EXPECT_EQ(tile, 1);
    EXPECT_FALSE(undo.dirty());
    undo.undo(); // before the save: Don't Save brings the saved step back
    EXPECT_EQ(tile, 0);
    EXPECT_TRUE(undo.revertToSaved());
    EXPECT_EQ(tile, 1);
    undo.undo();
    tile = 5;
    undo.push(step(0, 5)); // the saved state can't come back now: as far back as it goes
    EXPECT_FALSE(undo.revertToSaved());
    EXPECT_EQ(tile, 0);
}

TEST(EditorEdits, StepsSinceAMarkBecomeOneStep) {
    UndoStack undo;
    std::vector<std::string> log;
    const auto step = [&](const std::string& name) {
        return UndoStack::Step{ name, [&log, name] { log.push_back("undo " + name); }, [&log, name] { log.push_back("redo " + name); } };
    };
    undo.push(step("before"));
    undo.markSaved();
    const size_t from = undo.mark();
    EXPECT_EQ(from, 1u);
    undo.push(step("road"));
    undo.push(step("lamp 1"));
    undo.push(step("lamp 2"));
    undo.mergeFrom(from, "Bake 2 roads");
    EXPECT_EQ(undo.size(), 2u);
    EXPECT_EQ(undo.undoLabel(), "Bake 2 roads");
    EXPECT_EQ(undo.redoLabel(), "");
    EXPECT_TRUE(undo.dirty()) << "the saved point (before the merge) is still where it was";
    // One undo takes the three back, newest first; one redo does them again, oldest first.
    ASSERT_TRUE(undo.undo());
    EXPECT_EQ(log, (std::vector<std::string>{ "undo lamp 2", "undo lamp 1", "undo road" }));
    EXPECT_FALSE(undo.dirty());
    EXPECT_EQ(undo.redoLabel(), "Bake 2 roads");
    EXPECT_EQ(undo.undoLabel(), "before");
    log.clear();
    ASSERT_TRUE(undo.redo());
    EXPECT_EQ(log, (std::vector<std::string>{ "redo road", "redo lamp 1", "redo lamp 2" }));
    // One step, or none, since the mark: left as it is.
    const size_t one = undo.mark();
    undo.push(step("single"));
    undo.mergeFrom(one, "renamed");
    EXPECT_EQ(undo.undoLabel(), "single");
    undo.mergeFrom(undo.mark(), "nothing");
    EXPECT_EQ(undo.size(), 3u);
    // A saved point inside the merged steps can't come back: dirty from then on, as far back as it goes.
    UndoStack saved;
    const size_t start = saved.mark();
    saved.push(step("a"));
    saved.markSaved();
    saved.push(step("b"));
    saved.mergeFrom(start, "a and b");
    EXPECT_TRUE(saved.dirty());
    saved.undo();
    EXPECT_TRUE(saved.dirty());
}

TEST(EditorEdits, TheStackKeepsItsLimit) {
    UndoStack undo(3);
    for (int i = 0; i < 10; ++i) undo.push({ std::to_string(i), nullptr, nullptr });
    EXPECT_EQ(undo.size(), 3u);
    EXPECT_EQ(undo.undoLabel(), "9");
}

TEST(EditorEdits, APlacementComesApartAndBackTogether) {
    PlacedOverride p;
    p.position = { 1.5f, 0.25f, -3.0f };
    p.yawDegrees = 120.0f;
    p.scale = { 2.0f, 1.0f, 0.5f };
    const PlacedOverride q = khy::decomposePlacement(khy::composePlacement(p));
    EXPECT_NEAR(q.position.x, 1.5f, 1e-5f);
    EXPECT_NEAR(q.position.z, -3.0f, 1e-5f);
    EXPECT_NEAR(q.yawDegrees, 120.0f, 1e-3f);
    EXPECT_NEAR(q.scale.x, 2.0f, 1e-5f);
    EXPECT_NEAR(q.scale.z, 0.5f, 1e-5f);
}

// G899 (Move into Scene): a script's static box becomes a copy of a 1 m cube whose origin is the middle of its bottom.
TEST(EditorEdits, AScriptBoxBecomesACubeCopyStandingWhereTheBoxStood) {
    const glm::vec3 centre(10.0f, 0.25f, -4.0f), half(3.0f, 0.25f, 20.0f);
    const glm::quat turn = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    PlacedOverride p;
    ASSERT_TRUE(khy::boxCopyPlacement(centre, half, turn, p));
    EXPECT_NEAR(p.position.y, 0.0f, 1e-5f) << "its bottom, half its height below the centre";
    EXPECT_NEAR(p.yawDegrees, 30.0f, 1e-3f);
    EXPECT_NEAR(p.scale.x, 6.0f, 1e-5f);
    EXPECT_NEAR(p.scale.z, 40.0f, 1e-5f);
    const glm::mat4 m = khy::composePlacement(p);
    // The cube's middle and a top corner land where the box's are.
    const glm::vec3 mid = glm::vec3(m * glm::vec4(0.0f, 0.5f, 0.0f, 1.0f));
    const glm::vec3 corner = glm::vec3(m * glm::vec4(0.5f, 1.0f, 0.5f, 1.0f));
    const glm::vec3 boxCorner = centre + turn * half;
    for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(mid[i], centre[i], 1e-4f);
        EXPECT_NEAR(corner[i], boxCorner[i], 1e-4f);
    }
    EXPECT_TRUE(khy::uprightPlacement(m));
    // A tilted box (the pond's ramp, row 22) keeps its tilt: its middle and corners land where the box's are.
    const glm::quat ramp = glm::angleAxis(glm::radians(25.0f), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(glm::radians(16.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    PlacedOverride tilted;
    ASSERT_TRUE(khy::boxCopyPlacement(centre, half, ramp, tilted));
    EXPECT_NEAR(tilted.yawDegrees, 25.0f, 1e-3f);
    EXPECT_NEAR(tilted.pitchDegrees, 16.0f, 1e-3f);
    EXPECT_NEAR(tilted.rollDegrees, 0.0f, 1e-3f);
    const glm::mat4 t = khy::composePlacement(tilted);
    const glm::vec3 tMid = glm::vec3(t * glm::vec4(0.0f, 0.5f, 0.0f, 1.0f));
    const glm::vec3 tCorner = glm::vec3(t * glm::vec4(0.5f, 1.0f, -0.5f, 1.0f));
    const glm::vec3 rampCorner = centre + ramp * glm::vec3(half.x, half.y, -half.z);
    for (int i = 0; i < 3; ++i) {
        EXPECT_NEAR(tMid[i], centre[i], 1e-3f);
        EXPECT_NEAR(tCorner[i], rampCorner[i], 1e-3f);
    }
    EXPECT_FALSE(khy::uprightPlacement(t));
    // No turn at all: refused, and `out` left as it was.
    PlacedOverride untouched;
    untouched.position = { 7.0f, 7.0f, 7.0f };
    EXPECT_FALSE(khy::boxCopyPlacement(centre, half, glm::quat(0.0f, 0.0f, 0.0f, 0.0f), untouched));
    EXPECT_FLOAT_EQ(untouched.position.x, 7.0f);
    EXPECT_FALSE(khy::uprightPlacement(glm::rotate(glm::mat4(1.0f), glm::radians(5.0f), glm::vec3(0.0f, 0.0f, 1.0f))));
}

// Row 22: a prop tilts about every axis, and its yaw, pitch and roll come back out of its matrix and its file.
TEST(EditorEdits, ATiltedPlacementComesApartAndBackTogether) {
    PlacedOverride p;
    p.position = { 2.0f, 1.0f, -6.0f };
    p.yawDegrees = -70.0f;
    p.pitchDegrees = 20.0f;
    p.rollDegrees = -35.0f;
    p.scale = { 1.0f, 2.0f, 0.5f };
    const glm::mat4 m = khy::composePlacement(p);
    const PlacedOverride q = khy::decomposePlacement(m);
    EXPECT_NEAR(q.yawDegrees, -70.0f, 1e-3f);
    EXPECT_NEAR(q.pitchDegrees, 20.0f, 1e-3f);
    EXPECT_NEAR(q.rollDegrees, -35.0f, 1e-3f);
    EXPECT_NEAR(q.scale.y, 2.0f, 1e-5f);
    const glm::mat4 back = khy::composePlacement(q);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(back[c][r], m[c][r], 1e-4f);
    // An upright one keeps no tilt, even after rounding.
    PlacedOverride upright;
    upright.yawDegrees = 33.0f;
    const PlacedOverride u = khy::decomposePlacement(khy::composePlacement(upright));
    EXPECT_EQ(u.pitchDegrees, 0.0f);
    EXPECT_EQ(u.rollDegrees, 0.0f);
    // Saved and read back: only the tilted one writes "pitch" and "roll".
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_tilt_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.models["sign.lua#1"] = p;
    out.models["sign.lua#2"] = upright;
    ASSERT_TRUE(out.save(file));
    nlohmann::json j;
    {
        std::ifstream in(file); // closed before the folder goes (Windows)
        j = nlohmann::json::parse(in);
    }
    EXPECT_TRUE(j["models"]["sign.lua#1"].contains("pitch"));
    EXPECT_FALSE(j["models"]["sign.lua#2"].contains("pitch"));
    EXPECT_FALSE(j["models"]["sign.lua#2"].contains("roll"));
    EditorOverrides read;
    ASSERT_TRUE(read.load(file));
    EXPECT_NEAR(read.models["sign.lua#1"].pitchDegrees, 20.0f, 1e-3f);
    EXPECT_NEAR(read.models["sign.lua#1"].rollDegrees, -35.0f, 1e-3f);
    EXPECT_EQ(read.models["sign.lua#2"].pitchDegrees, 0.0f);
    std::filesystem::remove_all(dir);
}

// Row 16: a 5 m road tile moved near another clicks corner to corner; one too far away is left where the handle put it.
TEST(EditorEdits, ATileNearAnotherSnapsCornerToCorner) {
    const glm::vec3 lo(-2.5f, 0.0f, -2.5f), hi(2.5f, 0.1f, 2.5f);
    const auto fixed = khy::boxCorners(lo, hi, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f)));
    EXPECT_NEAR(fixed[7].x, 2.5f, 1e-6f); // corner 7 = hi
    EXPECT_NEAR(fixed[7].y, 0.1f, 1e-6f);
    const glm::mat4 beside = glm::translate(glm::mat4(1.0f), glm::vec3(5.2f, 0.03f, 0.15f)); // 20 cm off the edge
    const auto moving = khy::boxCorners(lo, hi, beside);
    const std::vector<glm::vec3> mine(moving.begin(), moving.end()), theirs(fixed.begin(), fixed.end());
    glm::vec3 move(0.0f), at(0.0f);
    ASSERT_TRUE(khy::cornerSnap(mine, theirs, 0.5f, move, &at));
    const glm::vec3 placed = glm::vec3(beside[3]) + move;
    EXPECT_NEAR(placed.x, 5.0f, 1e-5f) << "edge to edge";
    EXPECT_NEAR(placed.y, 0.0f, 1e-5f);
    EXPECT_NEAR(placed.z, 0.0f, 1e-5f);
    glm::vec3 untouched(9.0f);
    const auto away = khy::boxCorners(lo, hi, glm::translate(glm::mat4(1.0f), glm::vec3(6.0f, 0.0f, 0.0f)));
    EXPECT_FALSE(khy::cornerSnap(std::vector<glm::vec3>(away.begin(), away.end()), theirs, 0.5f, untouched));
    EXPECT_EQ(untouched, glm::vec3(9.0f));
}

// G899: the script models moved into the scene are saved by their bake keys, and an older file has none.
TEST(EditorEdits, ModelsMovedIntoTheSceneReadBack) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_baked_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.bakedModels = { "town1.lua SM_Env_Road_01.fbx@12034,2,-5310", "town1.lua SM_Env_Tree_02.fbx@-50,0,75" };
    out.removedBodies = { "1200,-25,300,300,25,2000," };
    out.bakedLights = { "town1.lua light@120,410,-50" };
    out.materialColours["editor#4"] = { { 0, glm::vec3(0.9f, 0.2f, 0.1f) }, { 2, glm::vec3(0.0f, 0.5f, 1.0f) } };
    out.terrain = { { "size", { 300.0f } }, { "pos", { -150.0f, 0.0f, -150.0f } }, { "ridged", { 1.0f } } }; // the Terrain row
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.bakedModels, out.bakedModels);
    EXPECT_EQ(in.removedBodies, out.removedBodies);
    EXPECT_EQ(in.bakedLights, out.bakedLights);
    ASSERT_EQ(in.materialColours.count("editor#4"), 1u);
    EXPECT_EQ(in.materialColours["editor#4"], out.materialColours["editor#4"]);
    EXPECT_EQ(in.terrain, out.terrain);
    std::ofstream(file) << R"({"models": {}})";
    EditorOverrides older;
    ASSERT_TRUE(older.load(file, &error)) << error;
    EXPECT_TRUE(older.bakedModels.empty());
    EXPECT_TRUE(older.bakedLights.empty());
    std::ofstream(file) << R"({"materialColours": {"editor#4": {"body": [1, 0, 0]}}})";
    EditorOverrides bad;
    EXPECT_FALSE(bad.load(file, &error)) << "a material is a number";
    std::ofstream(file) << R"({"terrain": {"size": "big"}})";
    EditorOverrides badLand;
    EXPECT_FALSE(badLand.load(file, &error)) << "a terrain setting is a number or [x, y, z]";
    EXPECT_NE(error.find("terrain.size"), std::string::npos) << error;
    std::filesystem::remove_all(dir);
}

TEST(EditorEdits, SavedPlacementsReadBackAndABadFileIsRefused) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_edits_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides none;
    EXPECT_TRUE(none.load(file)); // no file yet: no edits
    EXPECT_TRUE(none.models.empty());
    EditorOverrides out;
    PlacedOverride p;
    p.position = { 4.0f, 0.0f, 2.0f };
    p.yawDegrees = 45.0f;
    p.tint = { 1.0f, 0.5f, 0.25f };
    p.visible = false;
    out.models["level.lua#3"] = p;
    khy::LightOverride lamp;
    lamp.position = { 1.0f, 2.5f, -1.0f };
    lamp.color = { 1.0f, 0.8f, 0.6f };
    lamp.intensity = 3.0f;
    lamp.range = 7.5f;
    out.lights["level.lua light#1"] = lamp;
    out.groups["level.lua#3"] = "Town/Shop 3"; // task 158-3: the editor's Put in group
    out.added["editor#1"] = "POLYGON_Town/SM_Prop_Crate_01"; // task 158-4: placed from the asset browser
    out.models["editor#1"] = p;
    out.textures["level.lua#3"] = "POLYGON_Dungeon/Textures/Dungeon_Texture_01_B.png"; // task 158-7: one copy's texture
    out.assetTextures["POLYGON_Town/SM_Prop_Crate_01"] = "textures/crate_red.png";       // ... every copy of an asset
    out.locked = { "level.lua#3", "level.lua light#1" }; // the Scene tree's padlock
    out.scene = "level_2"; // the open scene of the editor's (its things are in scenes/level_2.scene.json)
    out.hasWires = true; // task 77: the scene's wires ride in the scene file
    khy::Wire wr;
    wr.from = "pad"; wr.output = "onEnter"; wr.to = "door"; wr.input = "open"; wr.delay = 0.5f;
    out.wires.push_back(wr);
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    ASSERT_EQ(in.models.count("level.lua#3"), 1u);
    EXPECT_EQ(in.scene, "level_2");
    ASSERT_TRUE(in.hasWires);
    ASSERT_EQ(in.wires.size(), 1u);
    EXPECT_EQ(in.wires[0].input, "open");
    EXPECT_FLOAT_EQ(in.wires[0].delay, 0.5f);
    const PlacedOverride& r = in.models["level.lua#3"];
    EXPECT_FLOAT_EQ(r.position.x, 4.0f);
    EXPECT_FLOAT_EQ(r.yawDegrees, 45.0f);
    EXPECT_FLOAT_EQ(r.tint.z, 0.25f);
    EXPECT_FALSE(r.visible);
    ASSERT_EQ(in.lights.count("level.lua light#1"), 1u);
    EXPECT_FLOAT_EQ(in.lights["level.lua light#1"].range, 7.5f);
    EXPECT_FLOAT_EQ(in.lights["level.lua light#1"].position.y, 2.5f);
    ASSERT_EQ(in.groups.count("level.lua#3"), 1u);
    EXPECT_EQ(in.groups["level.lua#3"], "Town/Shop 3");
    ASSERT_EQ(in.added.count("editor#1"), 1u);
    EXPECT_EQ(in.added["editor#1"], "POLYGON_Town/SM_Prop_Crate_01");
    EXPECT_FLOAT_EQ(in.models["editor#1"].position.x, 4.0f);
    EXPECT_EQ(in.textures["level.lua#3"], "POLYGON_Dungeon/Textures/Dungeon_Texture_01_B.png");
    EXPECT_EQ(in.assetTextures["POLYGON_Town/SM_Prop_Crate_01"], "textures/crate_red.png");
    EXPECT_EQ(in.locked, (std::set<std::string>{ "level.lua light#1", "level.lua#3" }));
    std::ofstream(file) << R"({"models": {"a.lua#1": {"position": [1, 2]}}})";
    EXPECT_FALSE(in.load(file, &error));
    EXPECT_NE(error.find("a.lua#1"), std::string::npos);
    EXPECT_TRUE(in.models.empty());
    std::filesystem::remove_all(dir);
}

// G101: a script hides a thing in Play; F2 back to the editor shows it again (Shown ticked, the eye open), so Save keeps the
// scene as it was edited. Only what changed is set back; things made in Play or gone since are left alone.
TEST(EditorEdits, StoppingPlayPutsShownBack) {
    std::map<uint32_t, bool> scene = { { 1, true }, { 2, true }, { 3, false }, { 4, true } };
    khy::PlayRestore restore;
    EXPECT_FALSE(restore.playing());
    restore.start(scene);
    EXPECT_TRUE(restore.playing());
    scene[1] = false; // models.visible(crate, false) in Play
    scene[3] = true;  // a hidden one shown in Play
    scene.erase(4);   // removed in Play
    scene[9] = false; // made in Play
    auto back = restore.stop([&](uint32_t id, bool& now) {
        const auto it = scene.find(id);
        if (it == scene.end()) return false;
        now = it->second;
        return true;
    });
    EXPECT_EQ(back, (std::vector<std::pair<uint32_t, bool>>{ { 1, true }, { 3, false } }));
    for (const auto& [id, was] : back) scene[id] = was;
    EXPECT_TRUE(scene[1]) << "Shown again after F2";
    EXPECT_FALSE(scene[3]);
    EXPECT_FALSE(restore.playing());
    EXPECT_TRUE(restore.stop([](uint32_t, bool&) { return true; }).empty()) << "a second stop has nothing to put back";
}

// Kees 2026-11-26: a model's own icon and colour, and a group's colour, are kept by Save; an icon is saved by its name
// and every one of the 6000+ Tabler icons is found by it.
TEST(EditorEdits, IconsAndColoursOfOnesOwnAreSavedAndFoundByName) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_icons_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.icons["editor#2"] = { "camera", "#ff8800" };
    out.icons["level.lua#4"] = { "", "#00aaff" }; // a colour only: the kind's icon stays
    out.groupInfo["Park/Oaks"] = { "0123456789abcdef", "tree", "#33cc66", "" };
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    ASSERT_EQ(in.icons.size(), 2u);
    EXPECT_EQ(in.icons["editor#2"].icon, "camera");
    EXPECT_EQ(in.icons["editor#2"].colour, "#ff8800");
    EXPECT_EQ(in.icons["level.lua#4"].icon, "");
    EXPECT_EQ(in.groupInfo["Park/Oaks"].icon, "tree");
    EXPECT_EQ(in.groupInfo["Park/Oaks"].colour, "#33cc66");
    std::filesystem::remove_all(dir);

    EXPECT_GT(khy::ui::namedIcons().size(), 6000u);
    for (const char* n : { "folder", "tree", "camera", "cube", "star-filled", "sword", "droplet" }) EXPECT_TRUE(khy::ui::iconByName(n)) << n;
    EXPECT_FALSE(khy::ui::iconByName("no-such-icon"));
    const auto cam = khy::ui::iconByName("camera");
    if (!cam) FAIL() << "nothing there";
    EXPECT_STREQ(khy::ui::iconName(*cam), "camera");
    EXPECT_EQ(cam->code, khy::ui::icons::tb::Camera.code);
}

// E9 and E10 (Kees's b68 review): nesting and scene cameras are kept with the scene; a loop typed into the file is cut.
TEST(EditorEdits, ParentsAndSceneCamerasReadBackAndALoopIsCut) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_nesting_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.parents["editor#2"] = "editor#1";
    out.parents["editor#3"] = "editor#2"; // a grandchild
    out.cameras["editor#4"] = { 55.0f, -12.5f };
    out.cameras["editor#5"] = { 0.0f, 0.0f }; // nothing of its own: not written
    out.viewCamera = "editor#4";
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.parents, out.parents);
    ASSERT_EQ(in.cameras.count("editor#4"), 1u);
    EXPECT_FLOAT_EQ(in.cameras["editor#4"].fovDegrees, 55.0f);
    EXPECT_FLOAT_EQ(in.cameras["editor#4"].pitchDegrees, -12.5f);
    EXPECT_EQ(in.viewCamera, "editor#4");
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << R"({"parents": {"a": "b", "b": "a", "c": "a", "d": "d"}})";
    }
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.parents.count("d"), 0u); // its own parent
    EXPECT_EQ(in.parents.size(), 2u);    // one link of the a-b loop cut, c kept
    EXPECT_EQ(in.parents.at("c"), "a");
    EXPECT_TRUE(in.viewCamera.empty());
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << R"({"cameras": {"x": {"fov": "wide"}}})";
    }
    EXPECT_FALSE(in.load(file, &error));
    std::filesystem::remove_all(dir);
}

// G293: a child its parent character holds ("Held in" in the Inspector) is kept with the placed models; an empty one is not.
TEST(EditorEdits, HeldInAHandReadsBackAndAnEmptyOneIsDropped) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_held_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.parents["editor#2"] = "editor#1";
    out.held["editor#2"] = "left hand";
    out.held["editor#3"] = "clipboard_slot";
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.held, out.held);
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << R"({"held": {"a": "right hand", "b": ""}})";
    }
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.held.size(), 1u);
    EXPECT_EQ(in.held.at("a"), "right hand");
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << R"({"held": {"a": 3}})";
    }
    EXPECT_FALSE(in.load(file, &error));
    std::filesystem::remove_all(dir);
}

// G930: an invisible collider is named for what it is: a 120 m slab is a floor, an upright one a wall on its side of
// the level's middle (north is -z), a turned slab by where its thin side faces, and a chunky one a block.
TEST(EditorEdits, AnInvisibleColliderIsNamedForWhatItIs) {
    const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 middle(0.0f, 2.0f, 0.0f);
    EXPECT_EQ(khy::colliderName(glm::vec3(0.0f, -0.25f, 0.0f), none, glm::vec3(60.0f, 0.25f, 60.0f), middle), "Floor");
    EXPECT_EQ(khy::colliderName(glm::vec3(0.0f, 8.0f, 0.0f), none, glm::vec3(60.0f, 0.25f, 60.0f), middle), "Ceiling");
    EXPECT_EQ(khy::colliderName(glm::vec3(0.0f, 2.0f, -60.0f), none, glm::vec3(60.0f, 4.0f, 0.5f), middle), "Wall north");
    EXPECT_EQ(khy::colliderName(glm::vec3(0.0f, 2.0f, 60.0f), none, glm::vec3(60.0f, 4.0f, 0.5f), middle), "Wall south");
    EXPECT_EQ(khy::colliderName(glm::vec3(60.0f, 2.0f, 0.0f), none, glm::vec3(0.5f, 4.0f, 60.0f), middle), "Wall east");
    EXPECT_EQ(khy::colliderName(glm::vec3(-60.0f, 2.0f, 0.0f), none, glm::vec3(0.5f, 4.0f, 60.0f), middle), "Wall west");
    // A wall made thin along z, turned a quarter about up: its thin side faces x now.
    const glm::quat quarter = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    EXPECT_EQ(khy::colliderName(glm::vec3(-60.0f, 2.0f, 0.0f), quarter, glm::vec3(60.0f, 4.0f, 0.5f), middle), "Wall west");
    EXPECT_EQ(khy::colliderName(glm::vec3(5.0f, 1.0f, 5.0f), none, glm::vec3(1.0f, 1.0f, 0.8f), middle), "Block");
}

// G930: a script's static box made bigger in the editor keeps its size (by the box's key) through Save and load; a
// size that is not above 0 is left out.
TEST(EditorEdits, ABoxMadeBiggerInTheEditorReadsBack) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_sized_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.sizedBodies["0,-25,0,6000,25,6000,"] = { 30.0f, 0.25f, 30.0f };
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.sizedBodies, out.sizedBodies);
    std::ofstream(file) << R"({"sizedBodies": {"a": [1, 0, 1], "b": [1, 2], "c": [0.5, 0.5, 0.5]}})";
    EditorOverrides bad;
    ASSERT_TRUE(bad.load(file, &error)) << error;
    ASSERT_EQ(bad.sizedBodies.size(), 1u);
    EXPECT_EQ(bad.sizedBodies.count("c"), 1u);
    std::filesystem::remove_all(dir);
}

// G924: the settle check finds props placed into each other (they burst out on Play), not ones resting on a floor,
// not two pieces of one breakable, not two walls that never move, and not a turned box whose bounds only meet.
TEST(EditorEdits, TheSettleCheckFindsPropsPlacedIntoEachOther) {
    using khy::OverlapBox;
    const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::quat eighth = glm::angleAxis(glm::radians(45.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    std::vector<OverlapBox> boxes;
    boxes.push_back({ glm::vec3(0.0f, -0.25f, 0.0f), none, glm::vec3(5.0f, 0.25f, 5.0f), 0, false }); // 0: the floor
    boxes.push_back({ glm::vec3(0.0f, 0.5f, 0.0f), none, glm::vec3(0.5f), 0, true });                  // 1: a crate on it
    boxes.push_back({ glm::vec3(0.6f, 0.5f, 0.0f), none, glm::vec3(0.5f), 0, true });                  // 2: a crate in crate 1
    boxes.push_back({ glm::vec3(20.0f, 1.0f, 0.0f), none, glm::vec3(1.0f), 7, true });                 // 3, 4: one breakable's pieces
    boxes.push_back({ glm::vec3(20.5f, 1.0f, 0.0f), none, glm::vec3(1.0f), 7, true });
    boxes.push_back({ glm::vec3(40.0f, 1.0f, 0.0f), none, glm::vec3(1.0f), 0, false });                // 5, 6: two walls in each other
    boxes.push_back({ glm::vec3(40.5f, 1.0f, 0.0f), none, glm::vec3(1.0f), 0, false });
    boxes.push_back({ glm::vec3(60.0f, 0.5f, 0.0f), none, glm::vec3(0.5f), 0, true });                 // 7, 8: bounds meet, boxes don't
    boxes.push_back({ glm::vec3(60.95f, 0.5f, 0.95f), eighth, glm::vec3(0.5f), 0, true });
    const auto pairs = khy::overlappingBoxes(boxes, 0.03f);
    ASSERT_EQ(pairs.size(), 1u);
    EXPECT_EQ(pairs[0], std::make_pair(size_t(1), size_t(2)));
    // Turned so a corner goes into the other: found.
    boxes[8].centre = glm::vec3(61.1f, 0.5f, 0.0f);
    const auto again = khy::overlappingBoxes(boxes, 0.03f);
    ASSERT_EQ(again.size(), 2u);
    EXPECT_EQ(again[1], std::make_pair(size_t(7), size_t(8)));
    // f6489df32 check: things the physics has settled (asleep: on an invisible floor, rubble lying on rubble) are not
    // found, however their boxes meet; one held still by the editor in a resting one still is.
    boxes[2].resting = true;
    boxes[8].resting = true;
    const auto settled = khy::overlappingBoxes(boxes, 0.03f);
    ASSERT_EQ(settled.size(), 2u); // crate 1 still moves into the resting crate 2, and crate 7 into 8
    boxes[1].resting = true;
    boxes[7].resting = true;
    EXPECT_TRUE(khy::overlappingBoxes(boxes, 0.03f).empty()); // all of them settled: nothing bursts apart
}

// Kees 19 Dec (a gentle settle): Ease apart pushes each overlap out along its shallowest way, a fixed box holding still and
// two moving ones taking half each; a breakable's pieces move together; walls that never move stay; nothing is left inside.
TEST(EditorEdits, EaseApartPushesOverlapsOutTheShallowWay) {
    using khy::OverlapBox;
    const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
    std::vector<OverlapBox> boxes;
    boxes.push_back({ glm::vec3(0.0f, -0.25f, 0.0f), none, glm::vec3(5.0f, 0.25f, 5.0f), 0, false }); // 0: the floor
    boxes.push_back({ glm::vec3(0.0f, 0.4f, 0.0f), none, glm::vec3(0.5f), 0, true });                  // 1: a crate 10 cm in it
    boxes.push_back({ glm::vec3(10.0f, 0.5f, 0.0f), none, glm::vec3(0.5f), 0, true });                 // 2, 3: crates 20 cm into each other
    boxes.push_back({ glm::vec3(10.8f, 0.5f, 0.0f), none, glm::vec3(0.5f), 0, true });
    boxes.push_back({ glm::vec3(20.0f, 1.0f, 0.0f), none, glm::vec3(1.0f), 7, true });                 // 4, 5: one breakable's pieces
    boxes.push_back({ glm::vec3(20.5f, 1.0f, 0.0f), none, glm::vec3(1.0f), 7, true });
    boxes.push_back({ glm::vec3(21.8f, 1.0f, 0.0f), none, glm::vec3(0.5f), 0, true });                 // 6: a crate 20 cm into piece 5
    boxes.push_back({ glm::vec3(40.0f, 1.0f, 0.0f), none, glm::vec3(1.0f), 0, false });                // 7, 8: two walls in each other
    boxes.push_back({ glm::vec3(40.5f, 1.0f, 0.0f), none, glm::vec3(1.0f), 0, false });
    const glm::vec3 up = khy::pushApart(boxes[0], boxes[1], 0.005f);
    EXPECT_NEAR(up.y, 0.105f, 1e-4f);
    EXPECT_NEAR(glm::length(up), 0.105f, 1e-4f) << "straight up, the shallow way";
    EXPECT_EQ(khy::pushApart(boxes[0], boxes[2], 0.005f), glm::vec3(0.0f)) << "boxes that don't meet get no push";

    const std::vector<glm::vec3> moved = khy::easeApart(boxes, 0.03f);
    ASSERT_EQ(moved.size(), boxes.size());
    EXPECT_EQ(moved[0], glm::vec3(0.0f)) << "the floor never moves";
    EXPECT_NEAR(moved[1].y, 0.105f, 1e-4f);
    EXPECT_NEAR(moved[2].x, -0.1025f, 1e-4f);
    EXPECT_NEAR(moved[3].x, 0.1025f, 1e-4f);
    EXPECT_NEAR(moved[4].x, -0.1025f, 1e-4f) << "the piece that wasn't touched moves with its breakable";
    EXPECT_NEAR(moved[5].x, -0.1025f, 1e-4f);
    EXPECT_NEAR(moved[6].x, 0.1025f, 1e-4f);
    EXPECT_EQ(moved[7], glm::vec3(0.0f));
    EXPECT_EQ(moved[8], glm::vec3(0.0f));
    for (size_t i = 0; i < boxes.size(); ++i) boxes[i].centre += moved[i];
    EXPECT_TRUE(khy::overlappingBoxes(boxes, 0.03f).empty());
    EXPECT_TRUE(khy::easeApart(boxes, 0.03f) == std::vector<glm::vec3>(boxes.size(), glm::vec3(0.0f))) << "eased once, nothing moves again";
}

// G906: breakables moved into the scene are kept as their wreck files, read back in order.
TEST(EditorEdits, BreakablesMovedIntoTheSceneReadBack) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_editor_wrecks_test";
    std::filesystem::remove_all(dir);
    const std::filesystem::path file = EditorOverrides::fileIn(dir);
    EditorOverrides out;
    out.sceneWrecks = { { "scenes/parts/break_town_lua_1200_0_300_812.json", "break:town.lua@1200,0,300:812" },
                        { "scenes/parts/break_shed_lua_5_0_7_40.json", "break:shed.lua@5,0,7:40" } };
    out.removedBodies = { "break:town.lua@1200,0,300:812", "break:shed.lua@5,0,7:40" };
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    EXPECT_EQ(in.sceneWrecks, out.sceneWrecks);
    EXPECT_EQ(in.removedBodies, out.removedBodies);
    std::filesystem::remove_all(dir);
}

// G926: the Assets list says where a model's pivot sits (Synty road tiles turn about a corner).
TEST(EditorEdits, APivotIsNamedByWhereItSitsInTheModelsBox) {
    EXPECT_EQ(khy::pivotSpot(glm::vec3(0.0f), glm::vec3(3.86f, 0.1f, 3.86f)), "bottom corner"); // a Synty road tile
    EXPECT_EQ(khy::pivotSpot(glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 1.0f, 0.5f)), "bottom middle"); // a crate
    EXPECT_EQ(khy::pivotSpot(glm::vec3(-1.0f), glm::vec3(1.0f)), "middle");
    EXPECT_EQ(khy::pivotSpot(glm::vec3(-2.0f, 0.0f, 0.0f), glm::vec3(2.0f, 3.0f, 0.2f)), "bottom edge"); // a wall on its back face
    EXPECT_EQ(khy::pivotSpot(glm::vec3(-0.5f, -1.0f, -0.5f), glm::vec3(0.5f, 0.0f, 0.5f)), "top middle"); // a lamp hanging down
    EXPECT_EQ(khy::pivotSpot(glm::vec3(1.0f, 0.0f, 1.0f), glm::vec3(2.0f, 1.0f, 2.0f)), "outside");
}

// BUILD 19 Dec (proof 47-A): a group of a mixer model and two lamps read "Group 1 model" in its Inspector.
TEST(EditorEdits, AGroupSaysEveryKindItHolds) {
    EXPECT_EQ(khy::groupContentsText(1, 2), "1 model, 2 lights");
    EXPECT_EQ(khy::groupContentsText(3, 0), "3 models");
    EXPECT_EQ(khy::groupContentsText(0, 1), "1 light");
    EXPECT_EQ(khy::groupContentsText(0, 0), "empty");
}

// Row 39 recheck on a5bb6ba30: a tab drawn as its icon alone is titled "<icon>###Rigid bodies (Jolt)", and its tooltip
// took everything up to the first space as the icon, so it showed "###Rigid". The icon stops at the id as well.
TEST(EditorUi, ATabsTooltipIconNeverTakesTheWindowsId) {
    namespace tb = khy::ui::icons::tb;
    const std::string icon = khy::ui::utf8(tb::BoxMultiple).s;
    EXPECT_EQ(khy::ui::titleIcon(khy::ui::title(tb::BoxMultiple, "Rigid bodies (Jolt)").c_str()), icon);
    EXPECT_EQ(khy::ui::titleIcon((icon + "###Rigid bodies (Jolt)").c_str()), icon); // the icon-only tab
    EXPECT_EQ(khy::ui::titleIcon((icon + "###Rigid").c_str()), icon);
    EXPECT_EQ(khy::ui::titleIcon("Performance###Performance"), "");
    EXPECT_EQ(khy::ui::titleIcon(""), "");
    EXPECT_EQ(khy::ui::titleIcon(nullptr), "");
}

// G922 (shadow desktop on f6489df32): "road 01" and "env road" found 0 of 2995 models, "road" found 30.
TEST(EditorEdits, AFilterFindsEveryWordInAnyOrder) {
    const std::string row = "SM_Env_Road_01 POLYGON_Town Roads";
    EXPECT_TRUE(khy::matchesEveryWord(row, "road 01"));
    EXPECT_TRUE(khy::matchesEveryWord(row, "env road"));
    EXPECT_TRUE(khy::matchesEveryWord(row, "ROAD  town ")); // any case, extra spaces
    EXPECT_FALSE(khy::matchesEveryWord(row, "road 02"));
    EXPECT_TRUE(khy::matchesEveryWord(row, ""));
    EXPECT_TRUE(khy::matchesEveryWord(row, "   "));
    // The Scene tree's rows (name, kind group) match the same way (f6cf67b52 check: "sign road" found nothing there).
    EXPECT_TRUE(khy::matchesEveryWord("SM_Prop_Sign_Road_01 #212 Models", "sign road"));
    EXPECT_TRUE(khy::matchesEveryWord("SM_Prop_Sign_Road_01 #212 Models", "models sign"));
    EXPECT_FALSE(khy::matchesEveryWord("SM_Prop_Sign_Road_01 #212 Models", "sign bush"));
}
