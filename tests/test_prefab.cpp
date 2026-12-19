// Prefab files (task 158-5, khy/Prefab.h): read, written back the same, refused with a reason, parts placed on a copy.
#include "TestEnv.h"
#include "khy/Prefab.h"
#include "khy/PrefabScriptRules.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <filesystem>
#include <fstream>

using namespace khy;

namespace {
const char* kTorch = R"({
  "model": "models/torch.obj",
  "parts": [
    { "name": "glow", "kind": "light", "pos": [0, 0.68, 0], "color": [1, 0.6, 0.3], "intensity": 3, "range": 6 },
    { "name": "flame", "kind": "effect", "pos": [0, 0.6, 0], "asset": "torch" },
    { "name": "grip", "kind": "socket", "pos": [0, 0.2, 0], "rot": [0, 90, 0] },
    { "kind": "origin", "pos": [0, 0.62, 0] }
  ]
})";
// G103: a shape's own colour is kept in the prefab ("shape" "colour"), so picking yellow makes it yellow (Tint multiplies).
TEST(Prefab, ShapeColourRoundTrips) {
    khy::prefab::Prefab p;
    p.name = "sphere";
    p.model = "assets/shapes/sphere.obj";
    p.shape.kind = "sphere";
    EXPECT_EQ(khy::prefab::toJson(p).find("colour"), std::string::npos); // none set: the kind's own colour, and the .mtl may be edited by hand
    p.shape.hasColour = true;
    p.shape.colour = glm::vec3(1.0f, 0.9f, 0.1f);
    const std::string text = khy::prefab::toJson(p);
    ASSERT_NE(text.find("colour"), std::string::npos);
    khy::prefab::Prefab back;
    std::string why;
    ASSERT_TRUE(khy::prefab::fromJson(text, back, &why)) << why;
    EXPECT_TRUE(back.shape.hasColour);
    EXPECT_NEAR(back.shape.colour.y, 0.9f, 1e-3f);
    ASSERT_TRUE(khy::prefab::fromJson(R"({"name":"sphere","model":"assets/shapes/sphere.obj","shape":{"kind":"sphere","colour":[2,-1,0.5]}})", back, &why)) << why;
    EXPECT_EQ(back.shape.colour, glm::vec3(1.0f, 0.0f, 0.5f)); // kept within 0 to 1
}

} // namespace

TEST(Prefab, AFileReadsWithItsPartsAndWritesBackTheSame) {
    prefab::Prefab p;
    p.name = "torch";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(kTorch, p, &why)) << why;
    EXPECT_EQ(p.model, "models/torch.obj");
    ASSERT_EQ(p.parts.size(), 4u);
    EXPECT_EQ(p.parts[0].kind, prefab::PartKind::Light);
    EXPECT_FLOAT_EQ(p.parts[0].range, 6.0f);
    EXPECT_EQ(p.parts[1].asset, "torch");
    EXPECT_EQ(p.parts[3].name, "origin"); // a part without a name gets its kind's
    EXPECT_EQ(p.find("grip"), 2);
    EXPECT_EQ(p.find("nope"), -1);
    EXPECT_EQ(p.uniqueName("grip"), "grip2");
    // Out and in again: the same prefab.
    prefab::Prefab again;
    again.name = "torch";
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    EXPECT_EQ(prefab::toJson(again), prefab::toJson(p));
    EXPECT_EQ(again.parts[2].rotationDegrees, glm::vec3(0.0f, 90.0f, 0.0f));
}

TEST(Prefab, ALightPartKeepsItsSquareFalloff) {
    // G899: a script's street lamp (light.point inverseSquare) moved into the scene keeps its pool of light.
    prefab::Prefab p;
    p.name = "scene_light";
    p.model = "assets/shapes/marker.obj";
    prefab::Part light;
    light.name = "light";
    light.kind = prefab::PartKind::Light;
    EXPECT_EQ(prefab::toJson(p).find("inverseSquare"), std::string::npos);
    p.parts.push_back(light);
    EXPECT_EQ(prefab::toJson(p).find("inverseSquare"), std::string::npos) << "off: left out, older files read the same";
    p.parts[0].inverseSquare = true;
    prefab::Prefab back;
    back.name = p.name;
    std::string why;
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), back, &why)) << why;
    ASSERT_EQ(back.parts.size(), 1u);
    EXPECT_TRUE(back.parts[0].inverseSquare);
}

TEST(Prefab, ABadFileIsRefusedWithTheReason) {
    prefab::Prefab p;
    std::string why;
    EXPECT_FALSE(prefab::fromJson("[1, 2]", p, &why));
    EXPECT_FALSE(prefab::fromJson(R"({"parts": []})", p, &why));
    EXPECT_NE(why.find("model"), std::string::npos);
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "laser"}]})", p, &why));
    EXPECT_NE(why.find("laser"), std::string::npos);
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "effect"}]})", p, &why)); // no asset
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "origin"}, {"name": "x", "kind": "socket"}]})", p, &why));
    EXPECT_NE(why.find("two parts"), std::string::npos);
}

TEST(Prefab, PartsFollowTheCopyItsTurnAndPlace) {
    prefab::Part grip;
    grip.kind = prefab::PartKind::Socket;
    grip.position = glm::vec3(0.0f, 0.2f, 0.5f);
    // A copy at (10, 0, 0) turned 90 degrees about up: the part's +z becomes +x.
    const glm::mat4 copy = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f)), glm::radians(90.0f), glm::vec3(0, 1, 0));
    const glm::vec3 at = glm::vec3(prefab::partWorld(copy, grip)[3]);
    EXPECT_NEAR(at.x, 10.5f, 1e-4f);
    EXPECT_NEAR(at.y, 0.2f, 1e-4f);
    EXPECT_NEAR(at.z, 0.0f, 1e-4f);
}

TEST(Prefab, TheLibraryReadsAFolderSeesChangesAndSaves) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_prefab_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    { std::ofstream(dir / "torch.prefab.json") << kTorch; }
    { std::ofstream(dir / "broken.prefab.json") << "{"; }
    { std::ofstream(dir / "notes.txt") << "not a prefab"; }
    prefab::Library lib;
    lib.setFolder(dir);
    EXPECT_TRUE(lib.refresh());
    ASSERT_NE(lib.get("torch"), nullptr);
    EXPECT_EQ(lib.names().size(), 1u);
    EXPECT_EQ(lib.problems().count("broken.prefab.json"), 1u);
    EXPECT_FALSE(lib.refresh()); // nothing changed
    prefab::Prefab lamp = *lib.get("torch");
    lamp.name = "lamp";
    lamp.parts.resize(1);
    std::string why;
    ASSERT_TRUE(lib.save(lamp, &why)) << why;
    EXPECT_TRUE(std::filesystem::exists(dir / "lamp.prefab.json"));
    prefab::Library other;
    other.setFolder(dir);
    other.refresh();
    ASSERT_NE(other.get("lamp"), nullptr);
    EXPECT_EQ(other.get("lamp")->parts.size(), 1u);
    std::filesystem::remove(dir / "torch.prefab.json");
    EXPECT_TRUE(other.refresh());
    EXPECT_EQ(other.get("torch"), nullptr);
    std::filesystem::remove_all(dir);
}

TEST(Prefab, WiresInAPrefabReadAndWriteBack) {
    prefab::Prefab p;
    p.name = "torch";
    std::string why;
    const char* text = R"({ "model": "m.obj", "parts": [ { "name": "glow", "kind": "light" } ],
      "wires": [ { "from": "self", "output": "onUse", "to": "glow", "input": "toggle", "delay": 0.25, "once": true } ] })";
    ASSERT_TRUE(prefab::fromJson(text, p, &why)) << why;
    ASSERT_EQ(p.wires.size(), 1u);
    EXPECT_EQ(p.wires[0].to, "glow");
    EXPECT_FLOAT_EQ(p.wires[0].delay, 0.25f);
    EXPECT_TRUE(p.wires[0].once);
    prefab::Prefab again;
    again.name = "torch";
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    ASSERT_EQ(again.wires.size(), 1u);
    EXPECT_EQ(again.wires[0].input, "toggle");
}

TEST(Prefab, APrefabInsideAPrefabReadsAndWritesBack) {
    // Scenes in scenes (Kees 2026-11-24): a guard prefab holding the torch prefab, at its own place, turn and scale.
    const char* guard = R"({
      "model": "models/guard.glb",
      "parts": [ { "name": "torch", "kind": "prefab", "pos": [0.3, 1.1, 0.2], "rot": [0, 45, 0], "asset": "wall_torch", "scale": 0.8 } ]
    })";
    prefab::Prefab p;
    p.name = "guard";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(guard, p, &why)) << why;
    ASSERT_EQ(p.parts.size(), 1u);
    EXPECT_EQ(p.parts[0].kind, prefab::PartKind::Prefab);
    EXPECT_EQ(p.parts[0].asset, "wall_torch");
    EXPECT_FLOAT_EQ(p.parts[0].scale, 0.8f);
    prefab::Prefab again;
    ASSERT_TRUE(prefab::fromJson(prefab::toJson(p), again, &why)) << why;
    EXPECT_EQ(prefab::toJson(again), prefab::toJson(p));
    EXPECT_FALSE(prefab::fromJson(R"({"model": "a", "parts": [{"name": "x", "kind": "prefab"}]})", p, &why)); // which prefab?
    EXPECT_NE(why.find("asset"), std::string::npos);
}

// Make from the mesh (task 183): the fitted parts are kept in the prefab file and read back the same.
TEST(Prefab, FittedColliderPartsRoundTrip) {
    prefab::Prefab p;
    p.name = "post";
    p.model = "assets/post.glb";
    p.collider.on = true;
    p.collider.shape = prefab::ColliderShape::Fitted;
    p.collider.autoFit = false;
    p.collider.center = glm::vec3(0.0f, 1.0f, 0.0f);
    shapefit::Frustum a;
    a.centre = glm::vec3(0.0f, 0.5f, 0.0f);
    a.half = glm::vec3(0.4f, 0.5f, 0.4f);
    shapefit::Frustum b;
    b.centre = glm::vec3(0.0f, 1.5f, 0.0f);
    b.half = glm::vec3(0.2f, 0.3f, 1.0f);
    b.rotation = glm::normalize(glm::angleAxis(0.6f, glm::vec3(1.0f, 0.0f, 0.0f)));
    b.roundness = 1.0f;
    b.taper = 0.4f;
    p.collider.parts = { a, b };
    const std::string text = prefab::toJson(p);
    EXPECT_NE(text.find("\"fitted\""), std::string::npos);
    prefab::Prefab back;
    back.name = "post";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(text, back, &why)) << why;
    EXPECT_EQ(prefab::toJson(back), text);
    ASSERT_EQ(back.collider.parts.size(), 2u);
    EXPECT_EQ(back.collider.shape, prefab::ColliderShape::Fitted);
    EXPECT_NEAR(back.collider.parts[1].taper, 0.4f, 1e-3f);
    EXPECT_NEAR(back.collider.parts[1].roundness, 1.0f, 1e-3f);
    EXPECT_NEAR(back.collider.parts[1].half.z, 1.0f, 1e-3f);
    EXPECT_NEAR(glm::dot(back.collider.parts[1].rotation, b.rotation), 1.0f, 1e-3f);
    // Wrong things in the file are put right, not trusted: a flat part, a huge taper, a rotation that is nothing.
    const std::string bad = R"({"model":"a.glb","collider":{"shape":"fitted","parts":[{"half":[0,0,0],"taper":5,"rot":[0,0,0,0]}]}})";
    prefab::Prefab odd;
    odd.name = "odd";
    ASSERT_TRUE(prefab::fromJson(bad, odd, &why)) << why;
    ASSERT_EQ(odd.collider.parts.size(), 1u);
    EXPECT_GT(odd.collider.parts[0].half.x, 0.0f);
    EXPECT_LE(odd.collider.parts[0].taper, 0.9f);
    EXPECT_NEAR(glm::length(odd.collider.parts[0].rotation), 1.0f, 1e-4f);
}

// A fitted hull part (a prism's exact collider, ShapeFit) is written as its corners and read back as the same hull.
TEST(Prefab, AFittedHullPartRoundTripsAsItsCorners) {
    prefab::Prefab p;
    p.name = "tent";
    p.model = "assets/shapes/triangle.obj";
    p.collider.on = true;
    p.collider.shape = prefab::ColliderShape::Fitted;
    p.collider.autoFit = false;
    p.collider.parts = { shapefit::hullPart({ { -0.5f, 0, 0.5f }, { 0.5f, 0, 0.5f }, { 0, 1, 0.5f }, { -0.5f, 0, -0.5f }, { 0.5f, 0, -0.5f }, { 0, 1, -0.5f } }) };
    ASSERT_EQ(p.collider.parts[0].points.size(), 6u);
    const std::string text = prefab::toJson(p);
    EXPECT_NE(text.find("\"points\""), std::string::npos);
    prefab::Prefab back;
    back.name = "tent";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(text, back, &why)) << why;
    EXPECT_EQ(prefab::toJson(back), text);
    ASSERT_EQ(back.collider.parts.size(), 1u);
    EXPECT_EQ(back.collider.parts[0].points.size(), 6u);
    EXPECT_EQ(back.collider.parts[0].planes.size(), 5u);
    EXPECT_EQ(shapefit::collider(back.collider.parts[0]).kind, shapefit::Collider::Kind::Hull);
    // Flat or too few corners: not a part.
    const std::string flat = R"({"model":"a.glb","collider":{"shape":"fitted","parts":[{"points":[[0,0,0],[1,0,0],[0,0,1],[1,0,1]]}]}})";
    prefab::Prefab odd;
    odd.name = "odd";
    ASSERT_TRUE(prefab::fromJson(flat, odd, &why)) << why;
    EXPECT_TRUE(odd.collider.parts.empty());
}

// Components (the Inspector's + Add component): written in reading order, read back the same; an unknown motion is refused.
TEST(Prefab, ComponentsRoundTrip) {
    prefab::Prefab p;
    p.name = "cube";
    p.id = "3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f";
    p.model = "assets/shapes/cube.obj";
    p.shape.kind = "cube";
    p.shape.size = glm::vec3(1.0f, 2.0f, 1.0f);
    p.role = prefab::Role::Pickup;
    p.body.motion = prefab::Motion::Dynamic;
    p.body.mass = 12.5f;
    p.collider.on = true;
    p.collider.shape = prefab::ColliderShape::Capsule;
    p.collider.autoFit = false;
    p.collider.radius = 0.3f;
    p.layers = { "Player" };
    p.collidesWith = { "Default", "Player" };
    p.trigger.on = true;
    p.trigger.onlyPlayer = true;
    p.breakable.on = true;
    p.breakable.hits = 3;
    p.player.on = true;
    p.player.speed = 6.0f;
    p.player.winAt = 5;
    p.pickup.points = 3;
    p.followCamera.on = true;
    p.followCamera.distance = 7.5f;
    p.chase.on = true;
    p.chase.target = "ghost";
    p.chase.speed = 3.5f;
    p.chase.stayOnGround = false;
    p.spin.on = true;
    p.spin.speed = -45.0f;
    p.script = "scripts/cube.lua";
    const std::string text = prefab::toJson(p);
    EXPECT_LT(text.find("\"id\""), text.find("\"model\"")); // what it is first
    EXPECT_NE(text.find("engine/src/ShapeMesh.cpp"), std::string::npos);
    prefab::Prefab back;
    back.name = "cube";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(text, back, &why)) << why;
    EXPECT_EQ(prefab::toJson(back), text);
    EXPECT_EQ(back.body.motion, prefab::Motion::Dynamic);
    EXPECT_FLOAT_EQ(back.body.mass, 12.5f);
    EXPECT_EQ(back.collider.shape, prefab::ColliderShape::Capsule);
    EXPECT_EQ(back.role, prefab::Role::Pickup);
    EXPECT_EQ(back.collidesWith.size(), 2u);
    EXPECT_EQ(back.breakable.hits, 3);
    EXPECT_TRUE(back.player.on);
    EXPECT_FLOAT_EQ(back.player.speed, 6.0f);
    EXPECT_FLOAT_EQ(back.player.jump, 5.0f);
    EXPECT_EQ(back.player.winAt, 5);
    EXPECT_EQ(back.pickup.points, 3); // role Pickup keeps its points
    EXPECT_TRUE(back.followCamera.on);
    EXPECT_FLOAT_EQ(back.followCamera.distance, 7.5f);
    EXPECT_TRUE(back.trigger.onlyPlayer);
    EXPECT_TRUE(back.chase.on);
    EXPECT_EQ(back.chase.target, "ghost");
    EXPECT_FLOAT_EQ(back.chase.speed, 3.5f);
    EXPECT_FLOAT_EQ(back.chase.stopDistance, 1.0f);
    EXPECT_FALSE(back.chase.stayOnGround);
    EXPECT_TRUE(back.spin.on); // the Spin component (the assistant's "a spinning cube")
    EXPECT_FLOAT_EQ(back.spin.speed, -45.0f);
    EXPECT_FALSE(prefab::fromJson(R"({"model":"m.obj","body":{"motion":"flying"}})", back, &why));
    EXPECT_NE(why.find("flying"), std::string::npos);
    // A file without components reads as before: no body, no collider, a prop.
    ASSERT_TRUE(prefab::fromJson(R"({"model":"m.obj"})", back, &why));
    EXPECT_EQ(back.body.motion, prefab::Motion::None);
    EXPECT_FALSE(back.collider.on);
    EXPECT_EQ(back.role, prefab::Role::Prop);
    EXPECT_FALSE(back.player.on);
    EXPECT_FALSE(back.followCamera.on);
    EXPECT_FALSE(back.spin.on);
    // A silly speed is held to ten turns a second.
    ASSERT_TRUE(prefab::fromJson(R"({"model":"m.obj","spin":{"speed":99999}})", back, &why)) << why;
    EXPECT_FLOAT_EQ(back.spin.speed, 3600.0f);
    EXPECT_FALSE(back.chase.on);
}

// G96: a chaser walks at its speed, stops short of the target, stays on the ground unless told not to, and faces the way it goes.
TEST(Prefab, AChaserWalksTowardsItsTargetAndStopsShort) {
    prefab::ChaseInfo c;
    c.on = true;
    c.speed = 2.0f;
    c.stopDistance = 1.0f;
    float turn = 99.0f;
    const glm::vec3 from(0.0f, 0.0f, 0.0f);
    // The target is 10 m along -z and 3 m up: on the ground it ignores the height.
    glm::vec3 next = prefab::chaseStep(from, glm::vec3(0.0f, 3.0f, -10.0f), c, 0.5f, &turn);
    EXPECT_NEAR(next.z, -1.0f, 1e-5f);
    EXPECT_FLOAT_EQ(next.y, 0.0f);
    EXPECT_NEAR(turn, 0.0f, 1e-5f) << "facing -z is yaw 0";
    // It never goes past the stop distance, however long the step.
    next = prefab::chaseStep(from, glm::vec3(0.0f, 0.0f, -2.5f), c, 10.0f);
    EXPECT_NEAR(next.z, -1.5f, 1e-5f);
    // Inside the stop distance it stands, and its heading is left alone.
    turn = 99.0f;
    next = prefab::chaseStep(from, glm::vec3(0.0f, 0.0f, -0.5f), c, 1.0f, &turn);
    EXPECT_EQ(next, from);
    EXPECT_FLOAT_EQ(turn, 99.0f);
    // Off the ground (a bird) it also climbs towards the target.
    c.stayOnGround = false;
    next = prefab::chaseStep(from, glm::vec3(0.0f, 10.0f, 0.0f), c, 1.0f);
    EXPECT_NEAR(next.y, 2.0f, 1e-5f);
}

// G50: prefabs an older + Add made have a Box under a sphere; the untouched ones take the collider that fits, a hand-made box stays.
TEST(Prefab, AnOlderAddSpheresBoxBecomesASphere) {
    const std::string old = R"({"model":"assets/shapes/sphere.obj","about":"A sphere made with + Add. Its mesh is made by the engine","shape":{"kind":"sphere","size":[1,1,1]},"collider":{"shape":"box","autoFit":true}})";
    prefab::Prefab p;
    std::string why;
    ASSERT_TRUE(prefab::fromJson(old, p, &why)) << why;
    EXPECT_EQ(p.collider.shape, prefab::ColliderShape::Sphere);

    prefab::Prefab hand;
    ASSERT_TRUE(prefab::fromJson(R"({"model":"assets/shapes/sphere.obj","about":"A sphere made with + Add.","shape":{"kind":"sphere"},"collider":{"shape":"box","autoFit":false,"halfSize":[1,1,1]}})", hand, &why)) << why;
    EXPECT_EQ(hand.collider.shape, prefab::ColliderShape::Box) << "Fit to the model off: set by hand";

    prefab::Prefab mine;
    ASSERT_TRUE(prefab::fromJson(R"({"model":"assets/shapes/sphere.obj","about":"My ball","shape":{"kind":"sphere"},"collider":{"shape":"box","autoFit":true}})", mine, &why)) << why;
    EXPECT_EQ(mine.collider.shape, prefab::ColliderShape::Box) << "not made by + Add: left alone";

    prefab::Prefab cube;
    ASSERT_TRUE(prefab::fromJson(R"({"model":"assets/shapes/cube.obj","about":"A cube made with + Add.","shape":{"kind":"cube"},"collider":{"shape":"box","autoFit":true}})", cube, &why)) << why;
    EXPECT_EQ(cube.collider.shape, prefab::ColliderShape::Box);
}

// G90: a Sound part names a file of the game's own, or an event of the sound library (a new game has no library).
TEST(Prefab, ASoundPartCanNameAFileOfTheGame) {
    EXPECT_TRUE(khy::prefab::soundIsFile("assets/sounds/fire.ogg"));
    EXPECT_TRUE(khy::prefab::soundIsFile("hum.WAV"));
    EXPECT_TRUE(khy::prefab::soundIsFile("assets/kenney/click.mp3"));
    EXPECT_FALSE(khy::prefab::soundIsFile("fire.torch"));
    EXPECT_FALSE(khy::prefab::soundIsFile("machine.hum"));
    khy::prefab::Prefab p;
    std::string error;
    ASSERT_TRUE(khy::prefab::fromJson(R"({ "name": "radio", "model": "assets/shapes/cube.obj", "parts": [ { "name": "sound", "kind": "sound", "asset": "assets/sounds/song.ogg", "volume": 0.5 } ] })", p, &error)) << error;
    ASSERT_EQ(p.parts.size(), 1u);
    EXPECT_EQ(p.parts[0].asset, "assets/sounds/song.ogg");
    khy::prefab::Prefab back;
    ASSERT_TRUE(khy::prefab::fromJson(khy::prefab::toJson(p), back, &error)) << error;
    EXPECT_EQ(back.parts[0].asset, "assets/sounds/song.ogg");
    EXPECT_FLOAT_EQ(back.parts[0].volume, 0.5f);
}

// G102: a new player in a scene with no Follow camera gets one (the old one went with the deleted player), so the camera
// follows it; with a Follow camera already in the scene, or one the prefab has itself, nothing is added.
TEST(PrefabPlayer, APlayerGetsTheFollowCameraWhenNothingInTheSceneHasOne) {
    prefab::Prefab cube;
    cube.name = "cube";
    bool added = false;
    const prefab::Prefab p = prefab::withPlayerControl(cube, /*sceneHasFollowCamera=*/false, &added);
    EXPECT_TRUE(p.player.on);
    EXPECT_TRUE(p.collider.on);
    EXPECT_EQ(p.body.motion, prefab::Motion::Dynamic);
    EXPECT_TRUE(p.followCamera.on);
    EXPECT_TRUE(added);
}

TEST(PrefabPlayer, NoSecondFollowCameraWhenTheSceneHasOne) {
    prefab::Prefab cube;
    bool added = true;
    const prefab::Prefab p = prefab::withPlayerControl(cube, /*sceneHasFollowCamera=*/true, &added);
    EXPECT_TRUE(p.player.on);
    EXPECT_FALSE(p.followCamera.on);
    EXPECT_FALSE(added);
}

TEST(PrefabPlayer, ABothByHandPlayerKeepsItsOwnCameraAndSaysNothingWasAdded) {
    prefab::Prefab cube;
    cube.followCamera.on = true;      // added by hand first
    cube.followCamera.distance = 9.0f;
    bool added = true;
    const prefab::Prefab p = prefab::withPlayerControl(cube, false, &added);
    EXPECT_TRUE(p.followCamera.on);
    EXPECT_FLOAT_EQ(p.followCamera.distance, 9.0f);
    EXPECT_FALSE(added);
    // and the other way round: Player control first, the Follow camera by hand afterwards, is the same prefab
    prefab::Prefab other = prefab::withPlayerControl(prefab::Prefab{}, true, nullptr);
    other.followCamera.on = true;
    EXPECT_TRUE(other.player.on && other.followCamera.on);
}

// G102 (949f08fb0): taking the Script component off a prefab stops what its script started at once and gives back the
// camera shot it held, so the Follow camera goes to the next player without a reload. A behaviour a game script gave by
// hand, or one whose Script component is still there, keeps running; the shot goes only with the script that held it.
TEST(PrefabPlayer, TakingTheScriptOffStopsItsBehaviourAndGivesTheCameraBack) {
    // Which behaviour is the Script component's own: its file is the one the component names, wherever it was loaded from.
    EXPECT_TRUE(prefab::behaviourIsTheScriptComponent("/games/g/scripts/hero.lua", "scripts/hero.lua"));
    EXPECT_FALSE(prefab::behaviourIsTheScriptComponent("/games/g/scripts/game.lua", "scripts/hero.lua")) << "given by hand from game.lua";
    EXPECT_FALSE(prefab::behaviourIsTheScriptComponent("/games/g/scripts/hero.lua", "")) << "no Script component";

    prefab::Prefab hero;
    hero.name = "hero";
    hero.script = "scripts/hero.lua";
    EXPECT_FALSE(prefab::behaviourStopsWithItsScript(true, &hero)) << "the Script component is still there";
    hero.script.clear(); // taken off in the editor (or the file changed on disk)
    EXPECT_TRUE(prefab::behaviourStopsWithItsScript(true, &hero));
    EXPECT_TRUE(prefab::behaviourStopsWithItsScript(true, nullptr)) << "the prefab itself is gone";
    EXPECT_FALSE(prefab::behaviourStopsWithItsScript(false, &hero)) << "a game script's own prefab.behaviour stays";
    EXPECT_FALSE(prefab::behaviourStopsWithItsScript(false, nullptr));

    // The camera: given back only when the stopped script is the one holding it.
    EXPECT_TRUE(prefab::heldShotGoesWithIt("/games/g/scripts/hero.lua", "/games/g/scripts/hero.lua"));
    EXPECT_FALSE(prefab::heldShotGoesWithIt("/games/g/scripts/hero.lua", "/games/g/scripts/cutscene.lua")) << "another script's shot stays";
    EXPECT_FALSE(prefab::heldShotGoesWithIt("", "")) << "no shot is held";
}

// G108: Player control animates a rigged model by default; "animate": false in the file turns it off, and only that is written.
TEST(Prefab, PlayerAnimateIsOnByDefaultAndOffWhenSaid) {
    prefab::Prefab p;
    p.name = "hero";
    p.model = "assets/animations/UAL1_Standard.fbx";
    p.player.on = true;
    EXPECT_TRUE(p.player.animate);
    EXPECT_EQ(prefab::toJson(p).find("animate"), std::string::npos) << "the default is not written";
    p.player.animate = false;
    const std::string text = prefab::toJson(p);
    EXPECT_NE(text.find("\"animate\": false"), std::string::npos) << text;
    prefab::Prefab back;
    back.name = "hero";
    std::string why;
    ASSERT_TRUE(prefab::fromJson(text, back, &why)) << why;
    EXPECT_FALSE(back.player.animate);
    prefab::Prefab plain;
    plain.name = "hero";
    ASSERT_TRUE(prefab::fromJson(R"({"model":"a.glb","player":{"speed":3}})", plain, &why)) << why;
    EXPECT_TRUE(plain.player.animate);
}

// G106: Move between two points, no code: kept in the prefab file, and where it is at a time (A, wait, B, wait, back).
TEST(Prefab, MoverRoundTripsAndGoesThereAndBack) {
    khy::prefab::Prefab p;
    p.name = "lift";
    p.model = "assets/shapes/lift.obj";
    p.mover.on = true;
    p.mover.b = glm::vec3(0.0f, 4.0f, 0.0f);
    p.mover.speed = 2.0f; // 2 s from A to B
    p.mover.wait = 1.0f;
    const std::string text = khy::prefab::toJson(p);
    ASSERT_NE(text.find("\"mover\""), std::string::npos);
    khy::prefab::Prefab back;
    std::string why;
    ASSERT_TRUE(khy::prefab::fromJson(text, back, &why)) << why;
    ASSERT_TRUE(back.mover.on);
    EXPECT_EQ(back.mover.b, glm::vec3(0.0f, 4.0f, 0.0f));
    EXPECT_FLOAT_EQ(back.mover.wait, 1.0f);
    const auto y = [&](float t) { return khy::prefab::moverOffset(back.mover, t).y; };
    EXPECT_FLOAT_EQ(y(0.5f), 0.0f); // waits at A
    EXPECT_NEAR(y(2.0f), 2.0f, 1e-4f); // halfway up
    EXPECT_NEAR(y(3.5f), 4.0f, 1e-4f); // waits at B
    EXPECT_NEAR(y(5.0f), 2.0f, 1e-4f); // halfway down
    EXPECT_NEAR(y(6.5f), 0.0f, 1e-4f); // back at A, waiting
    EXPECT_NEAR(y(6.0f + 2.0f), 2.0f, 1e-4f); // and again
}
