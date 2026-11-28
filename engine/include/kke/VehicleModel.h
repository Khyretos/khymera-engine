#pragma once

#include "kke/ModelAsset.h"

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
    // Two wheels: a motorcycle.
    bool bike() const { return wheels.size() == 2; }
};

// Takes a model apart. False with `why` when it has no two or four wheel parts to find.
bool splitVehicleModel(const ModelData& model, VehicleModelParts& out, std::string* why = nullptr);

} // namespace kke
