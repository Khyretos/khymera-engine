# khy/CameraDirector.h

Credit: see khy/CameraRig.h. Cutscene cameras (GAPS F27): a director that takes the camera away from gameplay for a while and gives it back smoothly.

- `class CameraDirector`: Takes the camera from the game for a cutscene.
- `struct Shot`: One camera shot: where it is and where it looks.
- `struct PathOptions`: How a path is flown: loop and hold.
- `void play(std::vector<Shot> shots, const PathOptions& options)`: Shots are sorted by time and shifted so the first is at 0. A single shot is the same as hold().
- `void hold(const Shot& shot, float blendIn = 0.5f)`: Holds one shot (blending in over `blendIn` seconds) until release().
- `void release(float blendOut = 0.5f)`: Back to gameplay over `blendOut` seconds (0 = cut). Nothing if idle.
- `void stop()`: Gameplay at once, the shake too.
- `void shake(float strength, float seconds)`: strength: 0..1 (1 = a big explosion next to the player); stacks up to 1.
- `void kick(const glm::vec3& away, float degrees, float seconds, float fovDegrees = 0.0f)`: A jolt (a hit's recoil): the view turns `degrees` toward `away` (world; the part of it across the view counts), fast out and eased back over `seconds`, the field of view `fovDegrees` wider at the peak. A new kick replaces a weaker one still running. Nothing under Reduce motion.
- `bool kicking() const`: True while a camera kick (kick()) is still playing.
- `static float kickEnvelope(float t)`: 0..1: how far the running kick is out (0 at its start and end, 1 at its peak).
- `bool directing() const`: The camera is the director's (a path, a hold, or blending out of one).
- `bool playing() const`: a path is running
- `bool shaking() const`: a shake is running
- `float duration() const`: the path's length (s)
- `float time() const`: seconds into it
- `struct Result`: What the director did this frame.
- `Result update(float dt, Camera& camera)`: Moves the camera forward by dt seconds.
- `static Shot sample(const std::vector<Shot>& shots, float time)`: Where a path is at `time` (clamped), for tools and tests.
