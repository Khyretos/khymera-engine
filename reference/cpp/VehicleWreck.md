# khy/VehicleWreck.h

A vehicle body that crashes like a car (task 200, step 2): its shell on a cage that bends like sheet metal (khy/VehicleCage.h) and its doors and bumpers bent loose and torn off (khy/VehicleParts.h), drawn on the vehicle's own body copy. vehicle.damage(id, {on = true, cage = true, parts = true}) in Lua (ScriptVehicles.cpp makes one per vehicle at its first hit); docs/VEHICLES.md "A cage that bends, doors and bumpers that come off".

- `class VehicleWreck`: One vehicle's crash body: its cage, its loose parts and the soup it is drawn with.
- `struct Options`: What it does; the cage and the parts can each be off.
- `struct Loose`: A part off its place: its body, hinge and drawn copy.
- `void hit(const glm::vec3& at, const glm::vec3& push, float depth)`: A dent `depth` m deep at `at` pushing along `push` (body space, metres; a khy::VehicleDamage dent). Taken on the next update().
- `void update(float dt, RigidWorld& world, ModelModule& models, RigidWorld::BodyId chassis, uint32_t bodyCopy)`: Takes the hits, steps the cage while it moves, draws the body on `bodyCopy` (only when it changed), hangs and tears parts and draws them where their bodies are. `chassis`: the vehicle's body in `world`.
- `void release(RigidWorld* world, ModelModule* models)`: Its loose parts' bodies, hinges and copies gone (before the vehicle goes, and on a repair).
- `void repair(RigidWorld* world, ModelModule* models, uint32_t bodyCopy)`: As made again: the cage unbent, every part back on, the body drawn as its model (`bodyCopy`'s deformation cleared).
- `const std::vector<VehiclePart>& parts() const`: its doors and bumpers
- `const std::vector<Loose>& loose() const`: the ones hanging or off
- `const char* solverName() const`: "femfx", "springs" or "none"
- `const std::string& solverWhy() const`: why FEMFX was not used, when it was asked for
- `size_t triangles() const`: the drawn shell's
- `size_t cageCorners() const`: the cage's (0: no cage)
- `bool moving() const`: the cage is still settling
