#pragma once

#include "kke/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <memory>
#include <string>

namespace kke {

class InputMap;
class ScriptModule;

// A game's player sitting on a vehicle.spawn vehicle (player.ride): a seated copy of the player's body rides on the
// seat in the seat's own clip (its "clip", else "Driving_Loop", else "Sitting_Idle_Loop"), its hands and feet reaching for the vehicle's
// "hand_l"/"hand_r"/"foot_l"/"foot_r" points (two-bone IK; the editor's Interactions shapes move them live), while the
// player module hides the walking body and keeps its capsule there. Learned from (idea only): Godot games seat the
// character on the vehicle themselves the same way (move it to a seat, play a sitting clip, switch the walking
// controller off; https://docs.godotengine.org/en/stable/classes/class_vehiclebody3d.html).
class VehicleRider {
public:
    // Sits on `vehicle`: makes the seated copy of `body`. False with `why` when there is no such vehicle or body.
    bool start(ScriptModule& scripts, ModelModule& models, int vehicle, ModelModule::InstanceId body, std::string* why = nullptr);
    // Each frame: keeps the seated body on the seat and gives where the player's feet are meanwhile (under the seat).
    // False when the vehicle is gone: call stop().
    bool update(ScriptModule& scripts, ModelModule& models, glm::vec3& feet);
    // Drives from the player's own controls: "move" up/down is throttle and reverse, left/right steers, "jump" is the
    // handbrake. Only while `drive` is on.
    void drive(ScriptModule& scripts, const InputMap& input) const;
    // Gets off: removes the seated copy and lets go of the vehicle. Returns where to stand, beside the vehicle on its
    // right (the feet, at the seat's height less a metre: the walking body drops to the ground).
    glm::vec3 stop(ScriptModule& scripts, ModelModule& models);
    // True while sitting on a vehicle.
    bool riding() const { return m_vehicle != 0; }
    // The seated copy of the body (0 when not riding).
    ModelModule::InstanceId body() const { return m_rider; }
    // The vehicle sat on (0 none).
    int vehicle() const { return m_vehicle; }
    bool drives = true; // the player's controls drive it (player.ride{drive = false}: a script drives it)

private:
    struct Seated; // the seated copy's rig and points, shared with its pose modifier
    int m_vehicle = 0;
    ModelModule::InstanceId m_rider = 0;
    std::shared_ptr<Seated> m_seated;
    glm::vec3 m_lastSeat{0.0f}, m_right{-1.0f, 0.0f, 0.0f};
};

} // namespace kke
