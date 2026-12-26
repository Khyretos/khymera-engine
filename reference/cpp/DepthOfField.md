# khy/DepthOfField.h

Depth of field (ENG-F10 part 3): what is nearer or farther than the focus is blurred as a camera lens would, a circle of confusion per pixel from a thin lens. Off by default (graphics setting "depthOfField"); a game turns it on for a cinematic look or sets the focus itself.

- `struct DofSettings`: One gather at half resolution, no tiles: every pixel looks out to the largest circle, and each sample counts where its own circle reaches the pixel (scatter as gather). Near samples spread over sharper pixels behind them, far samples never over nearer ones, so in-focus edges keep no halo. Auto focus reads the depth at the middle of the screen on the GPU and follows it smoothly, with nothing read back.
- `float dofFocalLength(float fovY)`: The focal length (mm) that gives vertical field of view `fovY` (radians) on a 24 mm high sensor.
- `float dofCircle(float distance, float focus, float focalLengthMm, float fStop, float imageHeight, float maxRadius)`: The signed radius in pixels of the circle a point at `distance` (m) makes on an image `imageHeight` pixels high, with the lens focused at `focus` (m): negative nearer than the focus, positive farther, at most `maxRadius` either way.
- `float dofFollow(float current, float target, float speed, float dt)`: Auto focus one frame on: `current` moved toward `target` (m) at `speed` per second over `dt` seconds, evenly in log distance (as near as far); a `current` of 0 (nothing yet) jumps straight to `target`.
- `glm::vec2 dofTap(int index, int count)`: Sample `index` of `count` in the unit disc, as the gather uses them: golden-angle spiral, even by area, sorted from the middle out (engine/shaders/dof.glsl's dofTap).
