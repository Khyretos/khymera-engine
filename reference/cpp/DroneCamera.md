# khy/DroneCamera.h

Learned from, written anew (nothing copied): Fiedler 2004, "Fix Your Timestep!" (https://gafferongames.com/post/fix_your_timestep/).

- `class DroneCamera`: Yaw 0 looks along -z (north), 90 degrees along +x, as editor::FlyCamera. Pure logic, no window: unit-tested (tests/test_drone_camera.cpp); khy::DroneCameraModule feeds it the keyboard, mouse and controller.
- `struct Settings`: Every number a player or a demo may want to tune (the module's panel shows them).
- `struct Input`: Each frame's input. Sticks and keys are -1..1, already dead-zoned.
- `static DroneCamera from(const Camera& c)`: Starts where `c` is, looking where it looks, standing still.
- `void placeAt(const Camera& c)`: the same as from(), on this drone (its settings kept)
- `glm::vec3 forward() const`: where it looks
- `glm::vec3 right() const`: level
- `glm::vec3 flatForward() const`: where it looks, level
- `void update(float dt, const Input& in, const GroundFn& ground = {}, float viewHeightPixels = 0.0f)`: One frame. `viewHeightPixels`: for panning by pixels (0 = no pan).
- `void applyTo(Camera& c) const`: Writes position, target (ahead) and the field of view; planes stay as they are.
- `float speedNow() const`: The speed now, metres a second (tests, the panel).
- `const glm::vec3& velocity() const`: m/s, world
- `float heightOverGround() const`: Height over the ground under it at the last update (or over y = 0 without a ground).
- `void stop()`: Stops at once (a new place, a cut).
- `static float follow(float dt, float tau)`: The lag's step: the share of the gap closed in `dt` with time constant `tau` (0 = all of it).
