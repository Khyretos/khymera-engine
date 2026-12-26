# khy/TwoHandTool.h

A long tool held in two hands (a sledgehammer), carried and swung (games/kreative_destruction/docs/DECISIONS.md D-43, D-46; shared with every game since 2026-11-25).

- `struct TwoHandSwing`: The body turns with it, hips first: twist(lead) is how far the shoulders are turned at t + lead, so the pelvis can be posed a few hundredths of a second ahead of the chest (the proximal-to-distal sequence: pelvis peaks before the trunk, about 33 ms in elite pitching, Leenen et al. 2022).
- `struct Key`: One key pose of a swing: where the hands, chest and hips are at that moment.
- `void setCarryLift(float k, glm::vec3 away = glm::vec3(NAN))`: How high the tool is carried while walking (0 low, 1 high), and which way is away.
- `static Key held(glm::vec3 grip, glm::vec3 handle)`: Kees 2026-11-25 (reference pictures): how it is held depends on what the body does. Standing: upright by the shoulder (holdLow: low across the hips); walking: diagonal across the body, the lower hand at the other hip and the head up by the top hand's shoulder; running: diagonal and high, the head up in front of the shoulder; holdShoulder (the D-51 shoulder rest) is for first person, where the others fill the view. Top hand on the right; setSide mirrors them.
- `void setHold(float pace, bool firstPerson)`: Sets the carry from how fast the body moves (0 standing .. 1 walking .. 2 running) and the view.
- `void setSide(float s)`: Which side the swing comes from (-1 left, +1 right).
- `enum class Style`: Kees 2026-11-25 (reference pictures): the main swing is HORIZONTAL: upright, a wide stance, the back only a little forward, the hands wound up at the top hand's shoulder and the head coming round level; a low target is reached by bending the knees more than the back. The OVERHEAD swing (alt fire) takes the head up over the head and down onto the target, the back bowing forward at the hit.
- `struct StyleKeys`: The key poses of one swing style (side or overhead).
- `void setStyle(Style st)`: Side or overhead swing.
- `bool active() const`: True while a swing is running.
- `glm::vec3 handleFor(glm::vec3 face) const`: The handle's way at the hit for a face looking `face` (body space): across it, to the left, tilted up by contactTilt.
- `void aim(const glm::vec3& target, glm::vec3 face, float length, float faceOffset = 0.0f)`: `faceOffset`: how far the striking face is ahead of the handle's axis (half the head), so the face, not the handle's line, meets the target.
- `glm::vec3 lowChest() const`: Where the chest goes for a low (knee-height) blow.
- `float lowNow() const`: 0..1: how far into the low pose the body is now: in over the wind-up to the hit, out as the tool returns.
- `float lowAt(float when) const`: two-hand swing helper
- `glm::vec3 lowShift(float when) const`: Kees 2026-11-26: a hand socketed to an equipped item never moves on it, in any swing (no grip sliding down the handle; MotionVerifier's Socket check fails it). Both hands stay on their grips; the item follows them. How far the chest is moved down at a time for a low blow.
- `float hitSpeed() const`: The downswing's speed at the hit, degrees a second (it speeds up as 1 - x^2 over hitAt * 0.45 s).
- `float followThrough() const`: How long the follow-through takes in the air: it starts at hitSpeed() and slows evenly to a stop at followDegrees, so the head's speed doesn't jump at the hit (D-51).
- `void start(float swingSeconds, float hitSeconds)`: two-hand swing helper
- `void advance(float dt)`: Moves the swing on by dt seconds.
- `Key around(float deg, float when = -1.0f) const`: The contact pose turned `deg` about the swing axis (- = back into the wind-up).
- `static float smooth(float x)`: Smoothstep: eases 0..1 in and out.
- `static Key mix(const Key& a, const Key& b, float s)`: Between two poses: the tool's turn slerped (never through a flip), the grip and twist lerped.
- `Key backToCarry(const Key& from, float x, float when, bool roundFront = false) const`: Back to the carry: the hands go to the carry's place for the chest where it is then, so while the body is still coming up from a low blow they come back with it (the pose check: the right upper arm 2.7 cm into the trunk at swing 1.02 s, waist hit: the hands were pulled toward the upright chest's shoulder while the chest was still bowed).
- `Key at(float at) const`: The pose at time `at` (seconds into the swing; < 0 or past the end = carried).
- `Key now() const`: The swing's key pose now.
- `void plannedMotion(float when, float window, float gap, float& speed, float& accel) const`: D-51: the fastest the hands are meant to move round time `when` (within `window` s either side): metres a second and metres a second squared, body axes, the top hand at the grip and the lower hand `gap` m down the handle. What the motion verifier may call a twitch is motion faster than this plan (see verifyFrame).
- `float twistAhead(float lead) const`: The shoulders' turn `lead` seconds ahead (the hips lead the chest, the chest the arms).
