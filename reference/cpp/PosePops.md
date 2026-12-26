# khy/PosePops.h

Finds pose pops: a bone that turns further in one frame than a body can (an arm that flips round, a knee that snaps the other way). Task 121 starts here: the arm flips Kees sees can come from retargeting, from an IK pole that changes side or from a joint limit, and a log of the bone, the frame and what was playing says which, instead of a guess.

- `class PosePopDetector`: Pure CPU, one quaternion product per bone and frame.
- `struct Settings`: What counts as a pop (see above).
- `struct Pop`: One pop: the frame, the bone and the degrees it turned.
- `Settings& settings()`: The settings, to change.
- `void note(std::string context)`: What is playing, said by the caller before feed(); kept with each pop.
- `int feed(const Pose& pose, float dt, const Pose* clip = nullptr)`: This frame's pose (local, as the Animator makes it) after every layer and IK. Returns the number of bones that popped this frame. `clip`: the same frame straight from the animation, before IK and the other layers: a pop it has too is marked inClip (the clip's own key frames, or its retargeting), one it hasn't was made after it.
- `void skipNext()`: A jump on purpose (a teleport, a respawn): the next frame isn't compared.
- `const std::vector<Pop>& pops() const`: all so far (the last 256)
- `uint64_t popCount() const`: every pop so far (pops() keeps only the last 256)
- `uint64_t addedCount() const`: pops the clip didn't have (with feed's `clip`)
- `uint64_t frames() const`: frames fed
- `double seconds() const`: their dt added up
- `double popsPerMinute() const`: Pops per minute of what was fed (0 before a second has gone by).
- `void clear()`: forgets every pop and frame (the settings stay)
