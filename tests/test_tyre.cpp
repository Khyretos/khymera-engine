// khy::Tyre (heat, wear, air, load) and the tyres of a RigidWorld vehicle
// (the ground's grip, flats, rolling resistance). docs/VEHICLES.md "Tyres".

#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/Tyre.h"

#include <gtest/gtest.h>
#include <glm/gtc/quaternion.hpp>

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

// G449: loose bodies in a carrier become one load (RigidWorld::loadBodies) until tipped or dumped.
namespace {

// A car with `n` 20 kg crates stacked on its roof (its "bed"), settled. Returns the crates.
std::vector<RigidWorld::BodyId> crateRoof(RigidWorld& w, RigidWorld::VehicleId& car_, int n) {
    ground(w, kTarmac);
    car_ = w.addVehicle(car());
    for (int i = 0; i < 90; ++i) w.step(1.0f / 60.0f);
    const glm::vec3 roof = glm::vec3(w.transform(w.vehicleBody(car_))[3]) + glm::vec3(0.0f, 0.55f, 0.0f);
    std::vector<RigidWorld::BodyId> crates;
    for (int i = 0; i < n; ++i) {
        RigidWorld::BodyDesc b;
        b.halfExtents = { 0.12f, 0.12f, 0.12f };
        b.mass = 20.0f;
        b.position = roof + glm::vec3(float(i % 5) * 0.3f - 0.6f, 0.13f + float(i / 25) * 0.26f, float((i / 5) % 5) * 0.3f - 0.6f);
        crates.push_back(w.add(b));
    }
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    return crates;
}

} // namespace

TEST(VehicleLoad, ALoadedBedRidesAlongAsOneAndCostsLess) {
    double loose = 0.0, loaded = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        RigidWorld w(single());
        RigidWorld::VehicleId v = 0;
        const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 50);
        const RigidWorld::BodyId body = w.vehicleBody(v);
        const float carKg = w.mass(body);
        if (pass == 1) {
            EXPECT_EQ(w.loadBodies(body, crates), crates.size());
            EXPECT_EQ(w.loadOf(body).bodies, crates.size());
            EXPECT_NEAR(w.loadOf(body).kg, 1000.0f, 1.0f);
            EXPECT_NEAR(w.mass(body), carKg + 1000.0f, 1.0f); // the car carries the weight
            EXPECT_EQ(w.loadedIn(crates[7]), body);
            EXPECT_EQ(w.loadBodies(body, crates), 0u); // already in it
        }
        // Where crate 7 sits on the car, in the car's space
        const glm::mat4 inCar = glm::inverse(w.transform(body)) * w.transform(crates[7]);
        VehicleInput in;
        in.throttle = 0.4f;
        std::vector<double> ms;
        for (int i = 0; i < 180; ++i) {
            w.setVehicleInput(v, in);
            w.step(1.0f / 60.0f);
            ms.push_back(w.lastStepMs());
        }
        std::nth_element(ms.begin(), ms.begin() + 90, ms.end());
        (pass == 0 ? loose : loaded) = ms[90];
        if (pass == 1) { // it rode along where it lay
            const glm::mat4 now = glm::inverse(w.transform(body)) * w.transform(crates[7]);
            EXPECT_LT(glm::length(glm::vec3(now[3]) - glm::vec3(inCar[3])), 1e-3f);
            EXPECT_EQ(w.lastStepParts().awakeBodies, 1u); // only the car
            VehicleState s;
            w.vehicleState(v, s);
            EXPECT_GT(s.speed, 2.0f);
        }
    }
    EXPECT_LT(loaded, loose * 0.8) << "loose " << loose << " ms, loaded " << loaded << " ms";
}

TEST(VehicleLoad, TippedItGoesLooseAndFallsOff) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    RigidWorld::LoadOptions o;
    o.tipDegrees = 30.0f;
    ASSERT_EQ(w.loadBodies(body, crates, o), crates.size());
    const float loadedKg = w.mass(body);
    // Rolled onto its side: past 30 degrees the crates are loose again and slide off
    const glm::vec3 at = glm::vec3(w.transform(body)[3]);
    w.setTransform(body, at + glm::vec3(0.0f, 0.3f, 0.0f), glm::angleAxis(glm::radians(70.0f), glm::vec3(0.0f, 0.0f, 1.0f)));
    w.step(1.0f / 60.0f);
    EXPECT_EQ(w.loadOf(body).bodies, 0u);
    EXPECT_EQ(w.loadedIn(crates[0]), RigidWorld::kNoBody);
    EXPECT_NEAR(w.mass(body), loadedKg - 500.0f, 1.0f);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    int onGround = 0;
    for (RigidWorld::BodyId c : crates) onGround += w.transform(c)[3].y < 0.4f ? 1 : 0;
    EXPECT_GT(onGround, 15); // they fell off (they touch the world again)
}

TEST(VehicleLoad, DumpedItMovesAsTheCarDidAndARemovedPieceLeavesTheLoad) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 10);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    w.remove(crates[0]); // the debris budget took one: out of the load, the car lighter
    EXPECT_EQ(w.loadOf(body).bodies, crates.size() - 1);
    EXPECT_NEAR(w.loadOf(body).kg, 180.0f, 1.0f);
    const std::vector<RigidWorld::BodyId> out = w.unloadBodies(body, glm::vec3(0.0f, 0.0f, 3.0f));
    EXPECT_EQ(out.size(), crates.size() - 1);
    EXPECT_EQ(w.loadOf(body).bodies, 0u);
    EXPECT_GT(w.velocity(crates[1]).z, 2.5f); // pushed out the back
    // A carrier taken away lets its load go where it is
    std::vector<RigidWorld::BodyId> again(crates.begin() + 1, crates.end());
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    RigidWorld::BodyDesc skip;
    skip.halfExtents = { 2.0f, 0.1f, 2.0f };
    skip.position = { 10.0f, 0.2f, 0.0f };
    skip.mass = 500.0f;
    const RigidWorld::BodyId tray = w.add(skip);
    ASSERT_EQ(w.loadBodies(tray, again), again.size()); // any moving body can carry
    w.remove(tray);
    EXPECT_EQ(w.loadedIn(again[0]), RigidWorld::kNoBody);
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    EXPECT_TRUE(w.isActive(again[0]) || w.transform(again[0])[3].y < 0.5f); // loose and falling, or down already
}

TEST(VehicleLoad, ARubblePieceRidingInALoadIsDrawnMoving) {
    // A breakable's piece in a load sleeps in the physics, but the draw must see it move with the car (ScriptBreakables
    // skips breakables with nothing awake: the piece stayed drawn where it was loaded).
    RigidWorld w(single());
    ground(w, kTarmac);
    const RigidWorld::VehicleId v = w.addVehicle(car());
    for (int i = 0; i < 90; ++i) w.step(1.0f / 60.0f);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    RigidBreakables rb(w);
    std::vector<RigidFracture::Material> mats(1);
    ASSERT_TRUE(structureMaterial("brick", mats[0]));
    StructurePart p;
    p.centre = glm::vec3(w.transform(body)[3]) + glm::vec3(0.0f, 0.75f, 0.0f);
    p.size = glm::vec3(0.3f, 0.2f, 0.3f);
    p.chunk = 0.0f; // one piece
    RigidBreakables::Options o;
    o.armAfterSeconds = 0.0f;
    const uint32_t id = rb.add(makeStructure({ p }, mats, {}), glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), o);
    const RigidWorld::BodyId piece = rb.bodyOf(id, 0);
    ASSERT_NE(piece, RigidWorld::kNoBody);
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    const std::vector<RigidWorld::BodyId> one{ piece };
    ASSERT_EQ(w.loadBodies(body, one), 1u);
    VehicleInput in;
    in.throttle = 0.4f;
    for (int i = 0; i < 30; ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
        rb.step(1.0f / 60.0f, w.takeContacts());
    }
    EXPECT_FALSE(w.isActive(piece));
    EXPECT_TRUE(rb.anyAwake(id)); // it moves: drawn again
    w.setVehicleParked(v, true); // the car asleep: so is the piece
    EXPECT_FALSE(rb.anyAwake(id));
    EXPECT_EQ(w.unloadBodies(body).size(), 1u);
}

TEST(VehicleLoad, ACrashShakesItLooseAndThePiecesGoOnAtTheSpeedTheyHad) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    VehicleInput in;
    in.throttle = 0.6f;
    for (int i = 0; i < 600 && glm::length(w.velocity(body)) < 6.0f; ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
    }
    ASSERT_GT(glm::length(w.velocity(body)), 5.0f);
    ASSERT_EQ(w.loadOf(body).bodies, crates.size()); // speeding up at 0.6 throttle is no crash
    // A wall across its way, 4 m ahead
    const glm::vec3 ahead = glm::normalize(glm::vec3(w.velocity(body).x, 0.0f, w.velocity(body).z));
    RigidWorld::BodyDesc wall;
    wall.motion = RigidWorld::Motion::Static;
    wall.halfExtents = { 4.0f, 2.0f, 0.3f };
    wall.position = glm::vec3(w.transform(body)[3]) + ahead * 4.5f + glm::vec3(0.0f, 1.0f, 0.0f);
    wall.rotation = glm::quatLookAt(ahead, glm::vec3(0.0f, 1.0f, 0.0f));
    w.add(wall);
    float fastest = 0.0f;
    for (int i = 0; i < 120; ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
        if (w.loadOf(body).bodies == 0) {
            fastest = glm::dot(w.velocity(crates[12]), ahead);
            break;
        }
    }
    EXPECT_EQ(w.loadOf(body).bodies, 0u) << "the crash let the load go";
    EXPECT_GT(fastest, 3.0f) << "the crates go on forward as the car stops";
    EXPECT_EQ(w.loadedIn(crates[12]), RigidWorld::kNoBody);
}

TEST(VehicleLoad, FullBrakingKeepsTheLoad) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    VehicleInput in;
    in.throttle = 0.6f;
    for (int i = 0; i < 600 && glm::length(w.velocity(body)) < 8.0f; ++i) {
        w.setVehicleInput(v, in);
        w.step(1.0f / 60.0f);
    }
    VehicleInput stop;
    stop.brake = 1.0f;
    stop.handBrake = 1.0f;
    float hardest = 0.0f;
    glm::vec3 was = w.velocity(body);
    for (int i = 0; i < 180; ++i) {
        w.setVehicleInput(v, stop);
        w.step(1.0f / 60.0f);
        hardest = std::max(hardest, glm::length(w.velocity(body) - was) * 60.0f);
        was = w.velocity(body);
    }
    EXPECT_LT(glm::length(w.velocity(body)), 0.5f);
    EXPECT_EQ(w.loadOf(body).bodies, crates.size()) << "hardest braking " << hardest << " m/s^2";
}

// G449 on the HD 4600 PC (Windows proof run, b3fba5574): at real frame rates (about 15 fps, with hitches) the load let go
// while the pickup only drove off (0.2 m/s, lean 0); with a fixed 60 Hz step it held. The frame times a slow PC gives
// (long frames, a hitch, then short catch-up frames) must not shake a load loose that a steady 60 Hz keeps.
namespace {
// A slow PC's frame times: mostly 1/15 s, every 7th a 0.25 s hitch, then a 4 ms catch-up frame.
float slowFrame(int i) {
    if (i % 7 == 3) return 0.25f;
    if (i % 7 == 4) return 0.004f;
    return 1.0f / 15.0f;
}
} // namespace

TEST(VehicleLoad, DrivingOffAtASlowPcsFrameRateKeepsTheLoad) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    VehicleInput in;
    in.throttle = 0.4f;
    float t = 0.0f;
    for (int i = 0; t < 6.0f; ++i) {
        w.setVehicleInput(v, in);
        const float dt = slowFrame(i);
        w.step(dt);
        t += dt;
        ASSERT_EQ(w.loadOf(body).bodies, crates.size()) << "let go at " << t << " s, " << glm::length(w.velocity(body)) << " m/s";
    }
    EXPECT_GT(glm::length(w.velocity(body)), 2.0f);
}

TEST(VehicleLoad, ACrashAtASlowPcsFrameRateStillShakesItLoose) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    VehicleInput in;
    in.throttle = 0.6f;
    int i = 0;
    for (; i < 600 && glm::length(w.velocity(body)) < 6.0f; ++i) {
        w.setVehicleInput(v, in);
        w.step(slowFrame(i));
    }
    ASSERT_GT(glm::length(w.velocity(body)), 5.0f);
    ASSERT_EQ(w.loadOf(body).bodies, crates.size());
    const glm::vec3 ahead = glm::normalize(glm::vec3(w.velocity(body).x, 0.0f, w.velocity(body).z));
    RigidWorld::BodyDesc wall;
    wall.motion = RigidWorld::Motion::Static;
    wall.halfExtents = { 4.0f, 2.0f, 0.3f };
    wall.position = glm::vec3(w.transform(body)[3]) + ahead * 4.5f + glm::vec3(0.0f, 1.0f, 0.0f);
    wall.rotation = glm::quatLookAt(ahead, glm::vec3(0.0f, 1.0f, 0.0f));
    w.add(wall);
    for (int k = 0; k < 60 && w.loadOf(body).bodies != 0; ++k, ++i) {
        w.setVehicleInput(v, in);
        w.step(slowFrame(i));
    }
    EXPECT_EQ(w.loadOf(body).bodies, 0u) << "the crash let the load go";
}

// The cause of the slow PC's lost load (G449): starting off, the pickup's suspension bounced it 0.55 m/s up in one step
// (33 m/s^2 over the 12 crash rule). A bed pushed up presses the load in; only a change along the ground shakes it loose.
TEST(VehicleLoad, ABumpUpKeepsTheLoad) {
    RigidWorld w(single());
    RigidWorld::VehicleId v = 0;
    const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
    const RigidWorld::BodyId body = w.vehicleBody(v);
    ASSERT_EQ(w.loadBodies(body, crates), crates.size());
    w.addImpulse(body, glm::vec3(0.0f, w.mass(body) * 1.0f, 0.0f), glm::vec3(w.transform(body)[3])); // 1 m/s up at once
    for (int i = 0; i < 120; ++i) {
        w.step(1.0f / 60.0f);
        ASSERT_EQ(w.loadOf(body).bodies, crates.size()) << "let go at step " << i;
    }
}

// G449 r3 (Windows proof on 0640e51d8): a ramp edge took 0.61 m/s off the pickup along the ground in one 1/60 step. The rule
// judged each step, so 60 Hz let the load go (over 0.2 m/s) while a slow PC's 1/15 s step kept it (under 0.8 m/s). It now
// takes the change over 0.1 s: the same knock, the same verdict at any step; a real knock (3 m/s at once) still lets go.
TEST(VehicleLoad, AKnockIsJudgedTheSameAtAnyFrameRate) {
    for (const float dt : { 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f }) {
        for (const float knock : { 0.6f, 3.0f }) {
            RigidWorld w(single());
            RigidWorld::VehicleId v = 0;
            const std::vector<RigidWorld::BodyId> crates = crateRoof(w, v, 25);
            const RigidWorld::BodyId body = w.vehicleBody(v);
            for (int i = 0; i < 30; ++i) w.step(dt); // settled on its wheels
            ASSERT_EQ(w.loadBodies(body, crates), crates.size());
            for (int i = 0; i < 10; ++i) w.step(dt);
            ASSERT_EQ(w.loadOf(body).bodies, crates.size()) << "standing still at dt " << dt;
            w.addImpulse(body, glm::vec3(w.mass(body) * knock, 0.0f, 0.0f), glm::vec3(w.transform(body)[3]));
            for (int i = 0; i < 20; ++i) w.step(dt);
            if (knock < 1.0f) EXPECT_EQ(w.loadOf(body).bodies, crates.size()) << "a " << knock << " m/s knock at dt " << dt;
            else EXPECT_EQ(w.loadOf(body).bodies, 0u) << "a " << knock << " m/s knock at dt " << dt;
        }
    }
}
