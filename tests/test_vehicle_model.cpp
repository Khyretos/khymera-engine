// vehicle.spawn's model split (kke/VehicleModel.h) and the motorcycle (VehicleDesc::maxLeanDegrees).
#include "kke/RiderPose.h"
#include "kke/RigidWorld.h"
#include "kke/VehicleModel.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace {

// A box mesh named `name` from lo to hi.
kke::ModelMesh box(const char* name, const glm::vec3& lo, const glm::vec3& hi) {
    kke::ModelMesh m;
    m.name = name;
    for (int i = 0; i < 8; ++i) {
        kke::ModelVertex v{};
        v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
        m.vertices.push_back(v);
    }
    m.indices = { 0, 1, 2 };
    return m;
}

} // namespace

TEST(VehicleModel, ABikeIsTakenApartFrontWheelFirst) {
    kke::ModelData bike;
    bike.meshes = { box("Bike_01", { -0.3f, 0.3f, -0.8f }, { 0.3f, 1.0f, 0.9f }),
                    box("Bike_01_Wheel_Rear", { -0.1f, 0.0f, -1.0f }, { 0.1f, 0.66f, -0.34f }),
                    box("Bike_01_Wheel_Front", { -0.08f, 0.0f, 0.6f }, { 0.08f, 0.62f, 1.22f }),
                    box("Bike_01_Kickstand", { -0.2f, 0.0f, -0.1f }, { -0.1f, 0.3f, 0.0f }) };
    kke::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(kke::splitVehicleModel(bike, parts, &why)) << why;
    EXPECT_TRUE(parts.bike());
    ASSERT_EQ(parts.wheels.size(), 2u);
    EXPECT_NEAR(parts.centres[0].z, 0.91f, 1e-4f);
    EXPECT_NEAR(parts.centres[1].z, -0.67f, 1e-4f);
    EXPECT_NEAR(parts.radius[0], 0.31f, 1e-4f);
    EXPECT_NEAR(parts.wheels[0].meshes[0].vertices[0].position.y, -0.31f, 1e-4f) << "the wheel is centred on itself";
    EXPECT_EQ(parts.body.meshes.size(), 1u) << "the kickstand is up while riding";
}

TEST(VehicleModel, ACarsWheelsComeFrontLeftFirstAndASteeringWheelStays) {
    kke::ModelData car;
    car.meshes = { box("Car", { -0.9f, 0.3f, -2.0f }, { 0.9f, 1.4f, 2.0f }),
                   box("Car_SteeringWheel", { 0.2f, 0.9f, 0.3f }, { 0.5f, 1.1f, 0.4f }),
                   box("Car_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }),
                   box("Car_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                   box("Car_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                   box("Car_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }) };
    kke::VehicleModelParts parts;
    ASSERT_TRUE(kke::splitVehicleModel(car, parts));
    ASSERT_EQ(parts.wheels.size(), 4u);
    EXPECT_GT(parts.centres[0].x, 0.0f);
    EXPECT_GT(parts.centres[0].z, 0.0f); // front left
    EXPECT_LT(parts.centres[1].x, 0.0f);
    EXPECT_GT(parts.centres[1].z, 0.0f); // front right
    EXPECT_GT(parts.centres[2].x, 0.0f);
    EXPECT_LT(parts.centres[2].z, 0.0f); // rear left
    EXPECT_EQ(parts.body.meshes.size(), 2u);
}

TEST(VehicleModel, ACarsDriverSitsOnTheLeftFrontCushion) {
    // Synty's cars: all seats in one part (cushions and backrests) and a "SteeringW" wheel.
    kke::ModelMesh seats = box("Car_Seats_01", { 0.15f, 0.3f, -0.1f }, { 0.65f, 0.5f, 0.5f }); // left cushion
    for (const kke::ModelMesh& part : { box("", { 0.15f, 0.3f, -0.3f }, { 0.65f, 1.2f, -0.1f }),   // left backrest
                                        box("", { -0.65f, 0.3f, -0.1f }, { -0.15f, 0.5f, 0.5f }), // right cushion
                                        box("", { 0.15f, 0.3f, -1.6f }, { 0.65f, 0.55f, -1.0f }) }) // behind: a rear seat
        seats.vertices.insert(seats.vertices.end(), part.vertices.begin(), part.vertices.end());
    kke::ModelData car;
    car.meshes = { box("Car", { -0.9f, 0.1f, -2.0f }, { 0.9f, 1.4f, 2.0f }), seats,
                   box("Car_SteeringW", { 0.2f, 0.75f, 0.55f }, { 0.6f, 0.95f, 0.65f }),
                   box("Car_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }),
                   box("Car_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                   box("Car_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                   box("Car_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }) };
    kke::VehicleModelParts parts;
    ASSERT_TRUE(kke::splitVehicleModel(car, parts));
    EXPECT_NEAR(parts.seat.x, 0.4f, 1e-4f) << "the left seat";
    EXPECT_NEAR(parts.seat.y, 0.5f, 1e-4f) << "the cushion's top, not the backrest's";
    EXPECT_GT(parts.seat.z, -0.1f);
    EXPECT_LT(parts.seat.z, 0.5f);
    EXPECT_TRUE(parts.hasHandle) << "SteeringW is the steering wheel";
    EXPECT_NEAR(parts.handle.y, 0.85f, 1e-4f);
}

TEST(VehicleModel, ABikesHandsGoToTheEndsOfItsHandlebars) {
    // A handlebar part: a clamp and stem low in the middle, grips high and wide.
    kke::ModelMesh bars = box("Bike_Handlebars", { -0.05f, 0.5f, 0.55f }, { 0.05f, 0.9f, 0.75f });
    for (const kke::ModelMesh& part : { box("", { 0.28f, 0.9f, 0.55f }, { 0.32f, 0.94f, 0.59f }),
                                        box("", { -0.32f, 0.9f, 0.55f }, { -0.28f, 0.94f, 0.59f }) })
        bars.vertices.insert(bars.vertices.end(), part.vertices.begin(), part.vertices.end());
    kke::ModelData bike;
    bike.meshes = { box("Bike", { -0.3f, 0.3f, -0.8f }, { 0.3f, 0.8f, 0.9f }), bars,
                    box("Bike_Wheel_Rear", { -0.1f, 0.0f, -1.0f }, { 0.1f, 0.66f, -0.34f }),
                    box("Bike_Wheel_Front", { -0.08f, 0.0f, 0.6f }, { 0.08f, 0.62f, 1.22f }) };
    kke::VehicleModelParts parts;
    ASSERT_TRUE(kke::splitVehicleModel(bike, parts));
    EXPECT_NEAR(parts.handle.y, 0.92f, 1e-4f);
    EXPECT_NEAR(parts.handle.z, 0.57f, 1e-4f);
    EXPECT_NEAR(parts.handleReach, 0.29f, 1e-4f);
}

TEST(VehicleModel, AModelWithoutWheelsSaysWhy) {
    kke::ModelData crate;
    crate.meshes = { box("Crate", { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }) };
    kke::VehicleModelParts parts;
    std::string why;
    EXPECT_FALSE(kke::splitVehicleModel(crate, parts, &why));
    EXPECT_NE(why.find("wheel"), std::string::npos);
}

TEST(Motorcycle, StandsAtRestDrivesAndStaysUpWhileTurning) {
    kke::RigidWorld::Settings settings;
    settings.threads = 0;
    kke::RigidWorld w(settings);
    if (!w.supports(kke::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    kke::RigidWorld::BodyDesc ground;
    ground.motion = kke::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    kke::VehicleDesc d;
    d.halfExtents = glm::vec3(0.18f, 0.25f, 0.5f);
    d.boxOffset = glm::vec3(0.0f, 0.6f, 0.0f);
    d.centerOfMassOffset = glm::vec3(0.0f, -0.2f, 0.0f);
    d.mass = 240.0f;
    d.maxTorque = 150.0f;
    d.maxRpm = 10000.0f;
    d.shiftUpRpm = 8000.0f;
    d.shiftDownRpm = 3000.0f;
    d.gearRatios = { 2.27f, 1.63f, 1.3f, 1.09f, 0.96f, 0.88f };
    d.differentialRatio = 4.8f;
    d.maxLeanDegrees = 45.0f;
    d.antiRollStiffness = 0.0f;
    for (int i = 0; i < 2; ++i) {
        kke::VehicleWheelDesc wheel;
        wheel.radius = 0.31f;
        wheel.width = 0.15f;
        wheel.suspensionMin = 0.12f;
        wheel.suspensionMax = 0.34f;
        wheel.suspensionFrequency = i == 0 ? 1.5f : 2.0f;
        wheel.casterDegrees = i == 0 ? 28.0f : 0.0f;
        const glm::vec3 down = glm::normalize(glm::vec3(0.0f, -1.0f, std::tan(glm::radians(wheel.casterDegrees))));
        wheel.position = glm::vec3(0.0f, 0.31f, i == 0 ? 0.75f : -0.7f) - down * 0.28f;
        wheel.maxSteerDegrees = i == 0 ? 30.0f : 0.0f;
        wheel.maxBrakeTorque = i == 0 ? 500.0f : 250.0f;
        d.wheels.push_back(wheel);
    }
    d.position = glm::vec3(0.0f, 0.1f, 0.0f);
    const auto bike = w.addVehicle(d);
    ASSERT_NE(bike, 0u);
    const auto body = w.vehicleBody(bike);
    auto upright = [&] { return (w.rotation(body) * glm::vec3(0.0f, 1.0f, 0.0f)).y; };
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(upright(), 0.95f) << "it stands at rest";
    kke::VehicleInput in;
    in.throttle = 0.6f;
    w.setVehicleInput(bike, in);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(w.position(body).z, 5.0f) << "it drives forward";
    const float x0 = w.position(body).x;
    in.throttle = 0.35f;
    in.steer = 0.5f;
    w.setVehicleInput(bike, in);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(upright(), 0.6f) << "it leans into the turn without falling";
    EXPECT_LT(w.position(body).x - x0, -0.5f) << "steering right turns it to its right (-X)";
}

// The Synty motorbike's own numbers (vehicle.spawn on soucouyant 2026-11-28), dropped from 0.4 m: it lands, stands
// and drives without throwing itself over.
TEST(Motorcycle, AModelsBikeLandsStandsAndDrives) {
    kke::RigidWorld::Settings settings;
    settings.threads = 0;
    kke::RigidWorld w(settings);
    if (!w.supports(kke::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    kke::RigidWorld::BodyDesc ground;
    ground.motion = kke::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    kke::VehicleModelParts parts;
    parts.wheels.resize(2);
    parts.centres = { { 0.0f, 0.31f, 0.90f }, { 0.0f, 0.33f, -0.63f } };
    parts.radius = { 0.31f, 0.33f };
    parts.width = { 0.16f, 0.26f };
    parts.boundsMin = { -0.33f, 0.18f, -0.74f };
    parts.boundsMax = { 0.33f, 0.99f, 1.10f };
    kke::VehicleDesc d = kke::describeVehicle(parts);
    d.position = glm::vec3(0.0f, 0.4f, 0.0f);
    const auto bike = w.addVehicle(d);
    const auto body = w.vehicleBody(bike);
    auto upright = [&] { return (w.rotation(body) * glm::vec3(0.0f, 1.0f, 0.0f)).y; };
    float highest = -1.0f;
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        if (i > 30) highest = std::max(highest, w.position(body).y);
    }
    EXPECT_GT(upright(), 0.95f) << "it stands after the drop, at " << w.position(body).y;
    EXPECT_NEAR(w.position(body).y, 0.0f, 0.06f) << "the wheels sit where the art has them";
    EXPECT_LT(highest, 0.2f) << "it does not bounce itself into the air";
    kke::VehicleInput in;
    in.throttle = 0.5f;
    w.setVehicleInput(bike, in);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(upright(), 0.95f);
    EXPECT_GT(w.position(body).z, 5.0f);
    in.throttle = 0.35f;
    in.steer = -0.5f;
    w.setVehicleInput(bike, in);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(upright(), 0.6f) << "it leans into the turn without falling";
}

TEST(RiderPose, TheBackLeansToGripsOutOfReach) {
    // A stick person facing +Z: hips at the origin, a 0.5 m back, 0.3 m upper and lower arms, a head.
    kke::ModelData person;
    auto bone = [&person](const char* name, int parent, const glm::vec3& at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        person.bones.push_back(b);
        return int(person.bones.size()) - 1;
    };
    const int pelvis = bone("pelvis", -1, glm::vec3(0.0f));
    const int s1 = bone("spine_01", pelvis, { 0.0f, 0.1f, 0.0f });
    const int s2 = bone("spine_02", s1, { 0.0f, 0.2f, 0.0f });
    const int s3 = bone("spine_03", s2, { 0.0f, 0.2f, 0.0f });
    bone("neck_01", s3, { 0.0f, 0.15f, 0.0f });
    const int upper = bone("upperarm_l", s3, { 0.2f, 0.05f, 0.0f });
    const int lower = bone("lowerarm_l", upper, { 0.0f, -0.3f, 0.001f });
    const int hand = bone("hand_l", lower, { 0.0f, -0.3f, 0.0f });
    kke::RiderRig rig(person);
    kke::VehicleRiderPoints points;
    points.seat = glm::mat4(1.0f);
    points.hasHand[0] = true;
    const glm::mat4 place = rig.place(points);
    // A grip 0.8 m in front of the hips at their height plus 0.3: upright, the arm (0.6 m) stops well short.
    points.hand[0] = glm::vec3(place * glm::vec4(0.2f, 0.3f, 0.8f, 1.0f));
    const std::vector<glm::mat4> bones = rig.bones(points);
    const glm::vec3 grip = glm::vec3(glm::inverse(place) * glm::vec4(points.hand[0], 1.0f));
    EXPECT_LT(glm::length(glm::vec3(bones[size_t(hand)][3]) - grip), 0.1f) << "the hand reaches the grip";
    EXPECT_GT(bones[size_t(s3)][3].z, 0.15f) << "by leaning the back forward";
    // A grip in easy reach leaves the back upright.
    points.hand[0] = glm::vec3(place * glm::vec4(0.2f, 0.3f, 0.35f, 1.0f));
    EXPECT_NEAR(rig.bones(points)[size_t(s3)][3].z, 0.0f, 1e-3f);
}

TEST(RiderPose, TheVehiclesOwnShapesWinAndPolesAreOptional) {
    kke::VehicleModelParts parts;
    parts.wheels.resize(2);
    parts.centres = { { 0.0f, 0.31f, 0.9f }, { 0.0f, 0.33f, -0.63f } };
    parts.boundsMin = { -0.33f, 0.18f, -0.74f };
    parts.boundsMax = { 0.33f, 0.99f, 1.1f };
    parts.seat = { 0.0f, 0.83f, -0.1f };
    parts.hasHandle = true;
    parts.handle = { 0.0f, 0.95f, 0.45f };
    parts.handleReach = 0.28f;
    const auto guesses = kke::vehicleRiderShapes(parts);
    kke::interact::Entry own;
    kke::interact::Shape hand;
    hand.name = "hand_l";
    hand.position = { 0.4f, 1.0f, 0.5f };
    own.shapes.push_back(hand);
    const glm::mat4 vehicle = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));
    const kke::VehicleRiderPoints p = kke::riderPoints(vehicle, &own, guesses);
    EXPECT_NEAR(p.hand[0].x, 10.4f, 1e-4f) << "its own hand_l";
    EXPECT_NEAR(p.hand[1].x, 9.72f, 1e-4f) << "the guessed right hand on the handlebar";
    EXPECT_TRUE(p.hasFoot[0] && p.hasFoot[1]);
    EXPECT_FALSE(p.hasKnee[0] || p.hasElbow[1]);
    EXPECT_NEAR(p.seat[3].y, 0.83f, 1e-4f);
}

// Bone rotation (Kees 2026-11-28: one system, any bone): a "bone:<bone>" shape turns that bone about its joint on top of
// the sitting pose, whatever bone it is: the neck (the reach leaves it), the hand at the end of a reached arm, and the
// forearm the reach itself solves.
TEST(RiderPose, BoneRotationsTurnAnyBone) {
    kke::ModelData person;
    auto bone = [&person](const char* name, int parent, const glm::vec3& at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        person.bones.push_back(b);
        return int(person.bones.size()) - 1;
    };
    const int pelvis = bone("pelvis", -1, glm::vec3(0.0f));
    const int s1 = bone("spine_01", pelvis, { 0.0f, 0.1f, 0.0f });
    const int s2 = bone("spine_02", s1, { 0.0f, 0.2f, 0.0f });
    const int s3 = bone("spine_03", s2, { 0.0f, 0.2f, 0.0f });
    const int neck = bone("neck_01", s3, { 0.0f, 0.15f, 0.0f });
    const int head = bone("Head", neck, { 0.0f, 0.1f, 0.0f });
    const int upper = bone("upperarm_l", s3, { 0.2f, 0.05f, 0.0f });
    const int lower = bone("lowerarm_l", upper, { 0.0f, -0.3f, 0.001f });
    const int hand = bone("hand_l", lower, { 0.0f, -0.3f, 0.0f });
    const int finger = bone("index_01_l", hand, { 0.0f, -0.1f, 0.0f });
    kke::RiderRig rig(person);

    kke::interact::Entry own;
    kke::interact::Shape grip;
    grip.name = "hand_l";
    grip.position = { 0.2f, 0.3f, 0.35f };
    own.shapes.push_back(grip);
    const glm::mat4 vehicle(1.0f);
    const glm::vec3 seat(0.0f, -0.14f, 0.0f);
    const auto plain = rig.bones(kke::riderPoints(vehicle, &own, {}, seat));
    auto at = [](const std::vector<glm::mat4>& pose, int b) { return glm::vec3(pose[size_t(b)][3]); };
    auto turned = [&own, &rig, &vehicle, &seat](const char* bone, const glm::vec3& degrees) {
        kke::interact::Entry e = own;
        kke::interact::Shape t;
        t.name = std::string(kke::interact::kBoneRotationPrefix) + bone;
        t.kind = kke::interact::ShapeKind::Use;
        t.bone = bone;
        t.rotationDegrees = degrees;
        e.shapes.push_back(t);
        const kke::VehicleRiderPoints p = kke::riderPoints(vehicle, &e, {}, seat);
        EXPECT_EQ(p.boneTurns.size(), 1u);
        return rig.bones(p);
    };

    // The neck turned 40 degrees forward: the head moves, the back and the reaching hand stay.
    const auto nod = turned("neck_01", { 40.0f, 0.0f, 0.0f });
    EXPECT_GT(glm::length(at(nod, head) - at(plain, head)), 0.03f) << "the head moves";
    EXPECT_LT(glm::length(at(nod, s3) - at(plain, s3)), 1e-4f) << "the back stays";
    EXPECT_LT(glm::length(at(nod, hand) - at(plain, hand)), 1e-3f) << "the hand still holds";

    // The hand turned 60 degrees: the wrist stays on the grip, the fingers swing round it.
    const auto wrist = turned("hand_l", { 60.0f, 0.0f, 0.0f });
    EXPECT_LT(glm::length(at(wrist, hand) - at(plain, hand)), 1e-3f) << "the wrist stays";
    EXPECT_GT(glm::length(at(wrist, finger) - at(plain, finger)), 0.02f) << "the hand turns";

    // The forearm, which the reach solves: still turned after it (the hand leaves the grip, as asked).
    const auto fore = turned("lowerarm_l", { 0.0f, 0.0f, 45.0f });
    EXPECT_LT(glm::length(at(fore, lower) - at(plain, lower)), 1e-3f) << "the elbow stays";
    EXPECT_GT(glm::length(at(fore, hand) - at(plain, hand)), 0.05f) << "the forearm turns";
}
