# khy/modules/PhysicsBridgeModule.h

FEMFX <-> Jolt (issue #7, khy/PhysicsBridge.h, docs/PHYSICS_BRIDGE.md): add it next to PhysicsModule and RigidBodyModule and FEMFX pieces land on crates and walls, bounce off the character, and push the crates they hit. Each fixed step FEMFX steps first (RigidBodyModule's optional dependency); the pushes it measured go into the Jolt bodies just before Jolt steps (RigidBodyModule::addBeforeStep), so they act in the same step; then the Jolt bodies and characters near moving pieces are mirrored into FEMFX as boxes for its next step. Pieces that are asleep have no boxes (FEMFX keeps pieces that touch a rigid body awake), unless a Jolt body moves into them.

- `class PhysicsBridgeModule : public Module`: Rubble (issue #31): small pieces broken off a breakable are handed to Jolt as convex rigid bodies once their break has played out (PhysicsModule::convertToRubble). PhysicsModule keeps drawing them where Jolt moves them. A few per step, so a shattering pane doesn't spike.
- `void ignore(RigidWorld::BodyId body)`: A Jolt body FEMFX should not see (one that duplicates a FEMFX object, like a support block that exists in both worlds).
- `size_t boxesLastStep() const`: How many boxes it handled in the last step.
- `size_t rubbleBodies() const`: How many rubble bodies there are.
- `size_t rubbleHandedOff() const`: How many pieces went over to the rigid world.
- `RigidWorld::BodyId rubbleBody(uint32_t piece) const`: The Jolt body a handed-off piece became (kNoBody if it isn't rubble).
- `size_t pushesLastStep() const`: FEMFX pushes given to Jolt bodies in the last step
