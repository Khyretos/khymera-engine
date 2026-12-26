# khy/GrassField.h

A field of grass drawn blade by blade (shaders/grass.vert, grass.frag), the way Ghost of Tsushima's grass is made (Eric Wohllaib, "Procedural Grass in Ghost of Tsushima", GDC 2021; learned from, written anew): every blade is a short curve (a cubic Bezier from its root, bent and tilted), the blades stand in clumps (Voronoi cells: one clump's blades share a height, a colour and lean toward its middle), the wind bends them as it passes, and far away fewer, wider blades stand in for many. Here the blades are built on the CPU per square chunk round the camera (once, kept while near) and shaped in the vertex shader, so it runs on every backend (no compute). Optional: nothing is drawn until a game asks (Lua terrain.blades).

- `struct GrassGround`: Where blades grow comes from `ground`: given a world (x, z) it answers the ground's height and normal there and how much grass grows (0 none .. 1 full: the grass layer's paint, no holes, no water, not too steep).
- `struct GrassSettings`: What a field looks like and how far it reaches. Lengths in metres, colours linear 0..1.
- `class GrassField`: One field. Build chunks round the camera with update(), draw with render() inside the scene pass.
- `void setSettings(const GrassSettings& s)`: The look and reach (chunks are built again when what they hold changed).
- `const GrassSettings& settings() const`: The field's settings (setSettings).
- `void groundChanged(const glm::vec2& lo, const glm::vec2& hi)`: The ground changed under these world rectangles (a brush, paint, water): their chunks are built again.
- `void setWind(const glm::vec3& velocity)`: The wind (world direction x z and speed m/s) and the time in seconds, from the game's foliage wind.
- `void setPushers(const std::vector<glm::vec4>& centreRadius)`: Replaces the pushing spheres; an empty list lets the blades stand.
- `void update(const glm::vec3& camera, float dt, int perFrame = 4)`: Builds the chunks the camera needs now (at most `perFrame` new ones), drops far ones.
- `void render(const RenderContext& ctx)`: Draws the built chunks; call inside the scene pass.
- `size_t chunks() const`: How many chunks are built now.
- `size_t blades() const`: in all built chunks
- `size_t drawnBlades() const`: in the chunks drawn last frame
- `struct Blade`: The blades a chunk would hold at level-of-detail `lod` (every one kept with share 1 / 2^lod): world roots, used by tests and by the shader's CPU mirror. Each blade: root, its hash 0..1 (kept while hash < keep share).
- `std::vector<Blade> bladesIn(int cx, int cz, int lod) const`: The blades of chunk (cx, cz) of this field at that level of detail.
- `static std::vector<Blade> bladesIn(const GrassSettings& s, const Ground& ground, int cx, int cz, int lod)`: The same for given settings and ground, without a built field.
- `static float keepAt(const GrassSettings& s, float distance)`: The share of blades kept at `distance` from the camera (1 near, falling to 1/16 at the radius).
