# khy/TrailerMove.h

Trailer shots (G356): mark where the camera starts and where it ends, then play a smooth move between them with the UI hidden, for clean footage. The developer console's "trailer" drives it (DroneCameraModule): fly the drone (F4) to the first spot, "trailer a" (or Z while flying), to the second, "trailer b" (or X), then "trailer go 6" (or R): six seconds from a to b, eased in and out. Record it with KHY_VIDEO_RECORD (and KHY_FIXED_DT for even frames however slow the machine is). Pure logic: tests/test_dev_console.cpp.

- `struct TrailerMark`: One end of a trailer move: a camera position and where it looks.
- `static TrailerMark of(const Camera& c)`: A mark at that camera.
- `glm::vec3 forward() const`: Which way the mark looks.
- `void applyTo(Camera& c) const`: 
- `class TrailerMove`: A smooth camera move from mark a to mark b, for trailer shots (the trailer command).
- `bool ready() const`: True when both marks are set.
- `bool playing() const`: 
- `bool play(float overSeconds)`: Starts from a; false (and nothing changes) until both marks are set.
- `void stop()`: Stops the move where it is.
- `TrailerMark step(float dt)`: Advances; the camera for this frame. The move ends holding on b (playing() turns false).
- `float progress() const`: How far the move is, 0..1.
- `TrailerMark at(float t) const`: Eased in and out (smoothstep): no jolt at either end. The turn goes the short way round.
