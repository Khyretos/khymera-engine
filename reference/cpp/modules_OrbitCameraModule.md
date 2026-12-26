# khy/modules/OrbitCameraModule.h

A generic mouse-driven orbit camera: left-drag to orbit, right-drag to pan, scroll to zoom, plus an "auto-orbit" toggle. On touch screens two fingers turn the view (drag), zoom (pinch) and spin it (twist); one finger stays the game's (SDL delivers it as the mouse). Gamepads go through nudge(). Lives in the engine core (not app/) because essentially every 3D demo wants some version of this — it's a building block, not example content.

- `class OrbitCameraModule : public Module, public ISettingsListener`: Writes directly into Application::camera() every frame; doesn't own or render anything itself, so it has no init()/render() to speak of.
- `void setAutoOrbit(bool enabled, float degreesPerSecond = 20.0f)`: Turns the automatic orbit on or off, at a speed in degrees per second.
- `enum class Controls : uint8_t`: Viewer (default): left-drag orbit, right-drag pan, scroll zoom. Editor: left click is free for the tool (select/place), so orbit is right-drag, pan is middle-drag, and WASD moves the target across the ground (Shift = faster, Q/E = down/up), scaled by distance.
- `void setControls(Controls c)`: Picks the Viewer or Editor mouse layout (see Controls).
- `void setDistanceLimits(float minDistance, float maxDistance)`: How close and how far zooming may go.
- `float minDistance() const`: The closest zoom.
- `float maxDistance() const`: The furthest zoom.
- `void setPitchLimits(float minPitch, float maxPitch)`: Radians; negative looks down. E.g. (-1.45, -0.12) keeps the view above the ground and never quite level (a toy box, not a flight).
- `void setTarget(const glm::vec3& target)`: Follow something (the view angles and distance stay the user's).
- `glm::vec3 target() const`: The point the camera looks at.
- `void setView(const glm::vec3& target, float distance, float pitch, float yaw)`: Jump to a view (e.g. when a demo switches scenes). Angles in radians.
- `float distance() const`: The distance from the target.
- `float pitch() const`: The pitch in radians (negative looks down).
- `float yaw() const`: The yaw in radians.
- `void nudge(float yawRadians, float pitchRadians, float zoomFactor = 1.0f)`: Turn (radians) and zoom (factor on the distance, < 1 = closer) from anything that isn't the mouse: a gamepad's right stick, a script.
- `void setTouchGestures(bool enabled)`: Two-finger turning and zooming on or off (a game can claim a gesture for its own UI, e.g. the sandbox's node graph).
- `void setPadControls(bool enabled)`: A controller turns and zooms the view (needs an InputModule): camera.orbit is the right stick, camera.zoom the d-pad up (closer) and down (further). Both are "game" context actions, so they rest while a menu or khy::DemoPanelModule has the controller; rebind them like any other. Off by default: games that already read the right stick for something else keep it.
- `bool padControls() const`: Whether pad controls are on.
- `void setPadPan(bool enabled)`: With pad controls: the left stick also moves the point the camera looks at across the ground (camera.pan), for demos where the stick isn't driving anything else and the player aims with the middle of the screen (khy::DemoPanelModule::setPadCrosshair).
- `void setWalkControls(bool enabled)`: The shared demo controls (khy/DemoControls.h, set by khy::DemoControlsModule): "move" (WASD, left stick) moves the point the camera looks at across the ground, "sprint" (Shift, a left-stick click) hurries it, "look.rate" (right stick) turns, "camera.closer" (d-pad up/down) and the wheel zoom. The mouse turns with a right-drag and pans with a middle-drag, so a left click stays the demo's main action. Replaces the pad controls above.
- `bool walkControls() const`: Whether walk controls are on.
- `void setWalkMoves(bool enabled)`: With walk controls: whether "move" moves the view (on by default). Off for a demo where the stick walks a character the camera follows.
- `bool walkMoves() const`: Whether "move" moves the view.
- `const TouchGestures& touches() const`: The two-finger gesture tracker (fingers down, pinch, twist).
