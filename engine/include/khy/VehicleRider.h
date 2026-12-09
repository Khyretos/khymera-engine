#pragma once

#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <map>
#include <memory>
#include <string>

namespace khy {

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
    // KD gap 3: sits in a placed model with a vehicle rig (Animation Studio > Object > Vehicle): on its seat, the hands
    // on the sticks' grips, the rig driven from the game's axes by driveRig. False with `why` when it has no rig.
    bool startRig(ScriptModule& scripts, ModelModule& models, ModelModule::InstanceId thing, ModelModule::InstanceId body,
                  std::string* why = nullptr);
    // Each frame: keeps the seated body on the seat and gives where the player's feet are meanwhile (under the seat).
    // False when the vehicle is gone: call stop().
    bool update(ScriptModule& scripts, ModelModule& models, glm::vec3& feet);
    // Drives from the player's own controls: "move" up/down is throttle and reverse, left/right steers, "jump" is the
    // handbrake. Only while `drive` is on.
    void drive(ScriptModule& scripts, const InputMap& input) const;
    // A rig ridden (startRig): one step of it from the game's axes, then the thing moves with its drive (speed along
    // its +z, turn about up) over `dt`. Each input the rig names is read from `input` (an action of that name), else
    // left_x/left_y from "move" and right_x/right_y from "look"; `given` (player.rideInputs) wins over both.
    void driveRig(ScriptModule& scripts, ModelModule& models, const InputMap& input, float dt);
    std::map<std::string, float> given; // the game's own axes for the rig (player.rideInputs), over the controls
    // The rig's last step: stick deflections and joint angles (the HUD shows them). Empty when not riding a rig.
    const std::map<std::string, float>& rigControls() const { return m_controls; }
    // The rig's cockpit eye and look (world) and its chase camera's place, now. False when not riding a rig.
    bool rigCameras(ScriptModule& scripts, ModelModule& models, glm::vec3& eye, glm::vec3& look, glm::vec3& chase) const;
    // The cockpit view on or off: the seated body's head folds away while it is on (khy/FirstPersonBody.h), so the
    // camera at the cockpit eye is not inside it.
    void setCockpit(bool on);
    // The rigged thing ridden (0: none, or a vehicle.spawn vehicle).
    ModelModule::InstanceId rigThing() const { return m_thing; }
    // Gets off: removes the seated copy and lets go of the vehicle. Returns where to stand, beside the vehicle on its
    // right (the feet, at the seat's height less a metre: the walking body drops to the ground).
    glm::vec3 stop(ScriptModule& scripts, ModelModule& models);
    // True while sitting on a vehicle.
    bool riding() const { return m_vehicle != 0 || m_thing != 0; }
    // The seated copy of the body (0 when not riding).
    ModelModule::InstanceId body() const { return m_rider; }
    // The vehicle sat on (0 none).
    int vehicle() const { return m_vehicle; }
    // Where the seat is and the way it faces (flat, world), from the last update: a chase camera eases round behind it.
    glm::vec3 seatPosition() const { return m_lastSeat; }
    // The way the seat faces, flat, from the last update (the chase camera turns toward it).
    glm::vec3 seatAhead() const { return m_ahead; }
    bool drives = true; // the player's controls drive it (player.ride{drive = false}: a script drives it)

private:
    struct Seated; // the seated copy's rig and points, shared with its pose modifier
    int m_vehicle = 0;
    ModelModule::InstanceId m_thing = 0; // startRig: the rigged model ridden
    std::map<std::string, float> m_controls;
    ModelModule::InstanceId m_rider = 0;
    std::shared_ptr<Seated> m_seated;
    glm::vec3 m_lastSeat{0.0f}, m_right{-1.0f, 0.0f, 0.0f}, m_ahead{0.0f, 0.0f, 1.0f};
};

} // namespace khy
