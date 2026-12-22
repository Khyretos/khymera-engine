// Interactions (task 158-6, khy/Interactions.h): the file read and written back, refused with a reason,
// shapes placed on a turned copy, inside tests for boxes and planes, the table re-read when the file changes.
#include "TestEnv.h"
#include "khy/Interactions.h"
#include "khy/ObjectPose.h"
#include "khy/RiderPose.h"

#include <algorithm>
#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace khy;

namespace {
const char* kFile = R"({
  "_about": "notes for people are skipped",
  "models/torch.obj": {
    "tags": ["pickup", "interactable", "pickup"],
    "shapes": [
      { "name": "grip", "kind": "grab", "pos": [0, 0.2, 0], "half": [0.02, 0.07, 0], "hand": "power", "hands": "right" }
    ]
  },
  "POLYGON_Town/SM_Prop_Bench_01": {
    "tags": ["sittable"],
    "shapes": [
      { "name": "seat", "kind": "sit", "pos": [0, 0.45, 0], "half": [0.6, 0, 0.2] },
      { "kind": "use", "pos": [0, 0.9, 0.6], "rot": [0, 180, 0] }
    ]
  }
})";
} // namespace

TEST(Interactions, AFileReadsWithTagsAndShapesAndWritesBackTheSame) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(kFile, all, &why)) << why;
    ASSERT_EQ(all.size(), 2u);
    const interact::Entry& torch = all["models/torch.obj"];
    ASSERT_EQ(torch.tags.size(), 2u); // the second "pickup" is the same tag
    EXPECT_TRUE(torch.hasTag("pickup"));
    EXPECT_FALSE(torch.hasTag("garbage"));
    ASSERT_EQ(torch.shapes.size(), 1u);
    EXPECT_EQ(torch.shapes[0].hand, interact::Hand::Power);
    EXPECT_EQ(torch.shapes[0].hands, interact::Hands::Right);
    const interact::Entry& bench = all["POLYGON_Town/SM_Prop_Bench_01"];
    ASSERT_EQ(bench.shapes.size(), 2u);
    EXPECT_EQ(bench.shapes[1].name, "use"); // no name: its kind
    EXPECT_FLOAT_EQ(bench.shapes[1].halfSize.y, 0.9f); // a use zone's own default size
    ASSERT_NE(bench.firstOf(interact::ShapeKind::Sit), nullptr);
    EXPECT_EQ(bench.firstOf(interact::ShapeKind::Grab), nullptr);

    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_EQ(interact::toJson(again), interact::toJson(all));
}

// Kees 2026-11-30: running with the hammer flung the arm about. The bones that keep still while it is held are kept with the
// thing, read and written back; a thing with only that list is not empty.
TEST(Interactions, StillBonesAreKeptWithTheThing) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({ "POLYGON_Construction/SM_Tool_Hammer_Claw": { "still": ["upperarm_r", "lowerarm_r", "hand_r"] } })", all, &why)) << why;
    const interact::Entry& hammer = all["POLYGON_Construction/SM_Tool_Hammer_Claw"];
    ASSERT_EQ(hammer.stillBones.size(), 3u);
    EXPECT_EQ(hammer.stillBones[1], "lowerarm_r");
    EXPECT_FALSE(hammer.empty());
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_EQ(again["POLYGON_Construction/SM_Tool_Hammer_Claw"].stillBones, hammer.stillBones);
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "still": "hand_r" } })", all, &why));
}

TEST(Interactions, PartsAndObjectAnimationsAreKeptAndBlend) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({ "bike": {
        "parts": [ { "part": "Wheel_Front", "kind": "physical", "pivot": [0, 0.3, 0.7], "axis": [1, 0, 0] },
                   { "part": "Kickstand", "kind": "animated", "pivot": [-0.1, 0.35, 0], "axis": [0, 0, 1] },
                   { "part": "Body" } ],
        "anims": [ { "name": "idle", "for": ["player", "npc"], "pivot": [0, 0, 0],
                     "keys": [ { "t": 0, "parts": { "Kickstand": 0 } },
                               { "t": 1, "turn": [0, 0, 12], "parts": { "Kickstand": 80 } } ] } ] } })", all, &why)) << why;
    const interact::Entry& bike = all["bike"];
    ASSERT_EQ(bike.parts.size(), 3u);
    ASSERT_NE(bike.part("Kickstand"), nullptr);
    EXPECT_EQ(bike.part("Kickstand")->kind, interact::PartKind::Animated);
    EXPECT_EQ(bike.part("Body")->kind, interact::PartKind::Fixed);
    const interact::ObjectAnim* idle = bike.anim("idle");
    ASSERT_NE(idle, nullptr);
    EXPECT_EQ(idle->forWhom.size(), 2u);
    const interact::ObjectKey half = idle->at(0.5f);
    EXPECT_NEAR(half.turnDegrees.z, 6.0f, 1e-4f);
    EXPECT_NEAR(half.parts.at("Kickstand"), 40.0f, 1e-4f);
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_EQ(again["bike"].parts.size(), 3u);
    EXPECT_NEAR(again["bike"].anim("idle")->at(1.0f).parts.at("Kickstand"), 80.0f, 1e-4f);
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "parts": [ { "part": "x", "kind": "wobbly" } ] } })", all, &why));
    EXPECT_NE(why.find("unknown kind"), std::string::npos);
}

TEST(Interactions, ABadFileIsRefusedWithTheReason) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    EXPECT_FALSE(interact::fromJson("[1, 2]", all, &why));
    EXPECT_FALSE(interact::fromJson(R"({"a": {"shapes": [{"kind": "kick"}]}})", all, &why));
    EXPECT_NE(why.find("kick"), std::string::npos);
    EXPECT_FALSE(interact::fromJson(R"({"a": {"shapes": [{"kind": "grab", "hand": "claw"}]}})", all, &why));
    EXPECT_NE(why.find("claw"), std::string::npos);
    EXPECT_FALSE(interact::fromJson(R"({"a": {"shapes": [{"name": "x", "kind": "sit"}, {"name": "x", "kind": "use"}]}})", all, &why));
    EXPECT_NE(why.find("two shapes"), std::string::npos);
}

TEST(Interactions, ShapesFollowATurnedCopyAndKnowWhatIsInside) {
    interact::Shape seat;
    seat.kind = interact::ShapeKind::Sit;
    seat.position = { 0.0f, 0.45f, 0.0f };
    seat.halfSize = { 0.6f, 0.0f, 0.2f }; // a plane
    glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 0.0f, 2.0f));
    at = glm::rotate(at, glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f)); // the bench's length now runs along z
    const glm::vec3 centre(interact::shapeWorld(at, seat)[3]);
    EXPECT_NEAR(centre.x, 5.0f, 1e-5f);
    EXPECT_NEAR(centre.y, 0.45f, 1e-5f);
    EXPECT_TRUE(interact::inside(at, seat, glm::vec3(5.0f, 0.55f, 2.5f)));  // along its length, on top
    EXPECT_FALSE(interact::inside(at, seat, glm::vec3(5.5f, 0.55f, 2.0f))); // off its depth
    EXPECT_FALSE(interact::inside(at, seat, glm::vec3(5.0f, 1.2f, 2.0f)));  // well above the plane

    interact::Shape zone;
    zone.kind = interact::ShapeKind::Use;
    zone.position = { 0.0f, 0.9f, 0.6f };
    zone.halfSize = { 0.4f, 0.9f, 0.3f };
    EXPECT_TRUE(interact::inside(glm::mat4(1.0f), zone, glm::vec3(0.1f, 1.0f, 0.7f)));
    EXPECT_FALSE(interact::inside(glm::mat4(1.0f), zone, glm::vec3(0.1f, 1.0f, 0.2f)));
    // Scaled twice: the zone is twice as big.
    EXPECT_TRUE(interact::inside(glm::scale(glm::mat4(1.0f), glm::vec3(2.0f)), zone, glm::vec3(0.7f, 1.8f, 1.2f)));
}

TEST(Interactions, TheTableReadsTheFileSeesChangesAndSaves) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_interactions_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "interactions.json";
    interact::Table table;
    table.setFile(file);
    EXPECT_FALSE(table.refresh()); // no file yet: nothing
    interact::Entry crate;
    crate.tags = { "garbage" };
    table.put("models/crate.obj", crate); // the editor's change, not saved: a refresh keeps it
    EXPECT_FALSE(table.refresh());
    ASSERT_NE(table.get("models/crate.obj"), nullptr);
    ASSERT_TRUE(table.save());
    {
        std::ofstream out(file, std::ios::trunc);
        out << kFile;
    }
    std::filesystem::last_write_time(file, std::filesystem::last_write_time(file) + std::chrono::seconds(2));
    EXPECT_TRUE(table.refresh());
    EXPECT_EQ(table.get("models/crate.obj"), nullptr);
    ASSERT_NE(table.get("models/torch.obj"), nullptr);
    {
        std::ofstream out(file, std::ios::trunc);
        out << "{ broken";
    }
    std::filesystem::last_write_time(file, std::filesystem::last_write_time(file) + std::chrono::seconds(4));
    EXPECT_TRUE(table.refresh());
    EXPECT_FALSE(table.problem().empty());
    EXPECT_NE(table.get("models/torch.obj"), nullptr); // a typo mid-edit does not empty the game
    std::string why;
    EXPECT_FALSE(table.save(&why)) << "saving over a file with a fault would lose what it holds"; // shadow desktop 19 Dec, Physics 8
    EXPECT_NE(why.find("has a fault"), std::string::npos) << why;
    table.put("models/torch.obj", interact::Entry{}); // an empty entry goes
    EXPECT_EQ(table.get("models/torch.obj"), nullptr);
    std::filesystem::remove_all(dir);
}

TEST(Interactions, OneCopyKeepsItsOwnTagsEvenNone) {
    // Task 158-10: every crate is garbage, but the one generated at wfc seed 7, piece 12 is a pickup, and the one a
    // script placed as level.lua#3 has no tags at all; the others follow their asset.
    interact::Table table;
    interact::Entry crate;
    crate.tags = { "garbage" };
    table.put("models/crate.obj", crate);
    table.put("copy:gen:wfc/7#12", interact::ownTagsEntry({ "pickup", "=" })); // the marker is never a tag
    table.put("copy:level.lua#3", interact::ownTagsEntry({}));
    bool own = true;
    EXPECT_EQ(interact::tagsFor(table, "models/crate.obj", "gen:wfc/7#11", &own), std::vector<std::string>{ "garbage" });
    EXPECT_FALSE(own);
    EXPECT_EQ(interact::tagsFor(table, "models/crate.obj", "gen:wfc/7#12", &own), std::vector<std::string>{ "pickup" });
    EXPECT_TRUE(own);
    EXPECT_TRUE(interact::tagsFor(table, "models/crate.obj", "level.lua#3", &own).empty()); // its own list is empty
    EXPECT_TRUE(own);
    EXPECT_EQ(interact::tagsFor(table, "models/crate.obj", "", &own), std::vector<std::string>{ "garbage" });
    // Through the file and back, the copies keep theirs.
    std::map<std::string, interact::Entry> back;
    ASSERT_TRUE(interact::fromJson(interact::toJson(table.all()), back));
    std::vector<std::string> tags;
    ASSERT_TRUE(interact::ownTags(back.at("copy:gen:wfc/7#12"), &tags));
    EXPECT_EQ(tags, std::vector<std::string>{ "pickup" });
    EXPECT_FALSE(interact::ownTags(back.at("models/crate.obj")));
}

// The Assets view's forward and up (a sword points +y, a gun +z): kept in the file, and on their own they keep the entry.
TEST(Interactions, ForwardAndUpAreKept) {
    std::map<std::string, interact::Entry> in;
    interact::Entry sword;
    sword.forward = { 0.0f, 1.0f, 0.0f };
    sword.up = { 0.0f, 0.0f, -1.0f };
    in["pack:SM_Wep_Sword_01"] = sword;
    const std::string text = interact::toJson(in);
    EXPECT_NE(text.find("\"forward\""), std::string::npos);
    std::map<std::string, interact::Entry> back;
    ASSERT_TRUE(interact::fromJson(text, back));
    ASSERT_EQ(back.count("pack:SM_Wep_Sword_01"), 1u);
    EXPECT_EQ(back.at("pack:SM_Wep_Sword_01").forward, glm::vec3(0.0f, 1.0f, 0.0f));
    EXPECT_EQ(back.at("pack:SM_Wep_Sword_01").up, glm::vec3(0.0f, 0.0f, -1.0f));
    EXPECT_FALSE(back.at("pack:SM_Wep_Sword_01").empty());
    EXPECT_TRUE(interact::Entry{}.empty());
}

TEST(Interactions, ACollidersBoxIsKeptAndPlacedOnTheTorso) {
    interact::Shape body;
    body.kind = interact::ShapeKind::Body;
    body.name = interact::defaultName(body.kind);
    EXPECT_EQ(body.name, "body");
    // A mannequin with its arms out: 1.6 m wide, 1.8 m tall, 0.4 m deep. The collider keeps to the torso.
    interact::placeDefault(body, { -0.8f, 0.0f, -0.2f }, { 0.8f, 1.8f, 0.2f }, true);
    EXPECT_NEAR(body.position.y, 0.9f, 1e-5f);
    EXPECT_NEAR(body.halfSize.x, 0.25f, 1e-5f);
    EXPECT_NEAR(body.halfSize.y, 0.9f, 1e-5f);
    EXPECT_NEAR(body.halfSize.z, 0.2f, 1e-5f);
    // A crate: nearly its own box.
    interact::Shape crate;
    crate.kind = interact::ShapeKind::Body;
    interact::placeDefault(crate, glm::vec3(-0.5f, 0.0f, -0.5f), glm::vec3(0.5f, 1.0f, 0.5f));
    EXPECT_NEAR(crate.halfSize.x, 0.475f, 1e-5f);

    std::map<std::string, interact::Entry> in;
    in["pack:SK_Mannequin"].shapes.push_back(body);
    const std::string text = interact::toJson(in);
    EXPECT_NE(text.find("\"body\""), std::string::npos);
    std::map<std::string, interact::Entry> back;
    ASSERT_TRUE(interact::fromJson(text, back));
    ASSERT_EQ(back.at("pack:SK_Mannequin").shapes.size(), 1u);
    EXPECT_EQ(back.at("pack:SK_Mannequin").shapes[0].kind, interact::ShapeKind::Body);

    // The table counts its changes, so the runtime rebuilds the colliders only when something changed.
    interact::Table table;
    const uint64_t g = table.generation();
    table.put("pack:SK_Mannequin", back.at("pack:SK_Mannequin"));
    EXPECT_GT(table.generation(), g);
}

// The Inspector's Physics section (Kees 19 Dec): a collider part is a box, a sphere, a capsule, the model's convex hull or its
// exact triangles. The form is kept in the file ("collider", left out for a box), and a wrong one is refused with the reason.
TEST(Interactions, AColliderPartKeepsItsFormAndAWrongOneIsRefused) {
    interact::Entry tile;
    for (const interact::BodyForm f : { interact::BodyForm::Box, interact::BodyForm::Sphere, interact::BodyForm::Capsule,
                                        interact::BodyForm::Convex, interact::BodyForm::Exact }) {
        interact::Shape b;
        b.kind = interact::ShapeKind::Body;
        b.name = tile.uniqueName("body");
        b.halfSize = { 1.0f, 0.05f, 1.0f };
        b.bodyForm = f;
        tile.shapes.push_back(b);
    }
    std::map<std::string, interact::Entry> in;
    in["synty/POLYGON_Town/SM_Env_Road_01"] = tile;
    const std::string text = interact::toJson(in);
    EXPECT_EQ(text.find("\"collider\": \"box\""), std::string::npos); // a box is the default: not written
    EXPECT_NE(text.find("\"exact\""), std::string::npos);
    std::map<std::string, interact::Entry> back;
    std::string why;
    ASSERT_TRUE(interact::fromJson(text, back, &why)) << why;
    const auto& shapes = back.at("synty/POLYGON_Town/SM_Env_Road_01").shapes;
    ASSERT_EQ(shapes.size(), 5u);
    EXPECT_EQ(shapes[0].bodyForm, interact::BodyForm::Box);
    EXPECT_EQ(shapes[1].bodyForm, interact::BodyForm::Sphere);
    EXPECT_EQ(shapes[2].bodyForm, interact::BodyForm::Capsule);
    EXPECT_EQ(shapes[3].bodyForm, interact::BodyForm::Convex);
    EXPECT_EQ(shapes[4].bodyForm, interact::BodyForm::Exact);
    EXPECT_EQ(std::string(interact::bodyFormName(interact::BodyForm::Convex)), "convex");

    EXPECT_FALSE(interact::fromJson(R"({"a": {"shapes": [{"name": "b", "kind": "body", "collider": "blob"}]}})", back, &why));
    EXPECT_NE(why.find("blob"), std::string::npos);
    EXPECT_FALSE(interact::fromJson(R"({"a": {"shapes": [{"name": "g", "kind": "grab", "collider": "box"}]}})", back, &why));
    EXPECT_NE(why.find("body shape only"), std::string::npos);
}

// The trigger grip and grip blocks (the Inspector's "Held in a hand"): kept in the file, and refused when wrong.
TEST(Interactions, TriggerGripAndGripBlocksAreKept) {
    interact::Hand h;
    ASSERT_TRUE(interact::handFromName("trigger", h));
    EXPECT_EQ(h, interact::Hand::Trigger);
    EXPECT_TRUE(interact::handLook(h).indexOut);
    EXPECT_FALSE(interact::handLook(interact::Hand::Power).indexOut);
    EXPECT_STREQ(interact::gripKindName(h), "trigger");
    EXPECT_STREQ(interact::gripKindName(interact::Hand::Pinch), "pinch");
    EXPECT_STREQ(interact::gripKindName(interact::Hand::TwoHands), "power");

    std::map<std::string, interact::Entry> in;
    interact::Entry pistol;
    interact::Shape grip;
    grip.name = "grip";
    grip.hand = interact::Hand::Trigger;
    pistol.shapes.push_back(grip);
    pistol.gripBlocks.push_back({ { 0.0f, -0.05f, 0.0f }, { 0.015f, 0.05f, 0.02f } });
    in["pack:Pistol"] = pistol;
    const std::string text = interact::toJson(in);
    EXPECT_NE(text.find("grip_blocks"), std::string::npos);
    std::map<std::string, interact::Entry> back;
    std::string why;
    ASSERT_TRUE(interact::fromJson(text, back, &why)) << why;
    ASSERT_EQ(back["pack:Pistol"].gripBlocks.size(), 1u);
    EXPECT_FLOAT_EQ(back["pack:Pistol"].gripBlocks[0].half.y, 0.05f);
    EXPECT_EQ(back["pack:Pistol"].shapes[0].hand, interact::Hand::Trigger);
    // Blocks alone keep an entry.
    interact::Entry only;
    only.gripBlocks.push_back({});
    EXPECT_FALSE(only.empty());
    EXPECT_FALSE(interact::fromJson(R"({"a": {"grip_blocks": [{"pos": [0,0,0], "half": [0.1, 0, 0.1]}]}})", back, &why));
    EXPECT_NE(why.find("above 0"), std::string::npos);
}

// The editor's ghost hand: the fingers wrap round the handle, and stop where they would go into a grip block.
TEST(Interactions, GhostFingersStopOnAGripBlock) {
    interact::Shape grip;
    grip.kind = interact::ShapeKind::Grab;
    grip.position = { 0.0f, 0.2f, 0.0f };
    grip.halfSize = { 0.02f, 0.07f, 0.0f };
    const std::vector<interact::GripBlock> none;
    const std::vector<glm::vec3> free = interact::ghostFinger(grip, 1, none);
    ASSERT_GT(free.size(), 4u);
    // A block beside the handle, on the side the fingers wrap towards (both sides, whichever way a hand turns).
    std::vector<interact::GripBlock> blocks = { { { 0.045f, 0.2f, 0.0f }, { 0.012f, 0.05f, 0.05f } }, { { -0.045f, 0.2f, 0.0f }, { 0.012f, 0.05f, 0.05f } } };
    const std::vector<glm::vec3> stopped = interact::ghostFinger(grip, 1, blocks);
    ASSERT_GE(stopped.size(), 2u);
    EXPECT_LT(stopped.size(), free.size()) << "the finger is shorter against a block";
    // Same start; the stopped one's last point is where a block begins (it is no further round than the free finger's).
    EXPECT_NEAR(glm::length(stopped.front() - free.front()), 0.0f, 1e-6f);
    // A block far away changes nothing.
    const std::vector<interact::GripBlock> far = { { { 0.5f, 0.2f, 0.5f }, { 0.01f, 0.01f, 0.01f } } };
    EXPECT_EQ(interact::ghostFinger(grip, 1, far).size(), free.size());
    // The trigger grip's index finger is straight (two points) and the thumb has a path.
    grip.hand = interact::Hand::Trigger;
    EXPECT_EQ(interact::ghostFinger(grip, 0, none).size(), 2u);
    EXPECT_GT(interact::ghostFinger(grip, -1, none).size(), 2u);
}

TEST(Interactions, SavingWritesTidyNumbersOneShapePerLine) {
    // b41 mouse test: Save wrote 0.018 as 0.017999999225139618 and put every number on its own line, so one changed grip
    // was a diff of the whole file. Now: 4 decimals, one line per shape, the order kept.
    const std::string file = R"({
  "Tools/SM_Hammer": {
    "tags": ["tool", "twoHands"],
    "shapes": [
      { "name": "top", "kind": "grab", "pos": [0, 0, -0.18], "rot": [0, -90, -90], "half": [0.018, 0.05, 0], "hand": "power", "hands": "right" },
      { "name": "face", "kind": "use", "pos": [0, 0.12, 0.4], "rot": [-90, 0, 0], "half": [0.04, 0.05, 0] }
    ]
  }
}
)";
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(file, all, &why)) << why;
    const std::string text = interact::toJson(all);
    EXPECT_EQ(text, file);
    EXPECT_EQ(text.find("0.0179999"), std::string::npos);
    all["Tools/SM_Hammer"].shapes[0].position.z = -0.2f;
    const std::string moved = interact::toJson(all);
    int changedLines = 0;
    for (size_t a = 0, b = 0; a < text.size() && b < moved.size();) {
        const size_t ea = text.find('\n', a), eb = moved.find('\n', b);
        if (text.substr(a, ea - a) != moved.substr(b, eb - b)) ++changedLines;
        a = ea + 1;
        b = eb + 1;
    }
    EXPECT_EQ(changedLines, 1) << moved;
}

// Kees 2026-11-26: a grab point's Finger room loosens the hand (the sledgehammer's fingers went into its handle):
// kept in the file, and the ghost hand's fingers stand that much further from the handle.
TEST(Interactions, FingerRoomIsKeptAndTheGhostHandShowsIt) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({"hammer": {"shapes": [{"name": "top", "kind": "grab", "pos": [0, 0, 0], "half": [0.018, 0.05, 0], "room": 0.002}]}})", all, &why)) << why;
    const interact::Shape& top = all["hammer"].shapes[0];
    EXPECT_FLOAT_EQ(top.fingerRoom, 0.002f);
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_FLOAT_EQ(again["hammer"].shapes[0].fingerRoom, 0.002f);
    interact::Shape tight = top;
    tight.fingerRoom = 0.0f;
    const auto loose = interact::ghostFinger(top, 1, {}), close = interact::ghostFinger(tight, 1, {});
    ASSERT_FALSE(loose.empty());
    ASSERT_FALSE(close.empty());
    const auto across = [](const glm::vec3& p) { return std::hypot(p.x, p.z); };
    EXPECT_NEAR(across(loose[0]) - across(close[0]), 0.002f, 1e-5f);
    EXPECT_FALSE(interact::fromJson(R"({"x": {"shapes": [{"kind": "grab", "pos": [0,0,0], "room": "loose"}]}})", all, &why));
}

// Pass 2026-11-29 ("nothing hard-coded"): a seat names the clip a body sits in, kept in the file; a grab shape never
// carries one, and riderPoints hands the seat's clip to the rider.
TEST(Interactions, SeatClipIsKeptAndReachesTheRider) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({"stool": {"shapes": [{"name": "seat", "kind": "sit", "pos": [0, 0.5, 0], "half": [0.2, 0, 0.2], "clip": "Sitting_Talking_Loop"},
                                                          {"name": "grip", "kind": "grab", "pos": [0, 0, 0], "half": [0.02, 0.05, 0], "clip": "Ignored"}]}})",
                                   all, &why))
        << why;
    EXPECT_EQ(all["stool"].shapes[0].clip, "Sitting_Talking_Loop");
    EXPECT_TRUE(all["stool"].shapes[1].clip.empty());
    const std::string text = interact::toJson(all);
    EXPECT_NE(text.find("\"clip\": \"Sitting_Talking_Loop\""), std::string::npos) << text;
    EXPECT_EQ(text.find("Ignored"), std::string::npos) << text;
    const VehicleRiderPoints points = riderPoints(glm::mat4(1.0f), &all["stool"], {});
    EXPECT_EQ(points.clip, "Sitting_Talking_Loop");
    const VehicleRiderPoints none = riderPoints(glm::mat4(1.0f), nullptr, {});
    EXPECT_TRUE(none.clip.empty());
}

// Make interaction (Kees 2026-11-30): a "stand" and no seat is a standing body: the feet where it stands, its clip.
TEST(Interactions, AStandMakesAStandingBody) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({"barrow": {"shapes": [{"name": "stand", "kind": "use", "pos": [0, 0, -1.15], "half": [0.15, 0, 0.15], "clip": "Idle_Loop"},
                                                           {"name": "hand_l", "kind": "grab", "pos": [-0.27, 0.55, -0.8]}]}})",
                                   all, &why))
        << why;
    const VehicleRiderPoints points = riderPoints(glm::mat4(1.0f), &all["barrow"], {});
    EXPECT_TRUE(points.standing);
    EXPECT_EQ(points.clip, "Idle_Loop");
    EXPECT_NEAR(points.seat[3].z, -1.15f, 1e-5f);
    EXPECT_NEAR(points.seat[3].y, 0.0f, 1e-5f);
    EXPECT_TRUE(points.hasHand[0]);
    // A seat wins: a bike with both is sat on.
    all["barrow"].shapes.push_back(all["barrow"].shapes[0]);
    all["barrow"].shapes.back().name = "seat";
    all["barrow"].shapes.back().kind = interact::ShapeKind::Sit;
    EXPECT_FALSE(riderPoints(glm::mat4(1.0f), &all["barrow"], {}).standing);
}

namespace {
ModelMesh boxMesh(const std::string& name, const glm::vec3& lo, const glm::vec3& hi) {
    ModelMesh m;
    m.name = name;
    for (int c = 0; c < 8; ++c) {
        ModelVertex v;
        v.position = glm::vec3((c & 1) ? hi.x : lo.x, (c & 2) ? hi.y : lo.y, (c & 4) ? hi.z : lo.z);
        m.vertices.push_back(v);
    }
    return m;
}
} // namespace

TEST(ObjectPose, SuggestedPartsFindWheelsAndHinges) {
    ModelData bike;
    bike.meshes.push_back(boxMesh("Motorbike_Body", { -0.2f, 0.3f, -0.9f }, { 0.2f, 1.0f, 0.9f }));
    bike.meshes.push_back(boxMesh("Motorbike_Wheel_Front", { -0.06f, 0.0f, 0.4f }, { 0.06f, 0.64f, 1.04f }));
    bike.meshes.push_back(boxMesh("Kickstand", { -0.25f, 0.05f, -0.1f }, { -0.22f, 0.4f, -0.05f }));
    bike.meshes.push_back(boxMesh("Motorbike_Wheel_Front", { -0.03f, 0.1f, 0.5f }, { 0.03f, 0.54f, 0.94f })); // its rim: same part
    const std::vector<interact::Part> parts = interact::suggestParts(bike);
    ASSERT_EQ(parts.size(), 3u);
    EXPECT_EQ(parts[0].kind, interact::PartKind::Fixed);
    EXPECT_EQ(parts[1].kind, interact::PartKind::Physical);
    EXPECT_NEAR(parts[1].axis.x, 1.0f, 1e-5f); // a wheel turns about its thin side
    EXPECT_NEAR(parts[1].pivot.y, 0.32f, 1e-4f);
    EXPECT_EQ(parts[2].kind, interact::PartKind::Animated);
    EXPECT_NEAR(parts[2].pivot.y, 0.4f, 1e-5f); // a stand turns about its top
    ModelData bars;
    bars.meshes.push_back(boxMesh("Motorbike_Handlebars", { -0.35f, 0.9f, 0.5f }, { 0.35f, 1.0f, 0.6f }));
    const std::vector<interact::Part> steer = interact::suggestParts(bars);
    ASSERT_EQ(steer.size(), 1u);
    EXPECT_EQ(steer[0].kind, interact::PartKind::Animated);
    EXPECT_NEAR(steer[0].axis.y, 1.0f, 1e-5f); // handlebars steer about up, not tip like a lever
}

TEST(ObjectPose, AWheelbarrowsLongHandlesStayFixedADoorHandleTurns) {
    ModelData barrow; // G157 proof 2026-12-09: Suggest parts marked a barrow's 1.6 m shafts as turning levers
    barrow.meshes.push_back(boxMesh("wheel", { -0.05f, 0.0f, 0.42f }, { 0.05f, 0.4f, 0.82f }));
    barrow.meshes.push_back(boxMesh("handle_l", { -0.32f, 0.52f, -1.0f }, { -0.27f, 0.57f, 0.62f }));
    barrow.meshes.push_back(boxMesh("Door_Handle", { 0.4f, 1.0f, 0.0f }, { 0.52f, 1.03f, 0.03f }));
    const std::vector<interact::Part> parts = interact::suggestParts(barrow);
    ASSERT_EQ(parts.size(), 3u);
    EXPECT_EQ(parts[0].kind, interact::PartKind::Physical);
    EXPECT_EQ(parts[1].kind, interact::PartKind::Fixed);
    EXPECT_EQ(parts[2].kind, interact::PartKind::Animated);
}

TEST(ObjectPose, AKeyTurnsAPartAboutItsPivotAndTheWholeAboutItsOwn) {
    ModelData thing;
    thing.meshes.push_back(boxMesh("Body", { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }));
    thing.meshes.push_back(boxMesh("Lever", { 0.0f, 1.0f, 0.0f }, { 0.0f, 2.0f, 0.0f }));
    interact::Entry e;
    interact::Part lever;
    lever.mesh = "Lever";
    lever.kind = interact::PartKind::Animated;
    lever.pivot = { 0.0f, 1.0f, 0.0f };
    lever.axis = { 0.0f, 0.0f, 1.0f };
    e.parts.push_back(lever);
    interact::ObjectKey k;
    k.parts["Lever"] = 90.0f;
    std::vector<std::vector<glm::vec3>> pos, nrm;
    ASSERT_TRUE(interact::poseObject(thing, e, k, glm::vec3(0.0f), pos, nrm));
    // The lever's top (0, 2, 0) turned 90 degrees about z through (0, 1, 0): (-1, 1, 0).
    EXPECT_NEAR(pos[1][2].x, -1.0f, 1e-5f);
    EXPECT_NEAR(pos[1][2].y, 1.0f, 1e-5f);
    // The body did not move.
    EXPECT_NEAR(pos[0][7].y, 1.0f, 1e-5f);
    // The whole thing rolled 90 degrees about the origin: the body's top corner (0.5, 1, 0.5) goes to (-1, 0.5, 0.5).
    k.parts.clear();
    k.turnDegrees = { 0.0f, 0.0f, 90.0f };
    ASSERT_TRUE(interact::poseObject(thing, e, k, glm::vec3(0.0f), pos, nrm));
    EXPECT_NEAR(pos[0][7].x, -1.0f, 1e-5f);
    EXPECT_NEAR(pos[0][7].y, 0.5f, 1e-5f);
}

TEST(Interactions, AHoldPoseIsKeptWithTheThing) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({ "hammer": { "still": ["upperarm_r"], "hold_pose": { "upperarm_r": [0, 0, -12], "hand_r": [5, 0, 0] } } })", all, &why)) << why;
    ASSERT_EQ(all["hammer"].holdPose.size(), 2u);
    EXPECT_NEAR(all["hammer"].holdPose["upperarm_r"].z, -12.0f, 1e-5f);
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_NEAR(again["hammer"].holdPose["hand_r"].x, 5.0f, 1e-5f);
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "hold_pose": { "hand_r": [1, 2] } } })", all, &why));
}

// Kees 2026-12-06: a tool's carry at rest and where it hangs are set in the editor and kept with the thing, not in a
// game's script; only what was set is written, the rest stays the game's own.
TEST(Interactions, CarryAndWornAreKeptWithTheThingOnlyWhereSet) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({ "claw_hammer": { "carry": { "low": true, "rest_tilt": 110, "hand": "left", "kg": 0.8 },
                                        "worn": { "slot": "hip_left", "spring": 20, "out": 0.1 } } })", all, &why)) << why;
    const interact::Entry& e = all["claw_hammer"];
    if (!(e.carry.low && e.carry.restTilt && e.carry.leftHand && e.carry.kg)) FAIL() << "nothing there";
    EXPECT_TRUE(*e.carry.low);
    EXPECT_NEAR(*e.carry.restTilt, 110.0f, 1e-5f);
    EXPECT_TRUE(*e.carry.leftHand);
    EXPECT_FALSE(e.carry.twoHands.has_value()); // not set: the game's own
    EXPECT_FALSE(e.carry.support.has_value());
    if (!(e.worn.slot && e.worn.spring && e.worn.out)) FAIL() << "nothing there";
    EXPECT_EQ(*e.worn.slot, "hip_left");
    EXPECT_FALSE(e.worn.swing.has_value());
    EXPECT_FALSE(e.empty());
    // Written back with only those fields, and read the same.
    const std::string text = interact::toJson(all);
    EXPECT_EQ(text.find("two_hands"), std::string::npos);
    EXPECT_EQ(text.find("damping"), std::string::npos);
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(text, again, &why)) << why;
    EXPECT_EQ(again["claw_hammer"].carry, e.carry);
    EXPECT_EQ(again["claw_hammer"].worn, e.worn);
    // Out of range numbers are kept in range; a wrong slot or hand is refused with the reason.
    ASSERT_TRUE(interact::fromJson(R"({ "a": { "carry": { "rest_tilt": 400 } } })", all, &why)) << why;
    const std::optional<float> tilt = all["a"].carry.restTilt;
    if (!tilt) FAIL() << "no rest tilt";
    EXPECT_NEAR(*tilt, 170.0f, 1e-5f);
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "worn": { "slot": "pocket" } } })", all, &why));
    EXPECT_NE(why.find("slot"), std::string::npos);
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "carry": { "hand": "middle" } } })", all, &why));
    EXPECT_FALSE(interact::fromJson(R"({ "a": { "carry": { "low": 1 } } })", all, &why));
}

// Kees 2026-11-30: a jackhammer's chisel strokes, its tip is the impact point riding on it; a wheel spins; every
// shape and part has an id.
TEST(Interactions, PartMotorsImpactPointsAndIds) {
    const std::string text = R"({
  "tools/jackhammer.glb": {
    "shapes": [
      { "name": "tip", "kind": "use", "pos": [0, -0.5, 0], "half": [0.02, 0.02, 0.02], "part": "Chisel",
        "impact": { "impulse": 120, "radius": 0.04 }, "id": "3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f" }
    ],
    "parts": [
      { "part": "Chisel", "kind": "animated", "pivot": [0, 0, 0], "axis": [0, -1, 0], "motion": "stroke", "rate": 20, "travel": 0.03 },
      { "part": "Wheel", "kind": "physical", "pivot": [0, 0.2, 0], "axis": [1, 0, 0], "motion": "spin", "rate": 2 }
    ]
  }
})";
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(text, all, &why)) << why;
    khy::interact::Entry e = all.at("tools/jackhammer.glb");
    const khy::interact::Shape* tip = e.shape("3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f");
    ASSERT_NE(tip, nullptr);
    EXPECT_EQ(tip, e.shape("tip"));
    EXPECT_TRUE(tip->impact);
    EXPECT_NEAR(tip->impactImpulse, 120.0f, 1e-4f);
    EXPECT_EQ(tip->part, "Chisel");
    ASSERT_NE(e.part("Chisel"), nullptr);
    EXPECT_EQ(e.part("Chisel")->motion, khy::interact::PartMotion::Stroke);
    // Ids for the parts that had none; found by them too.
    EXPECT_TRUE(e.ensureIds());
    EXPECT_FALSE(e.ensureIds());
    EXPECT_EQ(e.part(e.parts[1].uuid), &e.parts[1]);
    // Half a stroke in (1/40 s at 20 strokes a second): the chisel and its tip 3 cm down the axis.
    khy::interact::ObjectKey key;
    khy::interact::addMotors(e, { "Chisel", e.parts[1].uuid }, 1.0f / 40.0f, key);
    EXPECT_NEAR(key.slides.at("Chisel"), 0.03f, 1e-5f);
    EXPECT_NEAR(key.parts.at("Wheel"), 18.0f, 1e-3f); // 2 turns a second for 1/40 s
    const glm::mat4 at = khy::interact::partOf(e, key, glm::vec3(0.0f), "Chisel") * tip->local();
    EXPECT_NEAR(at[3].y, -0.53f, 1e-5f);
    // Written and read again: the same.
    std::map<std::string, khy::interact::Entry> again;
    ASSERT_TRUE(khy::interact::fromJson(khy::interact::toJson({ { "tools/jackhammer.glb", e } }), again, &why)) << why;
    const khy::interact::Entry& b = again.at("tools/jackhammer.glb");
    EXPECT_EQ(b.parts[1].uuid, e.parts[1].uuid);
    EXPECT_NEAR(b.parts[0].travel, 0.03f, 1e-5f);
    EXPECT_NEAR(b.shape("tip")->impactRadius, 0.04f, 1e-5f);
    EXPECT_EQ(b.shape("tip")->part, "Chisel");
}

// Named key poses (Kees 2026-11-30: idle, aim, dump_end): kept from the body's points with an id, read and written in
// the file, and put back in place of the points without touching the other shapes.
TEST(Interactions, KeyPosesKeepAndPutBackTheBodysPoints) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({"barrow": {"shapes": [
        {"name": "stand", "kind": "use", "pos": [0, 0, -1.15]},
        {"name": "hand_l", "kind": "grab", "pos": [0.27, 0.55, -0.8], "rot": [0, 90, 90]},
        {"name": "tip", "kind": "grab", "pos": [0, 0.3, 0.9]},
        {"name": "bone:spine_02", "kind": "use", "bone": "spine_02", "rot": [20, 0, 0]}]}})",
                                   all, &why))
        << why;
    interact::Entry& e = all["barrow"];
    interact::KeyPose idle = e.takePose("idle");
    ASSERT_EQ(idle.shapes.size(), 3u) << "stand, hand_l and the turned bone; not the tip";
    e.poses.push_back(idle);
    e.ensureIds();
    ASSERT_FALSE(e.poses[0].uuid.empty());
    const std::string id = e.poses[0].uuid;
    // Lift the hand into a dump_end pose, keep it, go back to idle.
    e.shapes[size_t(e.find("hand_l"))].position.y = 1.2f;
    e.poses.push_back(e.takePose("dump_end"));
    e.applyPose(*e.keyPose(id));
    EXPECT_FLOAT_EQ(e.shapes[size_t(e.find("hand_l"))].position.y, 0.55f);
    EXPECT_GE(e.find("tip"), 0) << "a shape that is not a body point stays";
    // Through the file and back.
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    const interact::Entry& r = again["barrow"];
    ASSERT_EQ(r.poses.size(), 2u);
    EXPECT_EQ(r.keyPose(id)->name, "idle");
    const interact::KeyPose* end = r.keyPose("dump_end");
    ASSERT_NE(end, nullptr);
    bool lifted = false;
    for (const interact::Shape& s : end->shapes) lifted = lifted || (s.name == "hand_l" && std::abs(s.position.y - 1.2f) < 1e-4f);
    EXPECT_TRUE(lifted);
    // Two poses with one name are refused.
    EXPECT_FALSE(interact::fromJson(R"({"x": {"poses": [{"name": "a"}, {"name": "a"}]}})", again, &why));
}

// The in-betweens (Kees 2026-11-30: "Claude builds the in-betweens"): exact at both ends, limbs ahead of the body half
// way, turns the short way, and a hand whose straight path crosses the body goes round it instead.
TEST(Interactions, InBetweensLeadWithTheLimbsAndGoRoundTheBody) {
    auto shape = [](const char* name, glm::vec3 pos, glm::vec3 rot = glm::vec3(0.0f)) {
        interact::Shape s;
        s.name = name;
        s.position = pos;
        s.rotationDegrees = rot;
        return s;
    };
    interact::KeyPose a, b;
    // The hand swaps sides straight through the body's line (from its right to its left at chest height), the stand
    // steps forward, the hand's turn crosses +-180 and the spine bends.
    a.shapes = { shape("stand", { 0, 0, 0 }), shape("hand_r", { -0.4f, 1.2f, 0 }, { 0, 170, 0 }), shape("bone:spine_02", {}, { 0, 0, 0 }),
                 shape("foot_l", { 0.1f, 0, 0 }) };
    b.shapes = { shape("stand", { 0, 0, 0.2f }), shape("hand_r", { 0.4f, 1.2f, 0.2f }, { 0, -170, 0 }), shape("bone:spine_02", {}, { 30, 0, 0 }),
                 shape("knee_l", { 0.1f, 0.5f, 0.1f }) };
    auto at = [](const interact::KeyPose& k, const std::string& n) -> const interact::Shape& {
        for (const interact::Shape& s : k.shapes)
            if (s.name == n) return s;
        static interact::Shape none;
        ADD_FAILURE() << "no " << n;
        return none;
    };
    const interact::KeyPose start = interact::inBetween(a, b, 0.0f), end = interact::inBetween(a, b, 1.0f);
    EXPECT_NEAR(glm::length(at(start, "hand_r").position - glm::vec3(-0.4f, 1.2f, 0)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::length(at(end, "hand_r").position - glm::vec3(0.4f, 1.2f, 0.2f)), 0.0f, 1e-5f);
    EXPECT_NEAR(at(end, "bone:spine_02").rotationDegrees.x, 30.0f, 1e-4f);
    // Each end is exactly its pose: the knee only the second pose has is not in the first's end, the foot only the
    // first has not in the second's.
    auto has = [](const interact::KeyPose& k, const char* n) {
        for (const interact::Shape& s : k.shapes)
            if (s.name == n) return true;
        return false;
    };
    EXPECT_TRUE(has(start, "foot_l"));
    EXPECT_FALSE(has(start, "knee_l"));
    EXPECT_TRUE(has(end, "knee_l"));
    EXPECT_FALSE(has(end, "foot_l"));
    EXPECT_EQ(start.shapes.size(), a.shapes.size());
    // Limbs lead, the body follows.
    const interact::KeyPose mid = interact::inBetween(a, b, 0.5f);
    const float handGone = (at(mid, "hand_r").position.z - 0.0f) / 0.2f;
    const float bodyGone = at(mid, "stand").position.z / 0.2f;
    EXPECT_GT(handGone, bodyGone + 0.1f);
    EXPECT_NEAR(at(mid, "bone:spine_02").rotationDegrees.x / 30.0f, bodyGone, 1e-4f);
    // The turn goes the short way through 180, not back through 0.
    float worstYawFrom180 = 0.0f;
    float closest = 1.0f;
    for (int i = 0; i <= 20; ++i) {
        const interact::KeyPose k = interact::inBetween(a, b, float(i) / 20.0f);
        const glm::vec3 fwd = glm::mat3(at(k, "hand_r").local()) * glm::vec3(0, 0, 1);
        worstYawFrom180 = std::max(worstYawFrom180, glm::degrees(std::acos(glm::clamp(-fwd.z, -1.0f, 1.0f))));
        const glm::vec3 h = at(k, "hand_r").position, st = at(k, "stand").position;
        closest = std::min(closest, glm::length(glm::vec2(h.x - st.x, h.z - st.z)));
    }
    EXPECT_LT(worstYawFrom180, 10.5f);
    // Round the body: never nearer its upright line than the 0.4 m it starts and ends at.
    EXPECT_GT(closest, 0.4f - 1e-3f);
}

// An impact point's form, material and speed (Kees 2026-11-30: "a line or small disc, a chisel edge ... can it cut
// rock"): kept in the file, a line touches as its edge's area, steel cuts stone and a wooden one glances off, and a
// sharp edge does more to stone than a blunt face with the same blow.
TEST(Interactions, ImpactLinesAndDiscsCutWhatIsSofter) {
    std::map<std::string, interact::Entry> all;
    std::string why;
    ASSERT_TRUE(interact::fromJson(R"({"chisel": {"shapes": [
        {"name": "edge", "kind": "grab", "pos": [0, 0, 0.2], "impact": {"impulse": 30, "radius": 0.0005, "form": "line", "length": 0.04, "speed": 6}},
        {"name": "face", "kind": "grab", "pos": [0, 0, -0.2], "impact": {"impulse": 30, "radius": 0.03, "speed": 6, "material": "wood"}},
        {"name": "tip", "kind": "grab", "pos": [0, 0, 0], "impact": {"impulse": 30, "radius": 0.01, "form": "disc"}}]}})",
                                   all, &why))
        << why;
    const interact::Entry& e = all["chisel"];
    const interact::Shape& edge = *e.shape("edge");
    EXPECT_EQ(edge.impactForm, interact::ImpactForm::Line);
    EXPECT_NEAR(edge.impactContactRadius(), std::sqrt(0.04f * 0.001f / 3.14159265f), 1e-6f);
    EXPECT_EQ(e.shape("tip")->impactForm, interact::ImpactForm::Disc);
    EXPECT_EQ(e.shape("face")->impactMaterial, "wood");
    // Through the file and back.
    std::map<std::string, interact::Entry> again;
    ASSERT_TRUE(interact::fromJson(interact::toJson(all), again, &why)) << why;
    EXPECT_EQ(again["chisel"].shape("edge")->impactForm, interact::ImpactForm::Line);
    EXPECT_NEAR(again["chisel"].shape("edge")->impactLength, 0.04f, 1e-5f);
    EXPECT_NEAR(again["chisel"].shape("edge")->impactSpeed, 6.0f, 1e-5f);
    EXPECT_EQ(again["chisel"].shape("face")->impactMaterial, "wood");
    // Steel cuts stone; wood glances off it.
    MaterialInfo::Response steel, wood;
    bool cuts = false;
    ASSERT_TRUE(interact::impactBlow(edge, "stone", 0.0f, 1.0f, steel, &cuts));
    EXPECT_TRUE(cuts);
    EXPECT_NE(steel.kind, MaterialInfo::Blow::None);
    ASSERT_TRUE(interact::impactBlow(*e.shape("face"), "stone", 0.0f, 1.0f, wood, &cuts));
    EXPECT_FALSE(cuts);
    EXPECT_EQ(wood.kind, MaterialInfo::Blow::None);
    EXPECT_FALSE(interact::impactBlow(edge, "no_such_material", 0.0f, 1.0f, steel, &cuts));
    // The same blow through a 1 mm edge against a steel face 3 cm wide: the edge's patch is the smaller.
    interact::Shape blunt = edge;
    blunt.impactForm = interact::ImpactForm::Point;
    blunt.impactRadius = 0.03f;
    MaterialInfo::Response flat;
    ASSERT_TRUE(interact::impactBlow(blunt, "stone", 0.0f, 1.0f, flat, &cuts));
    EXPECT_LT(edge.impactContactRadius(), blunt.impactContactRadius());
    EXPECT_GE(int(steel.kind), int(MaterialInfo::Blow::Chip));
}

// A hand's detour (RiderRig::planBetween plans them against the body) bends its path out in the middle of the move and
// not at all at the ends, which stay exactly their poses (BUILD's PC check: a chest lifted from low to high).
TEST(Interactions, InBetweensBendTheHandsOutByTheirDetours) {
    using khy::interact::KeyPose;
    using khy::interact::Shape;
    KeyPose low, high;
    Shape h;
    h.name = "hand_l";
    h.kind = khy::interact::ShapeKind::Grab;
    h.position = glm::vec3(0.12f, 0.35f, 0.3f);
    low.shapes.push_back(h);
    h.position = glm::vec3(0.12f, 1.25f, 0.3f);
    high.shapes.push_back(h);
    khy::interact::HandDetours plan;
    plan.hand[0].on = true;
    plan.hand[0].from = 0.3f;
    plan.hand[0].to = 0.6f;
    plan.hand[0].way = glm::vec3(0.2f, 0.0f, 0.0f);
    float before = 0.0f;
    for (int i = 0; i <= 40; ++i) {
        const float t = float(i) / 40.0f;
        const glm::vec3 p = khy::interact::inBetween(low, high, t, plan).shapes.at(0).position;
        const glm::vec3 straight = khy::interact::inBetween(low, high, t).shapes.at(0).position;
        EXPECT_NEAR(p.y, straight.y, 1e-5f);
        if (i == 0) {
            EXPECT_LT(glm::length(p - low.shapes[0].position), 1e-5f);
        }
        if (i == 40) {
            EXPECT_LT(glm::length(p - high.shapes[0].position), 1e-5f);
        }
        EXPECT_LT(std::abs((p.x - straight.x) - before), 0.06f) << "smooth, at t " << t;
        before = p.x - straight.x;
    }
    // Out in full along the stretch it would clip (t 0.4 is half way along the hand's eased path).
    const float mid = khy::interact::inBetween(low, high, 0.4f, plan).shapes.at(0).position.x;
    EXPECT_NEAR(mid, 0.12f + 0.2f, 1e-4f);
}
