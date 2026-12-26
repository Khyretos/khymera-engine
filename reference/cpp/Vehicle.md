# khy/Vehicle.h

Wheeled vehicles on Jolt's vehicle physics (JPH::VehicleConstraint with a WheeledVehicleController: ray-less cylinder casts per wheel, spring and damper suspension, tyre friction curves over slip, an engine with a torque curve, a gearbox, differentials with limited slip and anti-roll bars). RigidWorld::addVehicle makes one; see docs/VEHICLES.md.

- `struct VehicleWheelDesc`: One wheel: where its suspension is, its size and whether it steers or drives.
- `struct VehicleDesc`: A vehicle: its chassis, wheels, engine and gearbox.
- `struct Box`: Or, when `boxes` has entries (and `hull` has none), the chassis is these boxes together (body space): a shape no single box or hull can be, such as a pickup's cab with an open load bed behind it that a load lies in.
- `struct VehicleInput`: What the driver does: throttle, brake, steering and handbrake.
- `struct VehicleWheelState`: One wheel's state: where it is and how it turns.
- `struct VehicleState`: The vehicle's state: speed, revs, gear and wheels.
- `struct VehicleRiderPoints`: Where a rider's body goes on a vehicle now (world): the hips' seat (its turn too) and, when the vehicle says where, the hands on the handlebar or wheel and the feet on the pegs or pedals. 0 is the left, 1 the right.
