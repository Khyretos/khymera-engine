# khy/GunAim.h

A held gun that shoots where it points, and points where you aim (task 188, Kees 2026-11-15: "it shoots, but it goes into another direction"). Two things went wrong in every demo: the barrel pointed where the arm clip or the hand put it, while the bullet went from the muzzle to the crosshair: the shot left at an angle to the gun; from the hip, the first shot left the same frame the trigger was pulled, before the arms had brought the gun up and the body had turned to the aim: it came out sideways. So: turn the gun about its grip until the barrel is on the line to the aim point (pointGunAt: the hands follow it through the arm IK), and hold a shot until the barrel is on that line (ShotGate), a fifth of a second at most. Shared by khy_demo's guns and the destruction demo's.

- `glm::vec3 barrelDirection(const glm::mat4& gun, const glm::vec3& forwardLocal)`: The barrel's direction in the world (the gun's frame may carry a scale).
- `float barrelOffTarget(const glm::mat4& gun, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal, const glm::vec3& target)`: Degrees between the barrel and the line from its muzzle to `target` (0: a shot along the barrel lands on the target). 0 when the target is right at the muzzle.
- `glm::mat4 pointGunAt(const glm::mat4& gun, const glm::vec3& pivotLocal, const glm::vec3& muzzleLocal, const glm::vec3& forwardLocal, const glm::vec3& target, float weight, float maxTurnDegrees = 35.0f)`: The gun turned about `pivotLocal` (the grip: the hand stays on it) so the barrel points at `target`, `weight` of the way (0: as held, 1: on the line). The turn is the shortest one, at most `maxTurnDegrees` (a target behind the shooter is not reached by twisting the wrist round).
- `class ShotGate`: A shot that waits for the gun to be on target. request() when the trigger is pulled; update() each frame with how far off the barrel is; it says true once, the frame the shot should leave: when the barrel is within onLineDegrees, or after maxWait (a gun that can't line up, up against a wall, still fires).
- `struct Settings`: 
- `void request()`: Asks to shoot.
- `void cancel()`: Cancels the shot.
- `bool waiting() const`: True while the shot waits for the gun to point right.
- `float waited() const`: How long it has waited.
- `bool update(float dt, float offDegrees)`: Moves it forward; true when the shot should fire.
- `float lastWait() const`: s the last shot waited (a log, the tests)
