#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "khy/Tyre.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// Wheeled vehicles on Jolt's vehicle physics (JPH::VehicleConstraint with
// a WheeledVehicleController: ray-less cylinder casts per wheel, spring
// and damper suspension, tyre friction curves over slip, an engine with a
// torque curve, a gearbox, differentials with limited slip and anti-roll
// bars). RigidWorld::addVehicle makes one; see docs/VEHICLES.md.
//
// Body space: +Z is forward, +Y up, +X is the car's left (right-handed,
// so a car seen from behind has +X on its left). Wheels are listed in
// axle pairs, left wheel first: front-left, front-right, rear-left,
// rear-right for a car.

// One wheel: where its suspension is, its size and whether it steers or drives.
struct VehicleWheelDesc {
    // Where the suspension is attached (body space). The wheel's centre
    // hangs below it, suspensionMin..suspensionMax further down.
    glm::vec3 position{0.0f};
    float radius = 0.33f;
    float width = 0.25f;
    float suspensionMin = 0.05f;      // m below `position`, fully compressed
    float suspensionMax = 0.3f;       // m, fully extended
    float suspensionFrequency = 1.5f; // Hz: how stiff (1-2 road car, 3+ race car)
    float suspensionDamping = 0.5f;   // 0 = bouncy .. 1 = critically damped
    float maxSteerDegrees = 0.0f;     // 0 = doesn't steer
    float maxBrakeTorque = 1500.0f;   // Nm
    float maxHandBrakeTorque = 0.0f;  // Nm (rear wheels: 4000 locks them for a slide)
    // The steering axis leaned back this far from upright (a motorcycle's front fork: about 30). The suspension
    // moves along the same line, so `position` is then up and back from the wheel's centre.
    float casterDegrees = 0.0f;
    // Tyre friction over slip. longitudinal: peak at ~6% slip, then it
    // falls off (wheelspin, locked brakes); lateral: peak at ~3 degrees
    // of slip angle, then it falls off (a drift). 1 = a road tyre on
    // asphalt; less slides earlier.
    float longitudinalGrip = 1.2f;
    float lateralGrip = 1.0f;
    // Of the peak grip, what's left once the tyre slides fully (a low
    // value keeps a drift going once it starts; 1 = never lets go).
    float slideGrip = 0.8f;
    // The friction circle: a tyre spinning or locked (longitudinal slip)
    // has less to give sideways. The share of sideways grip a fully
    // spinning or locked tyre loses: a handbrake or a burnout steps the
    // rear out. 0 = sideways grip ignores wheelspin.
    float combinedSlipLoss = 0.6f;
    // Heat, wear, pressure, load sensitivity and damage (khy/Tyre.h,
    // docs/VEHICLES.md "Tyres").
    TyreDesc tyre;
};

// A vehicle: its chassis, wheels, engine and gearbox.
struct VehicleDesc {
    // The chassis as a box (centre at the body origin + boxOffset) or,
    // when `hull` has points, as their convex hull (body space). Wheels
    // are not part of it: they are the suspension casts.
    glm::vec3 halfExtents{0.9f, 0.4f, 2.1f};
    glm::vec3 boxOffset{0.0f};
    std::vector<glm::vec3> hull;
    // Or, when `boxes` has entries (and `hull` has none), the chassis is these boxes together (body space): a shape no
    // single box or hull can be, such as a pickup's cab with an open load bed behind it that a load lies in.
    struct Box {
        glm::vec3 center{0.0f};
        glm::vec3 halfExtents{0.5f};
        bool wall = false; // a load bed's side, tailgate or headboard (vehicle.spawn bedColor draws these)
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f }; // turned about its centre (a tipper's tray tipped up: VehicleTray)
    };
    std::vector<Box> boxes;
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    float mass = 1300.0f;                 // kg
    // Added to the shape's centre of mass: lower it and the car doesn't
    // roll over in every corner (real cars have the engine low).
    glm::vec3 centerOfMassOffset{0.0f, -0.35f, 0.0f};
    float friction = 0.4f, restitution = 0.1f;
    uint32_t material = 0;                // reported in contacts (RigidWorld::Contact)

    std::vector<VehicleWheelDesc> wheels; // axle pairs, left first (see above)
    // Which axle pairs the engine drives (index = wheel pair: 0 = the
    // first two wheels). Empty: the last pair (rear-wheel drive).
    std::vector<int> drivenAxles;
    float maxTorque = 500.0f;             // Nm, engine
    float minRpm = 1000.0f, maxRpm = 7000.0f;
    std::vector<float> gearRatios{ 2.66f, 1.78f, 1.3f, 1.0f, 0.74f };
    float reverseRatio = -2.9f;
    float differentialRatio = 3.42f;
    // Max / min wheel speed across a driven axle before the slower wheel
    // gets all the torque (1.4 = a limited-slip diff; very large = open).
    float limitedSlipRatio = 1.4f;
    bool manualGearbox = false;           // true: VehicleInput::gear picks the gear
    float shiftUpRpm = 5500.0f, shiftDownRpm = 2500.0f; // automatic gearbox
    float gearSwitchSeconds = 0.3f;
    float antiRollStiffness = 30000.0f;   // N/m per axle pair (0 = none); a road car's bar is 20000-40000
    // Above 0: a motorcycle. Two wheels, front then rear; the rear one drives, anti-roll bars and drivenAxles are
    // ignored, and Jolt's motorcycle controller keeps it upright and leans it into turns up to this angle
    // (Jolt's MotorcycleController; about 45). Learned from: Jolt Physics' motorcycle sample
    // (https://github.com/jrouwe/JoltPhysics, MIT).
    float maxLeanDegrees = 0.0f;
    // G541 (Kees 10 Dec: "no balancing wobble ... like Mario Kart"): an arcade motorcycle. Its lean is set, not
    // balanced: it leans into a turn as far as the turn needs (tan(lean) = v^2 / (r g), at most maxLeanDegrees) and comes
    // back up, critically damped, and never falls over on its own. It goes over only when something knocks it harder than
    // fallImpulse (N s, about the shove of a car) or it is pushed past maxLeanDegrees + 25. Then it lies until
    // RigidWorld::uprightVehicle. Only for a motorcycle (maxLeanDegrees > 0).
    bool arcade = false;
    float fallImpulse = 600.0f;
    float arcadeLeanRate = 8.0f; // 1/s: how fast the lean follows the turn (higher: snappier)
    // An arcade car (CB, Kees 16 Dec: "arcade controls, tight controls, not slippery realistic traction"; a sharp turn at
    // full speed spun it round). Above 0, 1/s: on the ground its sideways slide dies at this rate (12: nearly at once)
    // and it never turns faster than its front wheels' angle asks (speed x tan(steer) / wheelbase, + 10%), so it can't
    // spin out. 0: the tyres alone (a simulation). Not for a motorcycle.
    float arcadeGrip = 0.0f;
    // A trailer (an aanhanger, a caravan): no engine reaches its wheels and none steer, so it only rolls (brakes still
    // work). It goes where a hitch joint pulls it (RigidWorld::addJoint, Lua vehicle.hitch). Two wheels make one axle,
    // not a motorcycle.
    bool towed = false;
    // How each wheel feels the ground. false: a cylinder the tyre's width swept down its suspension (a tyre: a kerb's
    // edge pushes it back and up, as a real one's does). true: a ray down the wheel's middle, which steps onto a kerb or
    // a lip without being pushed back from its edge: a tracked machine's stand-in wheels at its tracks' ends (G697: a
    // roller's 0.75 m drum as a cylinder met a 4 cm kerb with its contact 19 degrees from up, and Jolt's suspension,
    // which pushes along that contact, drove the 8000 kg roller back each time). describeVehicle sets it for a model on
    // tracks; KHY_TRACK_RAYS=0 turns every vehicle back to cylinders (the A/B).
    bool wheelRays = false;
};

// What the driver does: throttle, brake, steering and handbrake.
struct VehicleInput {
    float throttle = 0.0f;  // 0..1 (automatic gearbox: -1..1, below 0 reverses once stopped)
    float brake = 0.0f;     // 0..1
    float steer = 0.0f;     // -1 (left) .. 1 (right)
    float handBrake = 0.0f; // 0..1
    int gear = 1;           // manual gearbox only: -1 reverse, 0 neutral, 1.. forward
};

// One wheel's state: where it is and how it turns.
struct VehicleWheelState {
    // World transform of the wheel's mesh, modelled in the car's own axes
    // and centred on the wheel (as it sits on the car in the art), with
    // its spin, steer and suspension travel. Axle = local X.
    glm::mat4 transform{1.0f};
    bool contact = false;        // touching the ground
    glm::vec3 contactPoint{0.0f};
    uint32_t groundBody = 0xffffffffu; // RigidWorld::BodyId under it (kNoBody in the air)
    float longitudinalSlip = 0.0f; // |wheel speed - ground speed| / ground speed: 0 rolls, 1 locked, more than 1 spins
    float lateralSlip = 0.0f;      // slip angle, degrees (a drift is 10-40)
    float angularVelocity = 0.0f;  // rad/s
    float suspension = 0.0f;       // 0 = fully extended .. 1 = fully compressed
    float steerDegrees = 0.0f;     // positive = left
    // The tyre (khy/Tyre.h, docs/VEHICLES.md "Tyres").
    float load = 0.0f;             // N on the ground
    float surfaceTemp = 20.0f, coreTemp = 20.0f; // C: the tread's surface, the carcass and its air
    float pressure = 0.0f;         // bar now (0 when flat)
    float wear = 0.0f;             // 0 new .. 1 gone
    float slidePower = 0.0f;       // W the tread slid off (smoke, marks, squeal)
    float grip = 1.0f;             // x the friction curve right now: heat, wear, air, the ground, the load
    float radius = 0.33f;          // m now (lower when flat or on the rim)
    TyreCondition condition = TyreCondition::Inflated;
    uint32_t groundMaterial = 0;   // BodyDesc::material of the ground (RigidWorld::setGroundGrip)
};

// The vehicle's state: speed, revs, gear and wheels.
struct VehicleState {
    float speed = 0.0f;     // m/s along the car's forward axis (negative in reverse)
    float rpm = 0.0f;
    int gear = 0;           // -1 reverse, 0 neutral, 1.. forward
    bool switchingGear = false;
    std::vector<VehicleWheelState> wheels;
    // G541, a motorcycle: degrees it leans (+ to its right) and whether it lies fallen (an arcade bike stays so until
    // uprightVehicle; any bike past 70 degrees counts).
    float leanDegrees = 0.0f;
    bool fallen = false;
};

// Where a rider's body goes on a vehicle now (world): the hips' seat (its turn too) and, when the vehicle says where,
// the hands on the handlebar or wheel and the feet on the pegs or pedals. 0 is the left, 1 the right.
struct VehicleRiderPoints {
    glm::mat4 seat{1.0f};
    glm::vec3 hand[2]{}, foot[2]{};
    bool hasHand[2] = { false, false }, hasFoot[2] = { false, false };
    // Optional: where the elbows and knees bend toward ("elbow_l", "knee_r", ... use shapes).
    glm::vec3 elbow[2]{}, knee[2]{};
    bool hasElbow[2] = { false, false }, hasKnee[2] = { false, false };
    // Optional: bone rotations on top of the sitting clip (Kees 2026-11-28: "pick the bone and rotate it"), any bone
    // of any skeleton: by canonical bone name, a turn in the world about the bone's joint (the "bone:<bone>" shapes;
    // khy/RiderPose.h).
    std::vector<std::pair<std::string, glm::quat>> boneTurns;
    // The clip to sit in, from the "seat" shape's "clip" (empty: khy::RiderRig::kDefaultSitClips).
    std::string clip;
    // A standing body (a "stand" shape and no "seat": a wheelbarrow, a jackhammer, a mounted gun): `seat` is where the
    // feet stand and which way the body faces, and the clip is a standing one (khy::RiderRig::kDefaultStandClips).
    bool standing = false;
    // A standing body walking while it holds on (Kees 2026-11-30: "the walk cycle on top"): metres a second along the
    // way it faces (negative: backwards), the thing's own speed when a game pushes it (a wheelbarrow). Its legs walk
    // (khy::RiderRig::kDefaultWalkClips) under the held pose; 0 stands.
    float walk = 0.0f;
    // Per hand, from its grab shape: the handle the palm closes on (Kees 2026-11-30: fingers flush on the handle, a best
    // guess he then corrects). `handFrame` is the shape's turn in the world: its y runs along the handle and the palm
    // comes from its +z. `handTurned`: the shape was turned (in the editor, or by a guess that knows the handle's way);
    // then the hand turns to lie on the handle. Unturned: the hand keeps the clip's turn and only the fingers close.
    // `handRadius` (0 = no handle: the hand stays as posed), `handHalfLength`, `handRoom` (looser fingers), `handGrip`
    // (interact::Hand: power, pinch, trigger...).
    glm::mat3 handFrame[2]{ glm::mat3(1.0f), glm::mat3(1.0f) };
    bool handTurned[2] = { false, false };
    float handRadius[2] = { 0.0f, 0.0f }, handHalfLength[2] = { 0.0f, 0.0f }, handRoom[2] = { 0.0f, 0.0f };
    int handGrip[2] = { 0, 0 };
};

} // namespace khy
