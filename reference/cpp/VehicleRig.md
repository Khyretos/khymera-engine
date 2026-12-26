# khy/VehicleRig.h

A vehicle's rig at play (KD gap 3, Kees 2026-12-06: drive the boom lift, road roller, skid loader and excavator from the seat, sticks in the hands): what khy/Interactions.h Vehicle says, run each frame from the game's input axes. The sticks and levers follow their inputs (eased, as a hand moves one); the arm joints turn while their input is held, kept to their limits (a drill head spins on); tank drive turns the two tracks' inputs into speed and turn, car drive a throttle and a steer. The result is an object key (khy/ObjectPose.h poseObject moves the parts, each after the part it hangs from) and the speed and turn for the game's body. Pure data, no GPU; tests/test_vehicle_rig.cpp.

- `struct RigState`: One frame's answer.
- `class Rig`: One vehicle driven: inputs in, sticks, joint angles, speed and turn out (step), with the parts' angles as an object key for posing (key).
- `void step(const std::map<std::string, float>& inputs, float dt)`: One step: `inputs` the game's axes now (-1..1, a missing one is 0), `dt` seconds.
- `const RigState& state() const`: The rig's state after the last step.
- `const interact::Vehicle& vehicle() const`: The vehicle it drives.
- `interact::ObjectKey key() const`: The parts' angles as an object key for poseObject / partOf: each control's lever and each joint's part.
- `void setJoint(const std::string& name, float degrees)`: Sets a joint straight to `degrees` (kept to its limits): a saved game, an editor preview.
- `void tankDrive(float left, float right, float maxSpeed, float turnRate, float& speed, float& turn)`: Tank drive: each track's input (-1..1) to the body's speed (their mean x maxSpeed) and turn (their half difference x turnRate: the left track ahead of the right turns it right).
