// khy::Tyre (heat, wear, air, load) and the tyres of a RigidWorld vehicle
// (the ground's grip, flats, rolling resistance). docs/VEHICLES.md "Tyres".

#include "khy/RigidWorld.h"
#include "khy/Tyre.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace khy;

namespace {

// `seconds` of the same step.
void run(Tyre& t, Tyre::Step s, float seconds) {
    s.dt = 1.0f / 60.0f;
    for (int i = 0; i < int(seconds * 60.0f); ++i) t.update(s);
}

// A car cruising: 3.2 kN on the tyre, 30 m/s, hardly sliding.
Tyre::Step cruise() {
    Tyre::Step s;
    s.load = 3200.0f;
    s.speed = 30.0f;
    s.lateralForce = 1500.0f;
    s.lateralSlipSpeed = 0.3f;
    return s;
}

// A burnout: the tyre spinning 25 m/s over the road, the car still.
Tyre::Step burnout() {
    Tyre::Step s;
    s.load = 4000.0f;
    s.speed = 0.0f;
    s.longitudinalForce = 4800.0f;
    s.longitudinalSlipSpeed = 25.0f;
    return s;
}

} // namespace

TEST(Tyre, ColdTyresGripLessThanWarmOnes) {
    Tyre t;
    const float cold = t.grip();
    t.setTemperature(85.0f, 70.0f);
    const float warm = t.grip();
    EXPECT_LT(cold, warm);
    EXPECT_GT(cold, 0.8f); // still drivable cold
    t.setTemperature(190.0f, 120.0f);
    EXPECT_LT(t.grip(), warm); // cooked
}

TEST(Tyre, CruisingWarmsSlowlySlidingHeatsFast) {
    Tyre a, b;
    run(a, cruise(), 10.0f);
    run(b, burnout(), 10.0f);
    EXPECT_GT(a.coreTemp(), 20.0f);
    EXPECT_LT(a.surfaceTemp(), 40.0f);
    // Ten seconds of burnout: smoking hot (real ones pass 150 C).
    EXPECT_GT(b.surfaceTemp(), 150.0f);
    EXPECT_GT(b.surfaceTemp(), b.coreTemp());
    EXPECT_GT(b.slidePower(), 50000.0f);
}

TEST(Tyre, ItCoolsWhenItStopsSliding) {
    Tyre t;
    run(t, burnout(), 6.0f);
    const float hot = t.surfaceTemp();
    run(t, cruise(), 20.0f);
    EXPECT_LT(t.surfaceTemp(), hot - 50.0f);
}

TEST(Tyre, PressureRisesWithHeat) {
    Tyre t;
    EXPECT_NEAR(t.pressure(), 2.2f, 1e-3f);
    t.setTemperature(80.0f, 80.0f);
    // The gas law: 2.2 x 353 / 293.
    EXPECT_NEAR(t.pressure(), 2.2f * 353.15f / 293.15f, 1e-2f);
}

TEST(Tyre, TwiceTheLoadIsLessThanTwiceTheGrip) {
    Tyre t;
    EXPECT_NEAR(t.loadFactor(3000.0f, 3000.0f), 1.0f, 1e-4f);
    EXPECT_NEAR(t.loadFactor(6000.0f, 3000.0f), 0.85f, 1e-3f);
    EXPECT_GT(t.loadFactor(1500.0f, 3000.0f), 1.0f); // a light tyre grips a little more per newton
}

TEST(Tyre, APunctureGoesFlatThenShredsToTheRim) {
    Tyre t;
    t.puncture(0.5f);
    run(t, cruise(), 2.0f);
    EXPECT_EQ(t.condition(), TyreCondition::Flat);
    EXPECT_EQ(t.pressure(), 0.0f);
    EXPECT_LT(t.radiusScale(), 0.9f);
    EXPECT_GT(t.dragScale(), 3.0f);
    // 1.5 km flat and it's off the rim.
    run(t, cruise(), 60.0f);
    EXPECT_EQ(t.condition(), TyreCondition::Rim);
    EXPECT_NEAR(t.radiusScale(), t.desc().rimRatio, 1e-4f);
    EXPECT_LT(t.grip(), 0.5f);
}

TEST(Tyre, ALongBurnoutBlowsIt) {
    Tyre t;
    run(t, burnout(), 90.0f);
    EXPECT_NE(t.condition(), TyreCondition::Inflated);
}

TEST(Tyre, ANewSetIsColdFullAndUnworn) {
    Tyre t;
    run(t, burnout(), 20.0f);
    t.setCondition(TyreCondition::Rim);
    t.replace();
    EXPECT_EQ(t.condition(), TyreCondition::Inflated);
    EXPECT_EQ(t.wear(), 0.0f);
    EXPECT_NEAR(t.surfaceTemp(), 20.0f, 1e-4f);
    EXPECT_NEAR(t.pressure(), 2.2f, 1e-3f);
}

// ---- on a vehicle

namespace {

constexpr uint32_t kTarmac = 1, kGravel = 2;

RigidWorld::Settings single() {
    RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(RigidWorld& w, uint32_t material) {
    RigidWorld::BodyDesc g;
    g.motion = RigidWorld::Motion::Static;
    g.halfExtents = { 400.0f, 0.5f, 400.0f };
    g.position = { 0.0f, -0.5f, 0.0f };
    g.material = material;
    w.add(g);
}

VehicleDesc car() {
    VehicleDesc d;
    d.halfExtents = { 0.9f, 0.4f, 2.1f };
    d.position = { 0.0f, 0.9f, 0.0f };
    for (int i = 0; i < 4; ++i) {
        VehicleWheelDesc wd;
        const bool front = i < 2;
        wd.position = { i % 2 == 0 ? 0.8f : -0.8f, -0.1f, front ? 1.3f : -1.3f };
        wd.maxSteerDegrees = front ? 30.0f : 0.0f;
        wd.maxHandBrakeTorque = front ? 0.0f : 4000.0f;
        d.wheels.push_back(wd);
    }
    return d;
}

// Full throttle for `seconds` from a standstill: the speed it reaches.
float launch(RigidWorld& w, RigidWorld::VehicleId v, float seconds) {
    VehicleInput in;
    in.throttle = 1.0f;
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
    }
    VehicleState s;
    w.vehicleState(v, s);
    return s.speed;
}

} // namespace

TEST(VehicleTyres, TheyCarryTheCarAndReportIt) {
    RigidWorld w(single());
    ground(w, kTarmac);
    const RigidWorld::VehicleId v = w.addVehicle(car());
    launch(w, v, 0.0f);
    for (int i = 0; i < 90; ++i) w.step(1.0f / 60.0f); // settle
    VehicleState s;
    ASSERT_TRUE(w.vehicleState(v, s));
    float load = 0.0f;
    for (const VehicleWheelState& wh : s.wheels) {
        EXPECT_TRUE(wh.contact);
        EXPECT_EQ(wh.groundMaterial, kTarmac);
        EXPECT_EQ(wh.condition, TyreCondition::Inflated);
        EXPECT_GT(wh.pressure, 2.0f);
        load += wh.load;
    }
    EXPECT_NEAR(load, 1300.0f * 9.81f, 1300.0f * 9.81f * 0.1f); // the tyres hold the car up
}

TEST(VehicleTyres, GravelLaunchesSlowerThanTarmac) {
    float tarmac = 0.0f, gravel = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        RigidWorld w(single());
        ground(w, pass == 0 ? kTarmac : kGravel);
        w.setGroundGrip(kGravel, GroundGrip::gravel());
        VehicleDesc d = car();
        d.maxTorque = 1400.0f; // enough to spin the tyres: traction decides
        const RigidWorld::VehicleId v = w.addVehicle(d);
        for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
        (pass == 0 ? tarmac : gravel) = launch(w, v, 3.0f);
    }
    EXPECT_GT(tarmac, 5.0f);
    EXPECT_LT(gravel, tarmac * 0.95f);
    EXPECT_GT(gravel, tarmac * 0.4f); // slower, not stuck
}

TEST(VehicleTyres, AFlatDropsThatCornerAndDrags) {
    RigidWorld w(single());
    ground(w, kTarmac);
    const RigidWorld::VehicleId v = w.addVehicle(car());
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    VehicleState before;
    w.vehicleState(v, before);
    w.setVehicleTyre(v, 0, TyreCondition::Flat);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    VehicleState after;
    w.vehicleState(v, after);
    EXPECT_LT(after.wheels[0].radius, before.wheels[0].radius - 0.03f);
    // The wheel's centre is lower: the car sits down on that corner.
    EXPECT_LT(after.wheels[0].transform[3].y, before.wheels[0].transform[3].y - 0.03f);
    EXPECT_EQ(after.wheels[0].pressure, 0.0f);
    EXPECT_LT(after.wheels[0].grip, after.wheels[1].grip);
}

// BUG-090: the anti-roll bars were about 58 times stiffer than their N/m
// (Jolt hands the bar's impulse to the suspension as a velocity bias, which
// the solver multiplies by the suspension's effective mass). With a flat the
// bar lifted that wheel, let go once it was off the ground, dropped it and
// lifted it again: the car rocked for as long as it stood there.
TEST(VehicleTyres, AFlatCarSettles) {
    RigidWorld w(single());
    ground(w, kTarmac);
    const RigidWorld::VehicleId v = w.addVehicle(car());
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    w.setVehicleTyre(v, 0, TyreCondition::Flat);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        VehicleState s;
        w.vehicleState(v, s);
        EXPECT_TRUE(s.wheels[0].contact) << "the flat wheel is off the ground at step " << i;
        lo = std::min(lo, s.wheels[0].transform[3].y);
        hi = std::max(hi, s.wheels[0].transform[3].y);
    }
    EXPECT_LT(hi - lo, 0.002f) << "the flat corner still moves " << hi - lo << " m: the car rocks";
}

// The bar's force is its stiffness times the difference in suspension length
// across the axle: a flat front-left lengthens that suspension, and the bar
// moves about that much load off the flat wheel.
TEST(VehicleTyres, AntiRollBarIsInNewtonsPerMetre) {
    float load[2] = {}, diff = 0.0f;
    const float k = 30000.0f;
    for (int pass = 0; pass < 2; ++pass) {
        RigidWorld w(single());
        ground(w, kTarmac);
        VehicleDesc d = car();
        d.antiRollStiffness = pass == 0 ? 0.0f : k;
        const RigidWorld::VehicleId v = w.addVehicle(d);
        for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
        w.setVehicleTyre(v, 0, TyreCondition::Flat);
        for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
        VehicleState s;
        w.vehicleState(v, s);
        load[pass] = s.wheels[0].load;
        const VehicleWheelDesc& wd = d.wheels[0];
        if (pass == 1) diff = (s.wheels[0].suspension - s.wheels[1].suspension) * (wd.suspensionMax - wd.suspensionMin);
    }
    const float expected = k * std::fabs(diff);
    EXPECT_GT(expected, 200.0f); // the flat really twists the bar
    EXPECT_NEAR(load[0] - load[1], expected, 0.3f * expected) << "without the bar " << load[0] << " N, with it " << load[1] << " N";
}

TEST(VehicleTyres, SpinningTheWheelsHeatsThem) {
    RigidWorld w(single());
    ground(w, kTarmac);
    VehicleDesc d = car();
    for (int i = 0; i < 2; ++i) d.wheels[static_cast<size_t>(i)].maxBrakeTorque = 6000.0f;
    d.maxTorque = 900.0f;
    const RigidWorld::VehicleId v = w.addVehicle(d);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    // A burnout: the fronts held by the brakes, the rears spun.
    VehicleInput in;
    in.throttle = 1.0f;
    in.brake = 1.0f;
    for (int i = 0; i < 300; ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
    }
    VehicleState s;
    w.vehicleState(v, s);
    EXPECT_GT(s.wheels[2].surfaceTemp, s.wheels[0].surfaceTemp + 30.0f);
    EXPECT_GT(s.wheels[2].wear, 0.0f);
}

// G451: parked vehicles (RigidWorld::setVehicleParked) cost nothing until a hit or a driver wakes them.
namespace {

// `n` cars in a row on tarmac, settled.
std::vector<RigidWorld::VehicleId> carPark(RigidWorld& w, int n) {
    ground(w, kTarmac);
    std::vector<RigidWorld::VehicleId> cars;
    for (int i = 0; i < n; ++i) {
        VehicleDesc d = car();
        d.position.x = float(i) * 3.0f;
        cars.push_back(w.addVehicle(d));
    }
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    return cars;
}

// The middle step time over `steps` steps (ms).
double medianStepMs(RigidWorld& w, int steps) {
    std::vector<double> ms;
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        ms.push_back(w.lastStepMs());
    }
    std::nth_element(ms.begin(), ms.begin() + steps / 2, ms.end());
    return ms[size_t(steps / 2)];
}

} // namespace

TEST(VehicleParked, AParkedCarSleepsAndCostsLessThanAnIdleOne) {
    RigidWorld w(single());
    const std::vector<RigidWorld::VehicleId> cars = carPark(w, 40);
    const double idle = medianStepMs(w, 120); // standing, unparked: the wheels are still cast every step
    std::vector<glm::vec3> at;
    for (RigidWorld::VehicleId v : cars) {
        w.setVehicleParked(v, true);
        EXPECT_TRUE(w.vehicleParked(v));
        at.push_back(glm::vec3(w.transform(w.vehicleBody(v))[3]));
    }
    const double parked = medianStepMs(w, 120);
    EXPECT_EQ(w.lastStepParts().awakeBodies, 0u);
    EXPECT_LT(parked, idle * 0.7) << "idle " << idle << " ms, parked " << parked << " ms";
    for (size_t i = 0; i < cars.size(); ++i) {
        EXPECT_TRUE(w.vehicleParked(cars[i])); // nothing woke them
        EXPECT_LT(glm::length(glm::vec3(w.transform(w.vehicleBody(cars[i]))[3]) - at[i]), 1e-4f);
    }
    EXPECT_TRUE(w.takeWokenVehicles().empty());
    EXPECT_FALSE(w.vehicleParked(999)); // an unknown id
}

TEST(VehicleParked, AHitWakesItAndItStandsOnItsWheels) {
    RigidWorld w(single());
    const std::vector<RigidWorld::VehicleId> cars = carPark(w, 3);
    for (RigidWorld::VehicleId v : cars) w.setVehicleParked(v, true);
    const float before = w.transform(w.vehicleBody(cars[1]))[3].y;
    RigidWorld::BodyDesc box; // a crate dropped on the middle one's roof
    box.halfExtents = { 0.3f, 0.3f, 0.3f };
    box.mass = 60.0f;
    box.position = { 3.0f, 3.0f, 0.0f };
    w.add(box);
    std::vector<RigidWorld::VehicleId> woke;
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        for (RigidWorld::VehicleId v : w.takeWokenVehicles()) woke.push_back(v);
    }
    ASSERT_EQ(woke.size(), 1u);
    EXPECT_EQ(woke[0], cars[1]);
    EXPECT_FALSE(w.vehicleParked(cars[1]));
    EXPECT_TRUE(w.vehicleParked(cars[0]));
    EXPECT_TRUE(w.vehicleParked(cars[2]));
    VehicleState s;
    ASSERT_TRUE(w.vehicleState(cars[1], s));
    for (const VehicleWheelState& wh : s.wheels) EXPECT_TRUE(wh.contact); // its suspension carries it again
    EXPECT_NEAR(w.transform(w.vehicleBody(cars[1]))[3].y, before, 0.05f);
}

TEST(VehicleParked, ADriverWakesItAndItDrivesOff) {
    RigidWorld w(single());
    const std::vector<RigidWorld::VehicleId> cars = carPark(w, 1);
    w.setVehicleParked(cars[0], true);
    const glm::vec3 from = glm::vec3(w.transform(w.vehicleBody(cars[0]))[3]);
    const float speed = launch(w, cars[0], 2.0f);
    EXPECT_FALSE(w.vehicleParked(cars[0]));
    EXPECT_GT(speed, 3.0f);
    EXPECT_GT(glm::length(glm::vec3(w.transform(w.vehicleBody(cars[0]))[3]) - from), 2.0f);
    const std::vector<RigidWorld::VehicleId> woke = w.takeWokenVehicles();
    ASSERT_EQ(woke.size(), 1u);
    EXPECT_EQ(woke[0], cars[0]);
}

TEST(VehicleParked, ParkingAMovingCarStopsItAndUnparkingByHandIsNotAWake) {
    RigidWorld w(single());
    const std::vector<RigidWorld::VehicleId> cars = carPark(w, 1);
    launch(w, cars[0], 2.0f);
    w.takeWokenVehicles();
    w.setVehicleParked(cars[0], true);
    const glm::vec3 at = glm::vec3(w.transform(w.vehicleBody(cars[0]))[3]);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_TRUE(w.vehicleParked(cars[0]));
    EXPECT_LT(glm::length(glm::vec3(w.transform(w.vehicleBody(cars[0]))[3]) - at), 1e-4f);
    w.setVehicleParked(cars[0], false);
    EXPECT_FALSE(w.vehicleParked(cars[0]));
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    EXPECT_TRUE(w.takeWokenVehicles().empty()); // the caller woke it: nothing to tell
    VehicleState s;
    ASSERT_TRUE(w.vehicleState(cars[0], s));
    for (const VehicleWheelState& wh : s.wheels) EXPECT_TRUE(wh.contact);
}
