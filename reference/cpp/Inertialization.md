# khy/Inertialization.h

Inertialization: switch animations at once, and let the old motion die out on its own (task 121).

- `class PoseInertializer`: Pure CPU, deterministic, about a hundred floating point operations per bone and frame, no allocations after the first frame.
- `void transition()`: The next apply() starts a new transition: the offset becomes the difference between the last output and that frame's new pose, and its velocity the last output's velocity minus the new pose's. A transition during a transition starts from where the body is.
- `void seed(const Pose& lastShown)`: The pose shown last frame, for an inertializer that hasn't followed the poses so far (the first switch of a player): with it the first switch is covered too. Ignored once apply() has run.
- `void apply(Pose& pose, float dt)`: `pose`: this frame's pose from the animation (the new state only). On return: that pose plus the decaying offset. `dt` in seconds.
- `void reset()`: Forget everything (a teleport, a respawn): the next pose shows as it is.
- `bool active() const`: An offset is still showing (any bone further than a hundredth of a degree or a tenth of a millimetre from the pose).
- `float largestOffsetDegrees() const`: The largest rotation offset now, in degrees (tools, tests).
