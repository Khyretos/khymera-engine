# khy/BreakablePin.h

Credit: original (written here for CB TASKS 1.28/1.29; no outside source). A point pinned to one piece of a breakable (CB TASKS 1.28/1.29: a C4 stuck to a wall rides the piece it is on when the wall cracks and that piece falls or flies). The pin keeps where it sits in the piece's own space, so it follows the piece through every split; a piece cut again by real fracture (RigidBreakables::Options::fracture) is found again as the nearest piece still there. Lua: breakable.pin / breakable.pinned / breakable.unpin (ScriptBreakables.cpp).

- `struct BreakablePin`: A pinned point: which piece it is on and where in that piece (fill it with pinBreakable).
- `struct PinPose`: Where a pin is this frame (followPin).
- `bool pinBreakable(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& normal, BreakablePin& out)`: Pins `point` (world, on or near the piece) with its surface `normal` to the piece of a breakable that `body` is. False when no breakable owns `body`.
- `bool pinBreakableNear(const RigidBreakables& rb, const glm::vec3& point, const glm::vec3& normal, float reach, BreakablePin& out)`: Pins `point` to the nearest breakable piece within `reach` m of it (any body: standing or loose). False when there is none.
- `PinPose followPin(const RigidBreakables& rb, BreakablePin& pin)`: Where the pin is now. Call it once a frame (or step): it keeps up with splits and re-cuts.
- `void bindBreakablePins(ScriptVM& vm, const RigidBreakables& rb)`: Lua (called from ScriptBreakables::bind): breakable.pin(pos [, normal [, reach = 0.3]]) -> pin, or nil when no breakable piece is within reach breakable.pinned(pin) -> pos, normal, loose, gone (nil when unpinned) breakable.unpin(pin)
