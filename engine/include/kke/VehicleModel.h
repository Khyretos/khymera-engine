#pragma once

#include "kke/Interactions.h"
#include "kke/ModelAsset.h"
#include "kke/Vehicle.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace kke {

// A vehicle's art taken apart for kke::VehicleDesc: the body without its wheels, and each wheel as a model of its own,
// centred on the wheel. A part is a wheel when its name (the model file's node name) has "wheel" in it and is not a
// steering wheel: Synty's packs name them so (SM_Veh_Motorbike_01_Wheel_Front, SK_..._Wheel_fl). Model space: +Z is
// forward, +Y up, +X the vehicle's left, as kke/Vehicle.h.
struct VehicleModelParts {
    ModelData body;
    // In VehicleDesc order: front-left, front-right, rear-left, rear-right (a car) or front, rear (a bike).
    std::vector<ModelData> wheels;
    std::vector<glm::vec3> centres; // each wheel's middle, model space
    std::vector<float> radius, width;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f}; // the body without the wheels
    glm::vec3 seat{0.0f};                        // where a rider's hips go (a part named "seat", else a guess from the size)
    bool hasHandle = false;                      // a handlebar or steering wheel part was found
    glm::vec3 handle{0.0f};                      // its middle
    float handleReach = 0.0f;                    // m from its middle to where each hand holds it
    // Two wheels: a motorcycle.
    bool bike() const { return wheels.size() == 2; }
};

// Takes a model apart. False with `why` when it has no two or four wheel parts to find.
bool splitVehicleModel(const ModelData& model, VehicleModelParts& out, std::string* why = nullptr);

// What vehicle.spawn may change about a vehicle made from a model; 0 keeps the bike's or car's own value.
struct VehicleModelOptions {
    float mass = 0.0f;   // kg (bike 240, car 1300)
    float torque = 0.0f; // Nm (bike 150, car 450)
    float rpm = 0.0f;    // the engine's top (bike 10000, car 6500)
    float steer = 0.0f;  // degrees of front lock (bike 30, car 35)
    float grip = 0.0f;   // x the tyres' grip (1)
    float lean = 0.0f;   // a bike's, degrees (45)
};

// Where a rider sits and holds on, as interactions.json shapes in the vehicle's model space (so the editor moves them
// with its gizmos): "seat" (sit), "hand_l" and "hand_r" (grab) and "foot_l" and "foot_r" (use). These are first
// guesses from the parts' sizes; the vehicle's own shapes in interactions.json win.
std::vector<interact::Shape> vehicleRiderShapes(const VehicleModelParts& parts);

// The physics for a model taken apart: its wheels where the art has them, a chassis box above the wheels' middles.
VehicleDesc describeVehicle(const VehicleModelParts& parts, const VehicleModelOptions& options = {});

} // namespace kke
