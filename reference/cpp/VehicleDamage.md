# khy/VehicleDamage.h

What a hit and the water do to a wheeled vehicle (G438; the idea of the racing demo's damage, games/racing README "Damage", made general and cheap: a handful of floats and a short dent list, no meshes). The physics side only needs `powerScale()` (RigidWorld::setVehiclePower) and `wheelGrip(i)` (setVehicleWheelGrip); a game draws the dents however it likes. vehicle.damage / vehicle.repair in Lua (docs/VEHICLES.md "Damage").

- `struct VehicleDamage`: What a hit and the water do to a wheeled vehicle (G438; the idea of the racing demo's damage, games/racing README "Damage", made general and cheap: a handful of floats and a short dent list, no meshes). The physics side only needs `powerScale()` (RigidWorld::setVehiclePower) and `wheelGrip(i)` (setVehicleWheelGrip); a game draws the dents however it likes. vehicle.damage / vehicle.repair in Lua (docs/VEHICLES.md "Damage").
- `struct Dent`: A dent: where it landed (body space), the way it was pushed, how deep (m).
- `struct Sample`: The last 0.12 s of horizontal velocity (a bike's wheel cast meets a wall without the chassis reporting a contact, so a crash is also read from how fast the vehicle was stopped or turned).
- `bool totalled() const`: out of health
- `float powerScale() const`: Half the engine at zero health (like the racing demo), none once drowned or totalled.
- `float wheelGrip(int wheel) const`: 1 = full grip, down to 0.5 for a bent wheel
- `bool damaged() const`: anything wrong with it
- `float hit(float speed, const glm::vec3& local, const glm::vec3& into, const std::vector<glm::vec3>& wheels)`: A hit at `speed` (m/s along the contact normal) on body-space `local`, pushing the body along `into`. `wheels` are the wheels' centres (body space) to bend the one the hit landed at. Returns the health lost.
- `float impactFromVelocity(const glm::vec3& velocity, float dt, glm::vec3& pushed)`: Feeds this frame's velocity; returns the size of a sudden change (m/s, 0 none) and the way it pushed the vehicle. The window is emptied on a hit, so one crash is read once.
- `void soak(float under, float dt)`: `under`: how deep the body's origin is under water (m, negative above it). Over the wade depth for kDrownTime the engine is flooded: no power until repaired. Dries out of the count when it climbs out.
- `void repair(float amount)`: Mends `amount` of health (1 = all). Wheels straighten twice as fast; full health clears the dents and the flooded engine.
