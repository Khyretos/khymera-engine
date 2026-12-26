# khy/KinematicDriver.h

Moves kinematic bodies by the PHYSICS step, not by the caller's frame (task 218-15). Header-only and backend-neutral: the Jolt backend uses it, and so should any other backend (docs/BACKEND-MODULE-GUIDE.md section 6).

- `class KinematicDriver`: Remembers each kinematic body's latest target and hands the backend a velocity before every physics step.
- `void set(uint32_t body, const glm::vec3& position, const glm::quat& rotation, float dt)`: The newest target wins (calls between two steps replace each other); `dt` is how long the caller wants to take to get there.
- `void forget(uint32_t body)`: Drops the body's target (it was removed or made dynamic).
- `void clear()`: Drops every target (the world was cleared).
- `bool empty() const`: True when no body has a target to reach.
- `void beforeStep(float stepDt, Move&& move, Stop&& stop)`: Called by the backend before a step of `stepDt`: for each body with a target, `move(body, position, rotation, time)` gets the target and the time to take (the step, or the part of the caller's dt that is left, never less than the step); a body whose target was reached earlier gets `stop(body)` once and is dropped.
