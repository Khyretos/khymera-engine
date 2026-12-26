# khy/CameraRig.h

Learned from, written anew (nothing copied): Catmull, Rom 1974, "A Class of Local Interpolating Splines" (Computer Aided Geometric Design, Academic Press): the Catmull-Rom spline for camera paths and hair curves.

- `class CameraRig`: Gameplay cameras, the way the big engines structure them: FirstPerson  - eyes at the character's head. ThirdPerson  - Unreal's SpringArm: a boom from a pivot above the character, over-the-shoulder offset, position lag; when something is between the pivot and the camera the arm shortens instantly (never see through walls) and grows back smoothly. Orbit        - around a point, for inspecting and editors. Cinematic    - a smooth path through keyframes (Catmull-Rom), like a Cinemachine dolly track. Pure CPU; collision comes in as a function (RigidWorld::raycast in the engine, a lambda in tests). One rig per viewport/player.
- `enum class Mode : uint8_t`: From the eyes, over the shoulder, round a point, or along a keyed path.
- `struct Settings`: How the camera behaves: eye height, distances and speeds.
- `struct Keyframe`: One camera key: a position, a target and a time.
- `void addLook(float yawDegrees, float pitchDegrees)`: Turns the camera by these degrees.
- `glm::vec3 forward() const`: Horizontal directions for movement input relative to the view.
- `glm::vec3 right() const`: (horizontal, as forward)
- `glm::vec3 viewDirection() const`: where the camera looks, pitch included
- `void setCinematic(std::vector<Keyframe> keys, bool loop)`: Plays a camera path from keys, once or on a loop.
- `void update(float dt, const glm::vec3& focus, const RayFn& ray, Camera& out)`: Moves the camera; `focus` = the character's feet (or the orbit point).
- `float currentArmLength() const`: the boom now (m), shortened where a wall is in the way
- `float aimAmount() const`: how far in the aim is: 0 not aiming .. 1 fully
- `Cutout cutout() const`: this frame's circle (see above)
- `static float clearArm(const glm::vec3& pivot, const glm::vec3& back, float length, float radius, int rays, const RayFn& ray)`: How far along `back` (unit) from `pivot` a camera can sit, up to `length`, staying `radius` off anything `ray` hits: one ray down the middle and `rays` more round it (thin poles, cracks between loose pieces). The third person arm uses it; so does Lua camera.clear for held shots.
