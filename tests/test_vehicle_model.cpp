// vehicle.spawn's model split (khy/VehicleModel.h) and the motorcycle (VehicleDesc::maxLeanDegrees).
#include "khy/RiderFit.h"
#include "khy/RiderPose.h"
#include "khy/RigidWorld.h"
#include "khy/VehicleModel.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// A box mesh named `name` from lo to hi.
khy::ModelMesh box(const char* name, const glm::vec3& lo, const glm::vec3& hi) {
    khy::ModelMesh m;
    m.name = name;
    for (int i = 0; i < 8; ++i) {
        khy::ModelVertex v{};
        v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
        m.vertices.push_back(v);
    }
    m.indices = { 0, 1, 2 };
    return m;
}

} // namespace

TEST(VehicleModel, ABikeIsTakenApartFrontWheelFirst) {
    khy::ModelData bike;
    bike.meshes = { box("Bike_01", { -0.3f, 0.3f, -0.8f }, { 0.3f, 1.0f, 0.9f }),
                    box("Bike_01_Wheel_Rear", { -0.1f, 0.0f, -1.0f }, { 0.1f, 0.66f, -0.34f }),
                    box("Bike_01_Wheel_Front", { -0.08f, 0.0f, 0.6f }, { 0.08f, 0.62f, 1.22f }),
                    box("Bike_01_Kickstand", { -0.2f, 0.0f, -0.1f }, { -0.1f, 0.3f, 0.0f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(bike, parts, &why)) << why;
    EXPECT_TRUE(parts.bike());
    ASSERT_EQ(parts.wheels.size(), 2u);
    EXPECT_NEAR(parts.centres[0].z, 0.91f, 1e-4f);
    EXPECT_NEAR(parts.centres[1].z, -0.67f, 1e-4f);
    EXPECT_NEAR(parts.radius[0], 0.31f, 1e-4f);
    EXPECT_NEAR(parts.wheels[0].meshes[0].vertices[0].position.y, -0.31f, 1e-4f) << "the wheel is centred on itself";
    EXPECT_EQ(parts.body.meshes.size(), 1u) << "the kickstand is up while riding";
}

TEST(VehicleModel, ACarsWheelsComeFrontLeftFirstAndASteeringWheelStays) {
    khy::ModelData car;
    car.meshes = { box("Car", { -0.9f, 0.3f, -2.0f }, { 0.9f, 1.4f, 2.0f }),
                   box("Car_SteeringWheel", { 0.2f, 0.9f, 0.3f }, { 0.5f, 1.1f, 0.4f }),
                   box("Car_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }),
                   box("Car_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                   box("Car_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                   box("Car_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }) };
    khy::VehicleModelParts parts;
    ASSERT_TRUE(khy::splitVehicleModel(car, parts));
    ASSERT_EQ(parts.wheels.size(), 4u);
    EXPECT_GT(parts.centres[0].x, 0.0f);
    EXPECT_GT(parts.centres[0].z, 0.0f); // front left
    EXPECT_LT(parts.centres[1].x, 0.0f);
    EXPECT_GT(parts.centres[1].z, 0.0f); // front right
    EXPECT_GT(parts.centres[2].x, 0.0f);
    EXPECT_LT(parts.centres[2].z, 0.0f); // rear left
    EXPECT_EQ(parts.body.meshes.size(), 2u);
}

// G670: a model with a steering wheel and no seat part seats its driver behind the wheel, not in the body's middle
// (a truck's cab is at its front: the middle was behind the cab, outside it).
TEST(VehicleModel, NoSeatPartTheDriverSitsBehindTheSteeringWheel) {
    khy::ModelData truck;
    truck.meshes = { box("Truck", { -1.1f, 0.5f, -4.0f }, { 1.1f, 3.0f, 3.0f }),
                     box("Truck_SteeringW", { 0.4f, 1.9f, 2.3f }, { 0.8f, 2.1f, 2.4f }),
                     box("Truck_Wheel_fl", { 0.9f, 0.0f, 1.5f }, { 1.2f, 1.0f, 2.5f }),
                     box("Truck_Wheel_fr", { -1.2f, 0.0f, 1.5f }, { -0.9f, 1.0f, 2.5f }),
                     box("Truck_Wheel_rl", { 0.9f, 0.0f, -3.3f }, { 1.2f, 1.0f, -2.3f }),
                     box("Truck_Wheel_rr", { -1.2f, 0.0f, -3.3f }, { -0.9f, 1.0f, -2.3f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(truck, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, 0.6f, 1e-4f) << "in line with the wheel";
    EXPECT_NEAR(parts.seat.y, 1.55f, 1e-4f) << "0.45 m under the wheel's middle";
    EXPECT_NEAR(parts.seat.z, 1.95f, 1e-4f) << "0.4 m behind it, in the cab, not the body's middle (-0.5)";
}

namespace {

// A flat floor (two triangles, facing up) at height y from (x0, z0) to (x1, z1).
khy::ModelMesh floorQuad(const char* name, float y, float x0, float z0, float x1, float z1) {
    khy::ModelMesh m;
    m.name = name;
    for (const glm::vec3& p : { glm::vec3(x0, y, z0), glm::vec3(x1, y, z0), glm::vec3(x1, y, z1), glm::vec3(x0, y, z1) }) {
        khy::ModelVertex v{};
        v.position = p;
        m.vertices.push_back(v);
    }
    m.indices = { 0, 2, 1, 0, 3, 2 };
    return m;
}

} // namespace

// G668 (KD G671: the Pickup's rider had feet 0.81 m and legs 0.71 m through its shell at every scale): a low cab's
// driver puts the feet on the cab's floor ahead of the hips, not at the body's bottom under it, and sits over that
// floor. The Synty Pickup's sizes: wheel 0.20..0.70 across, 1.13..1.57 up, 0.48..0.79 along; body from 0.23 up.
TEST(VehicleModel, ALowCabsDriverPutsTheFeetOnItsFloor) {
    auto pickup = [](float floorY) {
        khy::ModelData m;
        m.meshes = { box("Pickup", { -1.27f, 0.23f, -3.0f }, { 1.27f, 2.19f, 3.0f }),
                     box("Pickup_SteeringW", { 0.20f, 1.13f, 0.48f }, { 0.70f, 1.57f, 0.79f }),
                     box("Pickup_Wheel_fl", { 0.77f, 0.0f, 1.25f }, { 1.14f, 0.88f, 2.13f }),
                     box("Pickup_Wheel_fr", { -1.14f, 0.0f, 1.25f }, { -0.77f, 0.88f, 2.13f }),
                     box("Pickup_Wheel_rl", { 0.77f, 0.0f, -2.26f }, { 1.14f, 0.88f, -1.38f }),
                     box("Pickup_Wheel_rr", { -1.14f, 0.0f, -2.26f }, { -0.77f, 0.88f, -1.38f }) };
        if (floorY > 0.0f) m.meshes.push_back(floorQuad("Pickup_Cab", floorY, -0.9f, -0.5f, 0.9f, 1.2f));
        return m;
    };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(pickup(0.73f), parts, &why)) << why;
    ASSERT_TRUE(parts.hasFeet);
    EXPECT_NEAR(parts.feet.y, 0.76f, 1e-4f) << "the soles on the floor, not at the body's bottom (0.28)";
    EXPECT_NEAR(parts.feet.z, 0.985f, 1e-4f) << "0.75 m ahead of the hips";
    EXPECT_NEAR(parts.feet.x, 0.45f, 1e-4f) << "in line with the hips";
    EXPECT_NEAR(parts.seat.y, 1.01f, 1e-4f) << "the hips 0.28 m over the floor (the wheel alone put them at 0.90)";
    EXPECT_NEAR(parts.seat.z, 0.235f, 1e-4f) << "still 0.4 m behind the wheel";
    for (const khy::interact::Shape& s : khy::vehicleRiderShapes(parts))
        if (s.name == "foot_l" || s.name == "foot_r") {
            EXPECT_NEAR(s.position.y, 0.76f, 1e-4f) << s.name;
        }

    // no floor in the cab (or only the chassis just over the bottom): as before
    for (const float floorY : { 0.0f, 0.30f }) {
        khy::VehicleModelParts old;
        ASSERT_TRUE(khy::splitVehicleModel(pickup(floorY), old, &why)) << why;
        EXPECT_FALSE(old.hasFeet) << floorY;
        EXPECT_NEAR(old.seat.y, 0.90f, 1e-4f) << floorY;
    }
}

// G670 (BUILD be78b53e6: the mini loader's, cherry picker's and excavators' riders sat on the body outside the cab): no
// seat part and no steering wheel, the driver sits under the cab's glass, at its middle, 0.55 m under its lowest edge.
TEST(VehicleModel, NoSeatNoWheelTheDriverSitsUnderTheCabsGlass) {
    khy::ModelData loader;
    loader.materials.resize(2);
    loader.materials[0].name = "PolygonConstruction_Mat";
    loader.materials[1].name = "Glass";
    khy::ModelMesh glass = box("Loader_Cab_Glass", { -0.7f, 1.6f, -1.2f }, { 0.1f, 2.4f, -0.4f });
    glass.material = 1;
    loader.meshes = { box("Loader", { -0.9f, 0.4f, -2.0f }, { 0.9f, 2.5f, 2.0f }), glass,
                      box("Loader_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                      box("Loader_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }),
                      box("Loader_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                      box("Loader_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(loader, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, -0.3f, 1e-4f) << "under the glass, not left of the body's middle";
    EXPECT_NEAR(parts.seat.y, 1.05f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, -0.8f, 1e-4f) << "in the cab at the back, not the body's middle";

    khy::ModelData digger = loader; // tracked: the same rule (no turn: longer along Z)
    digger.meshes.resize(2);
    khy::VehicleTracks tracks;
    tracks.back = -1.8f; tracks.front = 1.8f; tracks.gauge = 1.6f; tracks.radius = 0.3f;
    ASSERT_TRUE(khy::splitTrackedModel(digger, tracks, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, -0.3f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, -0.8f, 1e-4f);
}

// G670 (BUILD dfa439c21 seat lines): Synty's construction vehicles name their windows "*_Glass" on the pack's atlas
// material, have "Joystick" parts instead of a seat, or (the excavators) only a turning "Top"; a roller has a steering
// wheel and tracks. Each puts the driver in the cab.
TEST(VehicleModel, JoysticksGlassPartsTopsAndATrackedWheelSeatTheDriverInTheCab) {
    khy::ModelData loader;
    loader.materials.resize(1);
    loader.materials[0].name = "PolygonConstruction_Texture_01_A";
    const std::vector<khy::ModelMesh> wheels = { box("Loader_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                                                 box("Loader_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }),
                                                 box("Loader_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                                                 box("Loader_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }) };
    // a glass PART (no glass material): under it
    loader.meshes = { box("Loader", { -0.9f, 0.4f, -2.0f }, { 0.9f, 2.5f, 2.0f }), box("Loader_Glass", { -0.7f, 1.6f, -1.2f }, { 0.1f, 2.4f, -0.4f }) };
    loader.meshes.insert(loader.meshes.end(), wheels.begin(), wheels.end());
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(loader, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, -0.3f, 1e-4f) << "under the glass part";
    EXPECT_NEAR(parts.seat.y, 1.05f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, -0.8f, 1e-4f);

    // joysticks beside the seat (and one up in a cage, left out): behind and under the low pair
    loader.meshes.push_back(box("Loader_Joystick_01", { -0.4f, 1.2f, 0.0f }, { -0.3f, 1.5f, 0.1f }));
    loader.meshes.push_back(box("Loader_Joystick_02", { 0.3f, 1.2f, 0.0f }, { 0.4f, 1.5f, 0.1f }));
    loader.meshes.push_back(box("Loader_Joystick_03", { 0.0f, 5.0f, 3.0f }, { 0.1f, 5.3f, 3.1f }));
    ASSERT_TRUE(khy::splitVehicleModel(loader, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, 0.0f, 1e-4f) << "between the joysticks, before the glass";
    EXPECT_NEAR(parts.seat.y, 1.0f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, -0.2f, 1e-4f) << "behind them; the cage's joystick is not counted";

    khy::VehicleTracks tracks;
    tracks.back = -1.8f; tracks.front = 1.8f; tracks.gauge = 1.6f; tracks.radius = 0.3f;
    // an excavator: only its turning top; the cab is its left (+X) front
    khy::ModelData digger;
    digger.materials = loader.materials;
    digger.meshes = { box("Digger", { -1.0f, 0.0f, -2.0f }, { 1.0f, 1.0f, 2.0f }), box("Digger_Top", { -1.2f, 1.0f, -1.5f }, { 1.2f, 2.5f, 2.5f }) };
    ASSERT_TRUE(khy::splitTrackedModel(digger, tracks, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, 0.6f, 1e-4f);
    EXPECT_NEAR(parts.seat.y, 1.45f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, 1.5f, 1e-4f);

    // a roller: tracks and a steering wheel; behind the wheel
    khy::ModelData roller;
    roller.materials = loader.materials;
    roller.meshes = { box("Roller", { -1.0f, 0.0f, -2.0f }, { 1.0f, 2.0f, 2.0f }), box("Roller_SteeringW", { 0.2f, 1.5f, 0.5f }, { 0.6f, 1.7f, 0.6f }) };
    ASSERT_TRUE(khy::splitTrackedModel(roller, tracks, parts, &why)) << why;
    EXPECT_NEAR(parts.seat.x, 0.4f, 1e-4f);
    EXPECT_NEAR(parts.seat.y, 1.15f, 1e-4f);
    EXPECT_NEAR(parts.seat.z, 0.15f, 1e-4f);
}

// G673: POLYGON_Construction's SK_Veh_Truck_01 has six wheels (fl fr, ml mr, rl rr): three axles, front first, left
// before right; the front axle steers, the middle and rear axles drive.
TEST(VehicleModel, AThreeAxleTrucksFrontSteersAndItsMiddleAndRearDrive) {
    khy::ModelData truck;
    truck.meshes = { box("Truck", { -1.1f, 0.5f, -4.0f }, { 1.1f, 3.0f, 3.0f }),
                     box("Truck_Wheel_rr", { -1.2f, 0.0f, -3.3f }, { -0.9f, 1.0f, -2.3f }),
                     box("Truck_Wheel_ml", { 0.9f, 0.0f, -1.9f }, { 1.2f, 1.0f, -0.9f }),
                     box("Truck_Wheel_fl", { 0.9f, 0.0f, 1.5f }, { 1.2f, 1.0f, 2.5f }),
                     box("Truck_Wheel_rl", { 0.9f, 0.0f, -3.3f }, { 1.2f, 1.0f, -2.3f }),
                     box("Truck_Wheel_fr", { -1.2f, 0.0f, 1.5f }, { -0.9f, 1.0f, 2.5f }),
                     box("Truck_Wheel_mr", { -1.2f, 0.0f, -1.9f }, { -0.9f, 1.0f, -0.9f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(truck, parts, &why)) << why;
    ASSERT_EQ(parts.wheels.size(), 6u);
    EXPECT_FALSE(parts.bike());
    EXPECT_FALSE(parts.oneAxle());
    const float zs[6] = { 2.0f, 2.0f, -1.4f, -1.4f, -2.8f, -2.8f };
    for (size_t i = 0; i < 6; ++i) {
        EXPECT_NEAR(parts.centres[i].z, zs[i], 1e-4f) << "wheel " << i;
        EXPECT_EQ(parts.centres[i].x > 0.0f, i % 2 == 0) << "wheel " << i << ": left (+X) before right";
    }
    const khy::VehicleDesc d = khy::describeVehicle(parts, khy::VehicleModelOptions{});
    ASSERT_EQ(d.wheels.size(), 6u);
    for (size_t i = 0; i < 6; ++i) EXPECT_EQ(d.wheels[i].maxSteerDegrees > 0.0f, i < 2) << "only the front axle steers, wheel " << i;
    ASSERT_EQ(d.drivenAxles.size(), 2u);
    EXPECT_EQ(d.drivenAxles[0], 1);
    EXPECT_EQ(d.drivenAxles[1], 2);
}

TEST(VehicleModel, ACarsDriverSitsOnTheLeftFrontCushion) {
    // Synty's cars: all seats in one part (cushions and backrests) and a "SteeringW" wheel.
    khy::ModelMesh seats = box("Car_Seats_01", { 0.15f, 0.3f, -0.1f }, { 0.65f, 0.5f, 0.5f }); // left cushion
    for (const khy::ModelMesh& part : { box("", { 0.15f, 0.3f, -0.3f }, { 0.65f, 1.2f, -0.1f }),   // left backrest
                                        box("", { -0.65f, 0.3f, -0.1f }, { -0.15f, 0.5f, 0.5f }), // right cushion
                                        box("", { 0.15f, 0.3f, -1.6f }, { 0.65f, 0.55f, -1.0f }) }) // behind: a rear seat
        seats.vertices.insert(seats.vertices.end(), part.vertices.begin(), part.vertices.end());
    khy::ModelData car;
    car.meshes = { box("Car", { -0.9f, 0.1f, -2.0f }, { 0.9f, 1.4f, 2.0f }), seats,
                   box("Car_SteeringW", { 0.2f, 0.75f, 0.55f }, { 0.6f, 0.95f, 0.65f }),
                   box("Car_Wheel_rr", { -1.0f, 0.0f, -1.6f }, { -0.75f, 0.7f, -0.9f }),
                   box("Car_Wheel_fl", { 0.75f, 0.0f, 0.9f }, { 1.0f, 0.7f, 1.6f }),
                   box("Car_Wheel_rl", { 0.75f, 0.0f, -1.6f }, { 1.0f, 0.7f, -0.9f }),
                   box("Car_Wheel_fr", { -1.0f, 0.0f, 0.9f }, { -0.75f, 0.7f, 1.6f }) };
    khy::VehicleModelParts parts;
    ASSERT_TRUE(khy::splitVehicleModel(car, parts));
    EXPECT_NEAR(parts.seat.x, 0.4f, 1e-4f) << "the left seat";
    EXPECT_NEAR(parts.seat.y, 0.5f, 1e-4f) << "the cushion's top, not the backrest's";
    EXPECT_GT(parts.seat.z, -0.1f);
    EXPECT_LT(parts.seat.z, 0.5f);
    EXPECT_TRUE(parts.hasHandle) << "SteeringW is the steering wheel";
    EXPECT_NEAR(parts.handle.y, 0.85f, 1e-4f);
}

TEST(VehicleModel, ABikesHandsGoToTheEndsOfItsHandlebars) {
    // A handlebar part: a clamp and stem low in the middle, grips high and wide.
    khy::ModelMesh bars = box("Bike_Handlebars", { -0.05f, 0.5f, 0.55f }, { 0.05f, 0.9f, 0.75f });
    for (const khy::ModelMesh& part : { box("", { 0.28f, 0.9f, 0.55f }, { 0.32f, 0.94f, 0.59f }),
                                        box("", { -0.32f, 0.9f, 0.55f }, { -0.28f, 0.94f, 0.59f }) })
        bars.vertices.insert(bars.vertices.end(), part.vertices.begin(), part.vertices.end());
    khy::ModelData bike;
    bike.meshes = { box("Bike", { -0.3f, 0.3f, -0.8f }, { 0.3f, 0.8f, 0.9f }), bars,
                    box("Bike_Wheel_Rear", { -0.1f, 0.0f, -1.0f }, { 0.1f, 0.66f, -0.34f }),
                    box("Bike_Wheel_Front", { -0.08f, 0.0f, 0.6f }, { 0.08f, 0.62f, 1.22f }) };
    khy::VehicleModelParts parts;
    ASSERT_TRUE(khy::splitVehicleModel(bike, parts));
    EXPECT_NEAR(parts.handle.y, 0.92f, 1e-4f);
    EXPECT_NEAR(parts.handle.z, 0.57f, 1e-4f);
    EXPECT_NEAR(parts.handleReach, 0.29f, 1e-4f);
}

TEST(VehicleModel, AModelWithoutWheelsSaysWhy) {
    khy::ModelData crate;
    crate.meshes = { box("Crate", { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }) };
    khy::VehicleModelParts parts;
    std::string why;
    EXPECT_FALSE(khy::splitVehicleModel(crate, parts, &why));
    EXPECT_NE(why.find("wheel"), std::string::npos);
}

// G445: a digger on tracks has no wheel parts: four undrawn wheels stand in at the tracks' ends, and its chassis box
// covers only the tracks' length (the arm reaching past them has none). Built along X (Synty's SK_Veh_Excavator_02),
// it is turned to face its +X end (the arm) forward.
TEST(VehicleModel, ADiggerOnTracksGetsFourUndrawnWheelsUnderItsTracks) {
    khy::ModelData digger;
    digger.meshes = { box("Excavator_Tracks", { -0.8f, 0.0f, -0.55f }, { 0.9f, 0.45f, 0.55f }),
                      box("Excavator_Cab", { -0.7f, 0.45f, -0.5f }, { 0.6f, 2.2f, 0.5f }),
                      box("Excavator_Seat", { -0.2f, 0.8f, 0.0f }, { 0.2f, 1.0f, 0.4f }),
                      box("Excavator_Arm", { 0.6f, 0.6f, -0.12f }, { 3.2f, 2.0f, 0.12f }) };
    khy::VehicleModelParts parts;
    std::string why;
    EXPECT_FALSE(khy::splitVehicleModel(digger, parts, &why)) << "no wheel parts: not a car";
    khy::VehicleTracks tracks;
    tracks.back = -0.8f; tracks.front = 0.9f; tracks.gauge = 0.9f; tracks.radius = 0.22f;
    ASSERT_TRUE(khy::splitTrackedModel(digger, tracks, parts, &why)) << why;
    EXPECT_TRUE(parts.tracked);
    EXPECT_FLOAT_EQ(parts.turned, 90.0f) << "built along X: its +X end (the arm) to +Z";
    EXPECT_NEAR(parts.body.boundsMax.z, 3.2f, 1e-4f) << "the arm now reaches forward";
    ASSERT_EQ(parts.wheels.size(), 4u);
    EXPECT_FALSE(parts.bike());
    EXPECT_FALSE(parts.oneAxle());
    for (const khy::ModelData& w : parts.wheels) EXPECT_TRUE(w.meshes.empty()) << "nothing drawn for a track's wheel";
    EXPECT_NEAR(parts.centres[0].x, 0.45f, 1e-4f); // front left
    EXPECT_NEAR(parts.centres[0].z, 0.9f - 0.22f, 1e-4f);
    EXPECT_NEAR(parts.centres[3].x, -0.45f, 1e-4f); // rear right
    EXPECT_NEAR(parts.centres[3].z, -0.8f + 0.22f, 1e-4f);
    EXPECT_NEAR(parts.centres[0].y, 0.22f, 1e-4f) << "on the ground under the tracks";
    EXPECT_NEAR(parts.boundsMax.z, 0.9f, 1e-4f) << "the chassis ends where the tracks do";
    const khy::VehicleDesc d = khy::describeVehicle(parts);
    EXPECT_LE(d.boxOffset.z + d.halfExtents.z, 0.9f + 1e-3f) << "no box round the arm";
    EXPECT_EQ(d.wheels.size(), 4u);
    EXPECT_FALSE(d.towed);
    khy::VehicleTracks tooShort;
    tooShort.back = 0.2f; tooShort.front = 0.3f;
    EXPECT_FALSE(khy::splitTrackedModel(digger, tooShort, parts, &why));
}

// G697 r3 (Windows trace on 23ff9c932): KD's roller (8000 kg, its drums 0.75 m tracks' ends) rocked at a step for 18 s and
// never reached the house: Jolt pushes a wheel's suspension along its contact's normal, and a drum's cylinder on a
// step's edge has that normal tilted back at it. A tracked machine's stand-in wheels feel the ground with rays
// (VehicleDesc::wheelRays): it steps onto a 20 cm step, driven as tests/roller.lua drives it (throttle 0.5 under 3 km/h).
// (A standalone Jolt model with the same chassis: cylinders were pushed back from a 15 cm step and higher, 17 to 41
// times in 30 s, and climbed 12 cm; rays climbed every step up to 45 cm.)
TEST(VehicleModel, ATrackedMachineStepsOntoAStepItsDrumsWouldBePushedBackFrom) {
    khy::ModelData roller;
    roller.meshes = { box("Roller", { -1.5f, 0.0f, -3.0f }, { 1.5f, 3.0f, 3.0f }) };
    khy::VehicleTracks tracks;
    tracks.back = -3.0f; tracks.front = 2.8f; tracks.gauge = 2.8f; tracks.radius = 0.75f; // KD certificates.json "Roller"
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitTrackedModel(roller, tracks, parts, &why)) << why;
    khy::VehicleModelOptions o;
    o.mass = 8000.0f; o.torque = 2500.0f; o.steer = 35.0f;
    khy::VehicleDesc d = khy::describeVehicle(parts, o);
    EXPECT_TRUE(d.wheelRays) << "a machine on tracks feels the ground with rays";
    khy::VehicleModelParts car;
    car.wheels.resize(4);
    car.centres = { { 0.8f, 0.35f, 1.4f }, { -0.8f, 0.35f, 1.4f }, { 0.8f, 0.35f, -1.4f }, { -0.8f, 0.35f, -1.4f } };
    car.radius = { 0.35f, 0.35f, 0.35f, 0.35f };
    car.width = { 0.25f, 0.25f, 0.25f, 0.25f };
    car.boundsMin = { -0.9f, 0.2f, -2.2f };
    car.boundsMax = { 0.9f, 1.5f, 2.2f };
    EXPECT_FALSE(khy::describeVehicle(car).wheelRays) << "a car's tyres stay cylinders";

    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(100.0f, 0.5f, 100.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    khy::RigidWorld::BodyDesc step = ground; // a 20 cm step across its way, from z = 6
    step.halfExtents = glm::vec3(10.0f, 0.1f, 10.0f);
    step.position = glm::vec3(0.0f, 0.1f, 16.0f);
    w.add(step);
    d.position = glm::vec3(0.0f, 0.05f, 0.0f);
    const auto v = w.addVehicle(d);
    ASSERT_NE(v, 0u);
    const auto body = w.vehicleBody(v);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f); // settle on the springs
    const float y0 = w.position(body).y;
    int pushedBack = 0;
    bool wasBack = false;
    for (int i = 0; i < 25 * 60; ++i) {
        const float kmh = w.velocity(body).z * 3.6f;
        khy::VehicleInput in;
        in.throttle = kmh < 3.0f ? 0.5f : 0.0f;
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
        const bool back = i > 60 && w.velocity(body).z < -0.05f;
        if (back && !wasBack) ++pushedBack;
        wasBack = back;
    }
    const glm::vec3 at = w.position(body);
    std::printf("[ G697 ] tracked machine at a 20 cm step: z %.2f y %.2f, pushed back %d times\n", double(at.z), double(at.y), pushedBack);
    EXPECT_GT(at.z + 2.05f, 8.0f) << "its front drums are over the step";
    EXPECT_GT(at.y, y0 + 0.12f) << "it stands on the step";
    EXPECT_LE(pushedBack, 1) << "never rocked back from the step's edge";
}

TEST(VehicleModel, AOneAxleTrailerIsNoBikeAndHitchesAtItsDrawbar) {
    khy::ModelData t;
    t.meshes = { box("Trailer", { -0.9f, 0.4f, -1.5f }, { 0.9f, 0.9f, 1.2f }),
                 box("Trailer_Drawbar", { -0.05f, 0.45f, 1.2f }, { 0.05f, 0.55f, 2.4f }),
                 box("Trailer_Wheel_l", { 0.8f, 0.0f, -0.6f }, { 1.0f, 0.6f, 0.0f }),
                 box("Trailer_Wheel_r", { -1.0f, 0.0f, -0.6f }, { -0.8f, 0.6f, 0.0f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(t, parts, &why)) << why;
    EXPECT_TRUE(parts.oneAxle());
    EXPECT_FALSE(parts.bike()) << "two wheels side by side are an axle, not a motorcycle";
    EXPECT_GT(parts.centres[0].x, 0.0f) << "left wheel first";
    EXPECT_NEAR(parts.drawbar.z, 2.4f, 1e-4f);
    EXPECT_NEAR(parts.drawbar.y, 0.5f, 0.06f) << "the drawbar's own height, not the body's";
    const khy::VehicleDesc d = khy::describeVehicle(parts);
    EXPECT_TRUE(d.towed);
    EXPECT_EQ(d.maxLeanDegrees, 0.0f);
    for (const khy::VehicleWheelDesc& w : d.wheels) EXPECT_EQ(w.maxSteerDegrees, 0.0f);
    const auto shapes = khy::vehicleRiderShapes(parts);
    const auto hitch = std::find_if(shapes.begin(), shapes.end(), [](const khy::interact::Shape& s) { return s.name == "hitch"; });
    ASSERT_NE(hitch, shapes.end());
    EXPECT_NEAR(hitch->position.z, 2.4f, 1e-4f) << "a trailer's hitch shape is at its drawbar";
}

TEST(VehicleModel, ATandemTrailerBuiltAlongXFacesItsDrawbarForward) {
    // Two axles close together (wheels wider apart than long), built along -X..+X with the drawbar at +X: the body's
    // length decides it is sideways, and the wheels at its back decide the front.
    khy::ModelData t;
    t.meshes = { box("Trailer", { -3.0f, 0.5f, -1.0f }, { 1.0f, 0.8f, 1.0f }),
                 box("Trailer_Drawbar", { 1.0f, 0.5f, -0.05f }, { 2.5f, 0.6f, 0.05f }),
                 box("Trailer_Wheel_fl", { -2.0f, 0.0f, 1.0f }, { -1.4f, 0.6f, 1.2f }),
                 box("Trailer_Wheel_fr", { -2.0f, 0.0f, -1.2f }, { -1.4f, 0.6f, -1.0f }),
                 box("Trailer_Wheel_rl", { -2.7f, 0.0f, 1.0f }, { -2.1f, 0.6f, 1.2f }),
                 box("Trailer_Wheel_rr", { -2.7f, 0.0f, -1.2f }, { -2.1f, 0.6f, -1.0f }) };
    khy::VehicleModelParts parts;
    std::string why;
    ASSERT_TRUE(khy::splitVehicleModel(t, parts, &why)) << why;
    EXPECT_EQ(parts.turned, 90.0f) << "+X (the drawbar's end) turned to +Z";
    EXPECT_NEAR(parts.drawbar.z, 2.5f, 1e-3f);
    khy::VehicleModelOptions o;
    o.trailer = true;
    o.bed = 3.0f;
    const khy::VehicleDesc d = khy::describeVehicle(parts, o);
    EXPECT_TRUE(d.towed);
    EXPECT_FALSE(d.boxes.empty()) << "an open bed with a drawbar";
    // Its weight sits a little ahead of its wheels (nose weight): unhitched it leans on its drawbar, not its tail.
    float vol = 0.0f, midZ = 0.0f, wheelZ = 0.0f;
    for (const khy::VehicleDesc::Box& b : d.boxes) {
        const float v = b.halfExtents.x * b.halfExtents.y * b.halfExtents.z;
        vol += v;
        midZ += v * b.center.z;
    }
    for (const glm::vec3& c : parts.centres) wheelZ += c.z / float(parts.centres.size());
    const float comZ = midZ / vol + d.centerOfMassOffset.z;
    EXPECT_GT(comZ, wheelZ + 0.05f);
    EXPECT_LT(comZ, parts.drawbar.z);
}

TEST(VehicleModel, AHitchedTrailerFollowsTheCarRoundATurn) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(300.0f, 0.5f, 300.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    khy::VehicleModelParts car;
    car.wheels.resize(4);
    car.centres = { { 0.8f, 0.35f, 1.4f }, { -0.8f, 0.35f, 1.4f }, { 0.8f, 0.35f, -1.4f }, { -0.8f, 0.35f, -1.4f } };
    car.radius = { 0.35f, 0.35f, 0.35f, 0.35f };
    car.width = { 0.25f, 0.25f, 0.25f, 0.25f };
    car.boundsMin = { -0.9f, 0.2f, -2.2f };
    car.boundsMax = { 0.9f, 1.5f, 2.2f };
    khy::VehicleDesc cd = khy::describeVehicle(car);
    cd.position = glm::vec3(0.0f, 0.3f, 0.0f);
    khy::VehicleModelParts tr;
    tr.wheels.resize(2);
    tr.centres = { { 0.8f, 0.3f, -0.3f }, { -0.8f, 0.3f, -0.3f } };
    tr.radius = { 0.3f, 0.3f };
    tr.width = { 0.2f, 0.2f };
    tr.boundsMin = { -0.9f, 0.2f, -1.5f };
    tr.boundsMax = { 0.9f, 0.9f, 1.8f };
    tr.drawbar = { 0.0f, 0.5f, 1.8f };
    const khy::VehicleDesc td0 = khy::describeVehicle(tr);
    ASSERT_TRUE(td0.towed);
    const glm::vec3 ball(0.0f, 0.5f, -2.3f); // the car's tow ball, in its space (= world here)
    khy::VehicleDesc td = td0;
    td.position = ball - tr.drawbar + glm::vec3(0.0f, 0.3f, 0.0f);
    const auto c = w.addVehicle(cd), t = w.addVehicle(td);
    const auto cb = w.vehicleBody(c), tb = w.vehicleBody(t);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f); // settle on the springs
    khy::RigidWorld::JointDesc j;
    j.type = khy::RigidWorld::JointType::Ball;
    j.a = cb;
    j.b = tb;
    j.anchor = glm::vec3(w.transform(cb) * glm::vec4(ball, 1.0f));
    j.collide = false;
    ASSERT_NE(w.addJoint(j), 0u);
    const glm::vec3 eyeLocal = glm::vec3(glm::inverse(w.transform(tb)) * glm::vec4(j.anchor, 1.0f));
    khy::VehicleInput in;
    in.throttle = 0.5f;
    w.setVehicleInput(c, in);
    float worst = 0.0f;
    for (int i = 0; i < 240; ++i) {
        w.step(1.0f / 60.0f);
        const glm::vec3 a = glm::vec3(w.transform(cb) * glm::vec4(ball, 1.0f)), b = glm::vec3(w.transform(tb) * glm::vec4(eyeLocal, 1.0f));
        worst = std::max(worst, glm::length(a - b));
    }
    EXPECT_GT(w.position(cb).z, 8.0f) << "the car pulls it";
    EXPECT_GT(w.position(tb).z, 5.0f) << "the trailer comes along";
    in.throttle = 0.35f;
    in.steer = -0.6f;
    w.setVehicleInput(c, in);
    for (int i = 0; i < 240; ++i) {
        w.step(1.0f / 60.0f);
        const glm::vec3 a = glm::vec3(w.transform(cb) * glm::vec4(ball, 1.0f)), b = glm::vec3(w.transform(tb) * glm::vec4(eyeLocal, 1.0f));
        worst = std::max(worst, glm::length(a - b));
    }
    const glm::vec3 cf = w.rotation(cb) * glm::vec3(0, 0, 1), tf = w.rotation(tb) * glm::vec3(0, 0, 1);
    EXPECT_GT((w.rotation(tb) * glm::vec3(0, 1, 0)).y, 0.9f) << "it stays on its wheels";
    EXPECT_GT(std::abs(std::atan2(cf.x, cf.z) - std::atan2(0.0f, 1.0f)), 0.3f) << "the car turned";
    EXPECT_GT(std::abs(std::atan2(tf.x, tf.z)), 0.2f) << "the trailer turned after it";
    EXPECT_LT(worst, 0.1f) << "the hitch held";
}

// Code review R15: a car deleted in the editor is out of the world but kept for the undo. Its engine and wheels went on
// without a body and the program stopped at the next step. Back, it drives as before.
TEST(VehicleModel, ACarTakenOutOfTheWorldWaitsAndDrivesAgainWhenItIsBack) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(300.0f, 0.5f, 300.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    khy::VehicleModelParts parts;
    parts.wheels.resize(4);
    parts.centres = { { 0.8f, 0.35f, 1.4f }, { -0.8f, 0.35f, 1.4f }, { 0.8f, 0.35f, -1.4f }, { -0.8f, 0.35f, -1.4f } };
    parts.radius = { 0.35f, 0.35f, 0.35f, 0.35f };
    parts.width = { 0.25f, 0.25f, 0.25f, 0.25f };
    parts.boundsMin = { -0.9f, 0.2f, -2.2f };
    parts.boundsMax = { 0.9f, 1.5f, 2.2f };
    khy::VehicleDesc d = khy::describeVehicle(parts);
    d.position = glm::vec3(0.0f, 0.3f, 0.0f);
    const auto id = w.addVehicle(d);
    const auto body = w.vehicleBody(id);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    const glm::vec3 stood = w.position(body);
    ASSERT_TRUE(w.setInWorld(body, false));
    khy::VehicleInput in;
    in.throttle = 1.0f;
    w.setVehicleInput(id, in); // a script that goes on driving it
    w.setVehicleParked(id, true);
    w.setVehicleParked(id, false);
    EXPECT_FALSE(w.uprightVehicle(id, 0.5f));
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(glm::length(w.position(body) - stood), 1e-3f) << "out, it stays as it was";
    ASSERT_TRUE(w.setInWorld(body, true));
    w.setVehicleInput(id, in);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(w.position(body).z, stood.z + 2.0f) << "back, it drives";
    ASSERT_TRUE(w.setInWorld(body, false));
    w.removeVehicle(id); // deleted for good while it is out
    for (int i = 0; i < 10; ++i) w.step(1.0f / 60.0f);
    EXPECT_EQ(w.vehicleCount(), 0u);
}

TEST(Motorcycle, StandsAtRestDrivesAndStaysUpWhileTurning) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    khy::VehicleDesc d;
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
        khy::VehicleWheelDesc wheel;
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
    khy::VehicleInput in;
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

// G541: an arcade bike sets its lean from the turn, so it rides a circle smooth (no wobble), never falls on its own,
// a hard knock tips it over and stays so, and uprightVehicle stands it back on its wheels.
static khy::VehicleDesc arcadeBike(bool arcade) {
    khy::VehicleDesc d;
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
    d.arcade = arcade;
    for (int i = 0; i < 2; ++i) {
        khy::VehicleWheelDesc wheel;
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
    return d;
}

struct BikeRide {
    float rollRateRms = 0.0f, leanMean = 0.0f, lowestUp = 1.0f;
    bool fellOnItsOwn = false;
};

static BikeRide rideACircle(khy::RigidWorld& w, khy::RigidWorld::VehicleId bike) {
    const auto body = w.vehicleBody(bike);
    khy::VehicleInput in;
    in.throttle = 0.6f;
    w.setVehicleInput(bike, in);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    in.throttle = 0.3f;
    in.steer = 0.5f;
    w.setVehicleInput(bike, in);
    BikeRide r;
    float sumSq = 0.0f, sumLean = 0.0f;
    int n = 0;
    for (int i = 0; i < 360; ++i) {
        w.step(1.0f / 60.0f);
        khy::VehicleState s;
        w.vehicleState(bike, s);
        r.lowestUp = std::min(r.lowestUp, (w.rotation(body) * glm::vec3(0.0f, 1.0f, 0.0f)).y);
        r.fellOnItsOwn = r.fellOnItsOwn || s.fallen;
        if (i < 120) continue; // settled into the turn
        const glm::vec3 fwd = w.rotation(body) * glm::vec3(0.0f, 0.0f, 1.0f);
        const float roll = glm::dot(w.angularVelocity(body), fwd);
        sumSq += roll * roll;
        sumLean += s.leanDegrees;
        ++n;
    }
    r.rollRateRms = std::sqrt(sumSq / float(n));
    r.leanMean = sumLean / float(n);
    return r;
}

TEST(Motorcycle, AnArcadeBikeRidesACircleWithoutWobbleAndOnlyAKnockTipsIt) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    auto ground = [] {
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        return g;
    };
    khy::RigidWorld sim(settings);
    if (!sim.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    sim.add(ground());
    const BikeRide balanced = rideACircle(sim, sim.addVehicle(arcadeBike(false)));

    khy::RigidWorld w(settings);
    w.add(ground());
    const auto bike = w.addVehicle(arcadeBike(true));
    ASSERT_NE(bike, 0u);
    const auto body = w.vehicleBody(bike);
    const BikeRide arcade = rideACircle(w, bike);
    std::printf("bike circle: roll rate rms %.3f rad/s arcade vs %.3f balanced, lean %.1f vs %.1f deg, lowest up %.2f vs %.2f\n",
                double(arcade.rollRateRms), double(balanced.rollRateRms), double(arcade.leanMean), double(balanced.leanMean), double(arcade.lowestUp), double(balanced.lowestUp));
    EXPECT_FALSE(arcade.fellOnItsOwn) << "an arcade bike never falls on its own";
    EXPECT_GT(arcade.lowestUp, 0.6f);
    EXPECT_GT(arcade.leanMean, 3.0f) << "steering right leans it to its right";
    EXPECT_LT(arcade.rollRateRms, 0.15f) << "no wobble";
    EXPECT_LE(arcade.rollRateRms, balanced.rollRateRms + 0.02f) << "no more wobble than the balanced bike";

    // Riding straight, a hard side knock tips it and it stays down; upright stands it back.
    khy::VehicleInput straight;
    straight.throttle = 0.3f;
    w.setVehicleInput(bike, straight);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    khy::VehicleState s;
    w.vehicleState(bike, s);
    EXPECT_FALSE(s.fallen);
    const glm::vec3 right = w.rotation(body) * glm::vec3(-1.0f, 0.0f, 0.0f);
    w.addImpulse(body, right * 240.0f * 6.0f, w.position(body) + glm::vec3(0.0f, 0.9f, 0.0f));
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    w.vehicleState(bike, s);
    EXPECT_TRUE(s.fallen) << "a hard knock tips it over";
    EXPECT_LT((w.rotation(body) * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.6f) << "it lies on its side";
    w.setVehicleInput(bike, khy::VehicleInput{});
    EXPECT_TRUE(w.uprightVehicle(bike, 0.5f));
    for (int i = 0; i < 90; ++i) w.step(1.0f / 60.0f);
    w.vehicleState(bike, s);
    EXPECT_FALSE(s.fallen) << "upright clears fallen";
    EXPECT_GT((w.rotation(body) * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.95f) << "it stands on its wheels again";
    EXPECT_FALSE(w.uprightVehicle(khy::RigidWorld::VehicleId(9999))) << "no such vehicle";
}

// The Synty motorbike's own numbers (vehicle.spawn on soucouyant 2026-11-28), dropped from 0.4 m: it lands, stands
// and drives without throwing itself over.
TEST(Motorcycle, AModelsBikeLandsStandsAndDrives) {
    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(200.0f, 0.5f, 200.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    khy::VehicleModelParts parts;
    parts.wheels.resize(2);
    parts.centres = { { 0.0f, 0.31f, 0.90f }, { 0.0f, 0.33f, -0.63f } };
    parts.radius = { 0.31f, 0.33f };
    parts.width = { 0.16f, 0.26f };
    parts.boundsMin = { -0.33f, 0.18f, -0.74f };
    parts.boundsMax = { 0.33f, 0.99f, 1.10f };
    khy::VehicleDesc d = khy::describeVehicle(parts);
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
    khy::VehicleInput in;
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
    khy::ModelData person;
    auto bone = [&person](const char* name, int parent, const glm::vec3& at) {
        khy::ModelBone b;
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
    khy::RiderRig rig(person);
    khy::VehicleRiderPoints points;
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
    khy::VehicleModelParts parts;
    parts.wheels.resize(2);
    parts.centres = { { 0.0f, 0.31f, 0.9f }, { 0.0f, 0.33f, -0.63f } };
    parts.boundsMin = { -0.33f, 0.18f, -0.74f };
    parts.boundsMax = { 0.33f, 0.99f, 1.1f };
    parts.seat = { 0.0f, 0.83f, -0.1f };
    parts.hasHandle = true;
    parts.handle = { 0.0f, 0.95f, 0.45f };
    parts.handleReach = 0.28f;
    const auto guesses = khy::vehicleRiderShapes(parts);
    khy::interact::Entry own;
    khy::interact::Shape hand;
    hand.name = "hand_l";
    hand.position = { 0.4f, 1.0f, 0.5f };
    own.shapes.push_back(hand);
    const glm::mat4 vehicle = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));
    const khy::VehicleRiderPoints p = khy::riderPoints(vehicle, &own, guesses);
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
    khy::ModelData person;
    auto bone = [&person](const char* name, int parent, const glm::vec3& at) {
        khy::ModelBone b;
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
    khy::RiderRig rig(person);

    khy::interact::Entry own;
    khy::interact::Shape grip;
    grip.name = "hand_l";
    grip.position = { 0.2f, 0.3f, 0.35f };
    own.shapes.push_back(grip);
    const glm::mat4 vehicle(1.0f);
    const glm::vec3 seat(0.0f, -0.14f, 0.0f);
    const auto plain = rig.bones(khy::riderPoints(vehicle, &own, {}, seat));
    auto at = [](const std::vector<glm::mat4>& pose, int b) { return glm::vec3(pose[size_t(b)][3]); };
    auto turned = [&own, &rig, &vehicle, &seat](const char* boneName, const glm::vec3& degrees) {
        khy::interact::Entry e = own;
        khy::interact::Shape t;
        t.name = std::string(khy::interact::kBoneRotationPrefix) + boneName;
        t.kind = khy::interact::ShapeKind::Use;
        t.bone = boneName;
        t.rotationDegrees = degrees;
        e.shapes.push_back(t);
        const khy::VehicleRiderPoints p = khy::riderPoints(vehicle, &e, {}, seat);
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

namespace {
// A closed box [lo, hi] as a static mesh: a cab.
khy::ModelData boxShell(const glm::vec3& lo, const glm::vec3& hi) {
    khy::ModelData m;
    khy::ModelMesh mesh;
    for (int i = 0; i < 8; ++i) {
        khy::ModelVertex v;
        v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
        mesh.vertices.push_back(v);
    }
    mesh.indices = { 0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3 };
    m.meshes.push_back(mesh);
    return m;
}
// A stick sitter: hips at the origin, a back, a head, thighs forward and shins down to the feet, with a skinned box
// round the left foot (so the skin is checked too).
khy::ModelData sitter(float shin) {
    khy::ModelData p;
    auto bone = [&p](const char* name, int parent, const glm::vec3& at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        p.bones.push_back(b);
        return int(p.bones.size()) - 1;
    };
    const int pelvis = bone("pelvis", -1, glm::vec3(0.0f));
    const int spine = bone("spine_01", pelvis, { 0.0f, 0.5f, 0.0f });
    bone("head", spine, { 0.0f, 0.3f, 0.0f });
    for (const float side : { 1.0f, -1.0f }) {
        const int thigh = bone(side > 0 ? "thigh_l" : "thigh_r", pelvis, { 0.1f * side, 0.0f, 0.45f });
        bone(side > 0 ? "foot_l" : "foot_r", thigh, { 0.0f, -shin, 0.05f });
    }
    // world (= model space here) of each bone, and the inverse bind of the rest pose
    std::vector<glm::mat4> world(p.bones.size());
    for (size_t b = 0; b < p.bones.size(); ++b) {
        world[b] = p.bones[b].parent < 0 ? p.bones[b].localRest : world[size_t(p.bones[b].parent)] * p.bones[b].localRest;
        p.bones[b].inverseBind = glm::inverse(world[b]);
    }
    khy::ModelMesh skin;
    skin.skinned = true;
    const glm::vec3 foot(world[4][3]); // foot_l
    for (int i = 0; i < 8; ++i) {
        khy::ModelVertex v;
        v.position = foot + glm::vec3(i & 1 ? 0.05f : -0.05f, i & 2 ? 0.03f : -0.06f, i & 4 ? 0.12f : -0.05f);
        v.joints = glm::uvec4(4u, 0u, 0u, 0u);
        v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
        skin.vertices.push_back(v);
    }
    p.meshes.push_back(skin);
    return p;
}
std::vector<glm::mat4> restWorld(const khy::ModelData& p) {
    std::vector<glm::mat4> w(p.bones.size());
    for (size_t b = 0; b < p.bones.size(); ++b) w[b] = p.bones[b].parent < 0 ? p.bones[b].localRest : w[size_t(p.bones[b].parent)] * p.bones[b].localRest;
    return w;
}
} // namespace

// G669: a rider whose shins are longer than the seat is high puts the feet through the floor, by the difference; one
// that fits reports nothing. The cab: floor at y = -0.45, roof at 0.95, the hips (origin) 0.45 over the floor.
TEST(RiderFit, FeetThroughTheFloorAreFoundAndHowDeep) {
    const khy::ModelData cab = boxShell({ -0.8f, -0.45f, -0.6f }, { 0.8f, 0.95f, 1.2f });
    const glm::mat4 world = glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 0.0f, -2.0f)); // anywhere: both move along
    const khy::ModelData fits = sitter(0.35f);
    const khy::RiderFit ok = khy::checkRiderFit(cab, world, fits, world, restWorld(fits), 0.02f, 1);
    EXPECT_TRUE(ok.fits()) << ok.parts.size() << " parts out, worst " << ok.worst;
    EXPECT_EQ(ok.pointsChecked, 6 + 8);
    const khy::ModelData sinks = sitter(0.6f); // feet 0.15 m under the floor
    const khy::RiderFit out = khy::checkRiderFit(cab, world, sinks, world, restWorld(sinks), 0.02f, 1);
    ASSERT_FALSE(out.fits());
    EXPECT_EQ(out.parts[0].part, "feet");
    EXPECT_GT(out.parts[0].depth, 0.2f) << "the skin's sole, 6 cm under the ankle, tested from the knee";
    EXPECT_LT(out.parts[0].depth, 0.24f);
    EXPECT_EQ(out.parts[0].bone, "foot_l");
    EXPECT_EQ(out.parts.size(), 1u);
    EXPECT_GE(out.parts[0].pointsOut, 2 + 4); // both ankles, the four corners under the sole
    EXPECT_LT(out.parts[0].at.y, -0.6f);
    // A head through a roof 0.7 m over the hips.
    const khy::ModelData low = boxShell({ -0.8f, -0.45f, -0.6f }, { 0.8f, 0.7f, 1.2f });
    const khy::RiderFit roof = khy::checkRiderFit(low, world, fits, world, restWorld(fits), 0.02f, 1);
    ASSERT_FALSE(roof.fits());
    EXPECT_EQ(roof.parts[0].part, "head");
    EXPECT_NEAR(roof.worst, 0.1f, 0.01f);
    // Nothing to test against, or a pose that isn't the body's: nothing found.
    EXPECT_TRUE(khy::checkRiderFit(khy::ModelData{}, world, fits, world, restWorld(fits)).fits());
    EXPECT_EQ(khy::checkRiderFit(cab, world, fits, world, {}).pointsChecked, 0);
}

// G670: feet past the cab's floor but inside a solid slab under it (a Synty hull is solid under the windows) are hidden,
// not out; under the slab they show and count again. KHY_RIDER_FIT_HIDDEN=1 is the old measure (not tested here).
TEST(RiderFit, PointsInsideTheSolidAreHiddenNotOut) {
    khy::ModelData cab = boxShell({ -0.8f, -0.45f, -0.6f }, { 0.8f, 0.95f, 1.2f });
    cab.meshes.push_back(boxShell({ -0.8f, -1.2f, -0.6f }, { 0.8f, -0.47f, 1.2f }).meshes[0]); // the solid under the floor
    const glm::mat4 world(1.0f);
    const khy::ModelData sinks = sitter(0.6f); // feet 0.15 m under the floor, inside the slab
    const khy::RiderFit in = khy::checkRiderFit(cab, world, sinks, world, restWorld(sinks), 0.02f, 1);
    EXPECT_TRUE(in.fits()) << in.parts.size() << " parts out, worst " << in.worst;
    EXPECT_GE(in.pointsHidden, 2 + 4);
    const khy::ModelData through = sitter(1.3f); // feet 0.85 m under the floor, under the slab (its bottom at -1.2)
    const khy::RiderFit out = khy::checkRiderFit(cab, world, through, world, restWorld(through), 0.02f, 1);
    ASSERT_FALSE(out.fits());
    EXPECT_EQ(out.parts[0].part, "feet");
}

TEST(RiderFit, BonesAreSortedIntoPartsByName) {
    EXPECT_EQ(khy::riderFitPartOf("Head"), "head");
    EXPECT_EQ(khy::riderFitPartOf("neck_01"), "head");
    EXPECT_EQ(khy::riderFitPartOf("index_01_l"), "hands");
    EXPECT_EQ(khy::riderFitPartOf("lowerarm_r"), "arms");
    EXPECT_EQ(khy::riderFitPartOf("ball_l"), "feet");
    EXPECT_EQ(khy::riderFitPartOf("calf_r"), "legs");
    EXPECT_EQ(khy::riderFitPartOf("spine_03"), "body");
}

// G670: a vehicle's glass is every material whose name says glass or window, in any case.
TEST(VehicleModel, ItsGlassIsTheMaterialsNamedGlassOrWindow) {
    std::vector<khy::ModelMaterial> m(5);
    m[0].name = "PolygonConstruction_Texture_01_A";
    m[1].name = "Window"; // a model_cuts.json cut
    m[2].name = "PolygonCity_Glass_01";
    m[3].name = "Paint";
    m[4].name = "WINDOWS_tinted";
    EXPECT_EQ(khy::vehicleGlassMaterials(m), (std::vector<int>{ 1, 2, 4 }));
    EXPECT_TRUE(khy::vehicleGlassMaterials({}).empty());
    EXPECT_GT(khy::kVehicleGlassAlpha, 0.0f);
    EXPECT_LT(khy::kVehicleGlassAlpha, 1.0f);
}

// A tipper's tray (vehicle.spawn tray, G305): the bed's floor and walls turn up about the bed's back edge, the tailgate
// left out, and 960 kg of loose blocks in the bed slide out behind it (KD's tipper test: at least 80% in the bin).
TEST(VehicleModel, ATippersTrayTurnsUpAndItsLoadSlidesOutBehind) {
    khy::VehicleModelParts truck;
    truck.wheels.resize(4);
    truck.centres = { { 1.0f, 0.5f, 2.2f }, { -1.0f, 0.5f, 2.2f }, { 1.0f, 0.5f, -1.6f }, { -1.0f, 0.5f, -1.6f } };
    truck.radius = { 0.5f, 0.5f, 0.5f, 0.5f };
    truck.width = { 0.3f, 0.3f, 0.3f, 0.3f };
    truck.boundsMin = { -1.2f, 0.3f, -3.0f };
    truck.boundsMax = { 1.2f, 2.6f, 3.4f };
    khy::VehicleModelOptions o;
    o.bed = 3.6f;
    o.bedFloor = 1.2f;
    o.bedWall = 0.6f;
    o.mass = 8000.0f;
    khy::VehicleDesc d = khy::describeVehicle(truck, o);
    const size_t made = d.boxes.size();
    khy::VehicleTray tray;
    ASSERT_TRUE(khy::makeVehicleTray(d, tray));
    ASSERT_EQ(d.boxes.size(), made + 1) << "the bed's block split into the part under it and a turning floor";
    ASSERT_GE(tray.boxes.size(), 4u) << "floor, two sides, tailgate";
    ASSERT_GE(tray.gate, 0);
    const khy::VehicleDesc::Box& floor = d.boxes[static_cast<size_t>(tray.boxes.front())];
    EXPECT_NEAR(floor.center.y + floor.halfExtents.y, 1.2f, 1e-3f) << "the floor's top where the bed's was";
    EXPECT_NEAR(tray.hinge.z, floor.center.z - floor.halfExtents.z, 1e-4f) << "the hinge on its back edge";
    // Turned 50 degrees: the floor's front edge goes up, its back edge stays on the hinge; the tailgate is left out.
    const std::vector<khy::VehicleDesc::Box> up = khy::tiltedVehicleBoxes(d.boxes, tray, 50.0f);
    EXPECT_EQ(up.size(), d.boxes.size() - 1);
    const glm::vec3 front = glm::vec3(khy::vehicleTrayTurn(tray, 50.0f) * glm::vec4(0.0f, tray.hinge.y, tray.hinge.z + 2.0f, 1.0f));
    EXPECT_NEAR(front.y - tray.hinge.y, 2.0f * std::sin(glm::radians(50.0f)), 1e-3f);
    EXPECT_EQ(khy::tiltedVehicleBoxes(d.boxes, tray, 0.0f).size(), d.boxes.size()) << "down: the tailgate is there";

    khy::RigidWorld::Settings settings;
    settings.threads = 0;
    khy::RigidWorld w(settings);
    if (!w.supports(khy::RigidWorld::Feature::Vehicles)) GTEST_SKIP() << "no vehicles in this physics engine";
    khy::RigidWorld::BodyDesc ground;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(100.0f, 0.5f, 100.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(ground);
    d.position = glm::vec3(0.0f, 0.1f, 0.0f);
    const auto v = w.addVehicle(d);
    khy::VehicleInput hold;
    hold.handBrake = 1.0f;
    w.setVehicleInput(v, hold);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    // 24 blocks of 40 kg in the bed, 0.3 m, in two layers
    const glm::mat4 at = w.transform(w.vehicleBody(v));
    std::vector<khy::RigidWorld::BodyId> load;
    for (int k = 0; k < 24; ++k) {
        khy::RigidWorld::BodyDesc b;
        b.halfExtents = glm::vec3(0.15f);
        b.mass = 40.0f;
        const glm::vec3 local(-0.6f + 0.4f * float(k % 4), 1.4f + 0.35f * float(k / 12), tray.hinge.z + 0.6f + 0.45f * float((k / 4) % 3));
        b.position = glm::vec3(at * glm::vec4(local, 1.0f));
        load.push_back(w.add(b));
    }
    for (int i = 0; i < 90; ++i) w.step(1.0f / 60.0f); // settle in the bed
    const float hingeZ = glm::vec3(w.transform(w.vehicleBody(v)) * glm::vec4(tray.hinge, 1.0f)).z;
    auto behind = [&] {
        int n = 0;
        for (auto b : load) n += w.position(b).z < hingeZ ? 1 : 0;
        return n;
    };
    EXPECT_EQ(behind(), 0) << "loaded: everything in the bed";
    float angle = 0.0f;
    for (int i = 0; i < 60 * 9; ++i) { // up at 8 degrees a second to 50, then 2.75 s more
        angle = std::min(50.0f, angle + 8.0f / 60.0f);
        w.setVehicleBoxes(v, khy::tiltedVehicleBoxes(d.boxes, tray, angle));
        w.step(1.0f / 60.0f);
    }
    const int out = behind();
    std::printf("[ tipper ] tray at %.0f degrees: %d of %zu blocks (%d kg of 960) out behind\n", double(angle), out, load.size(), out * 40);
    EXPECT_GE(out * 40, 768) << "at least 80% of 960 kg slid out";
    EXPECT_GT((w.rotation(w.vehicleBody(v)) * glm::vec3(0, 1, 0)).y, 0.95f) << "the truck stays on its wheels";
}
