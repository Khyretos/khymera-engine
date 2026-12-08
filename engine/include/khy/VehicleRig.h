#pragma once
// A vehicle's rig at play (KD gap 3, Kees 2026-12-06: drive the boom lift, road roller, skid loader and excavator from
// the seat, sticks in the hands): what khy/Interactions.h Vehicle says, run each frame from the game's input axes. The
// sticks and levers follow their inputs (eased, as a hand moves one); the arm joints turn while their input is held,
// kept to their limits (a drill head spins on); tank drive turns the two tracks' inputs into speed and turn, car drive
// a throttle and a steer. The result is an object key (khy/ObjectPose.h poseObject moves the parts, each after the part
// it hangs from) and the speed and turn for the game's body. Pure data, no GPU; tests/test_vehicle_rig.cpp.
//
// How other engines do it: Unity's articulation bodies and Unreal's Chaos vehicle both keep the joint targets apart from
// the drive and let the input layer name the axes; here the axes are the game's own names, bound in the editor.

#include "khy/Interactions.h"

#include <map>
#include <string>
#include <vector>

namespace khy::vehicle {

// One frame's answer.
struct RigState {
    std::map<std::string, float> controls; // control name -> its deflection now, -1..1
    std::map<std::string, float> joints;   // joint name -> degrees now
    float speed = 0.0f;                    // m/s forward (model +z)
    float turn = 0.0f;                     // degrees a second, + turning right (toward +x)
};

// One vehicle driven: inputs in, sticks, joint angles, speed and turn out (step), with the parts' angles as an object
// key for posing (key).
class Rig {
public:
    // A rig for that vehicle, at rest.
    explicit Rig(interact::Vehicle vehicle);
    // One step: `inputs` the game's axes now (-1..1, a missing one is 0), `dt` seconds.
    void step(const std::map<std::string, float>& inputs, float dt);
    // The rig's state after the last step.
    const RigState& state() const { return m_state; }
    // The vehicle it drives.
    const interact::Vehicle& vehicle() const { return m_vehicle; }
    // The parts' angles as an object key for poseObject / partOf: each control's lever and each joint's part.
    interact::ObjectKey key() const;
    // Sets a joint straight to `degrees` (kept to its limits): a saved game, an editor preview.
    void setJoint(const std::string& name, float degrees);
    // How fast a stick follows its input: the fraction of the way it goes in a tenth of a second (1: at once).
    float stickFollow = 0.8f;

private:
    interact::Vehicle m_vehicle;
    RigState m_state;
};

// Tank drive: each track's input (-1..1) to the body's speed (their mean x maxSpeed) and turn (their half difference x
// turnRate: the left track ahead of the right turns it right).
void tankDrive(float left, float right, float maxSpeed, float turnRate, float& speed, float& turn);

} // namespace khy::vehicle
