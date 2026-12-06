// khy/VehicleRig.h: a vehicle's rig at play (KD gap 3, Kees 2026-12-06: the boom lift, road roller, skid loader and
// excavator driven from the seat): sticks follow their inputs, arm joints turn while held and stop at their limits, a
// drill head spins on, tank drive turns two tracks into speed and turn; the rig's key turns the parts, each after the
// part it hangs from (an excavator's bucket rides on its stick, the stick on its boom); and it all survives the file.
#include "khy/Interactions.h"
#include "khy/ObjectPose.h"
#include "khy/VehicleRig.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <map>
#include <string>

using namespace khy;

namespace {

// An excavator: a seat, two sticks (the hands' grab points on them), boom, stick and bucket joints (each part hanging from
// the one before), a drill head, tank drive.
interact::Entry excavator() {
    interact::Entry e;
    interact::Shape seat;
    seat.name = "seat";
    seat.kind = interact::ShapeKind::Sit;
    seat.position = { 0.0f, 1.0f, 0.0f };
    e.shapes.push_back(seat);
    interact::Shape hand;
    hand.name = "hand_l";
    hand.kind = interact::ShapeKind::Grab;
    hand.position = { -0.3f, 1.4f, 0.4f };
    hand.part = "Lever_L";
    e.shapes.push_back(hand);
    auto part = [&](const char* mesh, glm::vec3 pivot, const char* parent) {
        interact::Part p;
        p.mesh = mesh;
        p.kind = interact::PartKind::Animated;
        p.pivot = pivot;
        p.axis = { 1.0f, 0.0f, 0.0f };
        p.parent = parent;
        e.parts.push_back(p);
    };
    part("Lever_L", { -0.3f, 1.2f, 0.4f }, "");
    part("Boom", { 0.0f, 1.5f, 1.0f }, "");
    part("Stick", { 0.0f, 3.5f, 4.0f }, "Boom");
    part("Bucket", { 0.0f, 1.0f, 6.0f }, "Stick");
    part("Drill", { 0.0f, 1.0f, 6.0f }, "Stick");
    interact::Vehicle& v = e.vehicle;
    v.seat = "seat";
    v.drive = interact::DriveKind::Tank;
    v.maxSpeed = 2.0f;
    v.turnRate = 30.0f;
    v.controls.push_back({ "left stick", "", "Lever_L", "hand_l", "boom", -20.0f, 20.0f });
    v.joints.push_back({ "boom", "", "Boom", "boom", -40.0f, 30.0f, 20.0f, false });
    v.joints.push_back({ "stick", "", "Stick", "stick", -60.0f, 60.0f, 30.0f, false });
    v.joints.push_back({ "bucket", "", "Bucket", "bucket", -90.0f, 45.0f, 45.0f, false });
    v.joints.push_back({ "drill", "", "Drill", "drill", 0.0f, 0.0f, 2.0f, true });
    return e;
}

glm::vec3 moved(const interact::Entry& e, const interact::ObjectKey& k, const std::string& mesh, glm::vec3 p) {
    return glm::vec3(interact::partOf(e, k, glm::vec3(0.0f), mesh) * glm::vec4(p, 1.0f));
}

} // namespace

TEST(VehicleRig, TankDriveTurnsTwoTracksIntoSpeedAndTurn) {
    float speed = 0.0f, turn = 0.0f;
    vehicle::tankDrive(1.0f, 1.0f, 2.0f, 30.0f, speed, turn);
    EXPECT_FLOAT_EQ(speed, 2.0f);
    EXPECT_FLOAT_EQ(turn, 0.0f);
    vehicle::tankDrive(1.0f, -1.0f, 2.0f, 30.0f, speed, turn);
    EXPECT_FLOAT_EQ(speed, 0.0f) << "tracks against each other turn it on the spot";
    EXPECT_FLOAT_EQ(turn, 30.0f) << "the left track ahead turns it right";
    vehicle::tankDrive(-1.0f, -0.5f, 2.0f, 30.0f, speed, turn);
    EXPECT_FLOAT_EQ(speed, -1.5f);
    EXPECT_FLOAT_EQ(turn, -7.5f);
}

TEST(VehicleRig, JointsTurnWhileHeldAndStopAtTheirLimits) {
    vehicle::Rig rig(excavator().vehicle);
    for (int i = 0; i < 60; ++i) rig.step({ { "boom", 1.0f } }, 0.1f); // 6 s at 20 degrees a second: past 30
    EXPECT_FLOAT_EQ(rig.state().joints.at("boom"), 30.0f);
    EXPECT_FLOAT_EQ(rig.state().joints.at("stick"), 0.0f) << "a joint whose input is not held stays";
    for (int i = 0; i < 10; ++i) rig.step({ { "boom", -0.5f } }, 0.1f); // 1 s at half speed down: 10 degrees
    EXPECT_NEAR(rig.state().joints.at("boom"), 20.0f, 1e-3f);
    for (int i = 0; i < 5; ++i) rig.step({ { "drill", 1.0f } }, 0.1f); // 0.5 s at 2 turns a second: once round
    EXPECT_NEAR(rig.state().joints.at("drill"), 0.0f, 1e-2f);
    rig.step({ { "drill", 1.0f } }, 0.05f);
    EXPECT_NEAR(rig.state().joints.at("drill"), 36.0f, 1e-2f) << "a drill head spins on, no limits";
}

TEST(VehicleRig, SticksFollowTheirInputsWithoutJumping) {
    vehicle::Rig rig(excavator().vehicle);
    rig.step({ { "boom", 1.0f } }, 1.0f / 60.0f);
    const float first = rig.state().controls.at("left stick");
    EXPECT_GT(first, 0.0f);
    EXPECT_LT(first, 0.5f) << "one frame does not throw the stick over";
    for (int i = 0; i < 60; ++i) rig.step({ { "boom", 1.0f } }, 1.0f / 60.0f);
    EXPECT_NEAR(rig.state().controls.at("left stick"), 1.0f, 1e-3f);
    EXPECT_FLOAT_EQ(rig.key().parts.at("Lever_L"), 20.0f) << "full forward: the lever at its max";
}

TEST(VehicleRig, ThePartsRideOnThePartsTheyHangFrom) {
    const interact::Entry e = excavator();
    vehicle::Rig rig(e.vehicle);
    rig.setJoint("boom", 30.0f);
    const interact::ObjectKey k = rig.key();
    const glm::vec3 tip(0.0f, 1.0f, 7.0f); // the bucket's teeth
    const glm::vec3 still = moved(e, interact::ObjectKey{}, "Bucket", tip);
    const glm::vec3 raised = moved(e, k, "Bucket", tip);
    EXPECT_NEAR(glm::length(still - tip), 0.0f, 1e-5f);
    // Only the boom turned: the bucket swung about the boom's pivot (x axis) by 30 degrees, as one piece with it.
    const glm::vec3 boomPivot(0.0f, 1.5f, 1.0f);
    const glm::vec3 expect = glm::vec3(glm::translate(glm::mat4(1.0f), boomPivot) * glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(1, 0, 0)) *
                                       glm::translate(glm::mat4(1.0f), -boomPivot) * glm::vec4(tip, 1.0f));
    EXPECT_NEAR(glm::length(raised - expect), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::length(raised - boomPivot), glm::length(tip - boomPivot), 1e-4f) << "the arm keeps its length";
    // The hand's grab point rides on its lever.
    rig.step({ { "boom", 1.0f } }, 0.5f);
    const interact::Shape* hand = e.shape("hand_l");
    ASSERT_NE(hand, nullptr);
    const glm::vec3 handNow = moved(e, rig.key(), hand->part, hand->position);
    EXPECT_GT(glm::length(handNow - hand->position), 0.01f) << "the hand goes with the stick";
}

TEST(VehicleRig, TheRigSurvivesTheFile) {
    std::map<std::string, interact::Entry> in{ { "excavator.glb", excavator() } };
    in["excavator.glb"].ensureIds();
    const std::string text = interact::toJson(in);
    std::map<std::string, interact::Entry> out;
    std::string error;
    ASSERT_TRUE(interact::fromJson(text, out, &error)) << error << "\n" << text;
    const interact::Entry& e = out.at("excavator.glb");
    EXPECT_EQ(e.vehicle.seat, "seat");
    EXPECT_EQ(e.vehicle.drive, interact::DriveKind::Tank);
    ASSERT_EQ(e.vehicle.joints.size(), 4u);
    EXPECT_EQ(e.vehicle.joints[3].name, "drill");
    EXPECT_TRUE(e.vehicle.joints[3].spin);
    EXPECT_FLOAT_EQ(e.vehicle.joints[0].maxDegrees, 30.0f);
    ASSERT_EQ(e.vehicle.controls.size(), 1u);
    EXPECT_EQ(e.vehicle.controls[0].hand, "hand_l");
    EXPECT_FALSE(e.vehicle.controls[0].uuid.empty()) << "UUID everywhere";
    ASSERT_NE(e.part("Bucket"), nullptr);
    EXPECT_EQ(e.part("Bucket")->parent, "Stick");
    EXPECT_EQ(interact::toJson(out), text) << "written again, the same";
}
