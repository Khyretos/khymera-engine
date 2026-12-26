# khy/ScriptWater.h

ScriptWater: lakes, ponds and pools scripts make with water.* (ENG-F30, docs/SCRIPTING.md): a patch of Gerstner waves (khy::OceanWaves, the same waves as the open sea) at a level, drawn over a square, with height and depth queries for floating things and swimmers. And rivers (ENG-F87): a ribbon of the same water along a path (terrain.river's), its surface following the bed downhill, ripples instead of waves.

- `class ScriptWater`: Lakes, ponds and pools that scripts make with water.*.
- `struct Lake`: One lake: its id, owner script, centre and size.
- `bool river() const`: True when the lake is a river.
- `void bind(ScriptVM& vm)`: Adds the water.* functions to a script.
- `void setGround(Level ground)`: Sets the function that gives the ground height.
- `void setOnWater(WaterAdded added)`: Sets what is called when water is added.
- `void update(float dt)`: Time moves on; rivers follow the player's flow setting (Lighting::water.flow).
- `void setFlowSetting(float scale)`: The player's river flow setting (graphics.waterFlow, 0 still .. 2 twice): read from the app's lighting each update; set here without one (tests).
- `float flowSetting() const`: (see setFlowSetting)
- `void render(const RenderContext& ctx)`: draws every lake and river
- `void release(const std::string& source)`: takes away the water that script made
- `int addRiver(const std::vector<glm::vec3>& path, float width, float flow, const std::string& owner)`: A river from C++ as water.river makes one (G781 step 4: the editor's stream paths): `path` at the water's height (smoothed here), `width` of the water in metres, `flow` m/s; `owner` is what release() takes it away by. Returns its id, 0 when there are already kMaxLakes or the path has fewer than two points.
- `void clear()`: takes away all of it
- `bool height(const glm::vec2& xz, float& out) const`: The water's surface at (x, z) now, if a lake or river covers it, or the sea (everywhere else).
- `const std::vector<std::unique_ptr<Lake>>& lakes() const`: every lake and river
- `float time() const`: seconds update() has moved on
- `static std::vector<glm::vec3> smoothRiver(const std::vector<glm::vec3>& path)`: A river's path as drawn: corners rounded off the grid's cell steps (ends kept), heights never climbing downstream.
- `static void riverSurface(const std::vector<glm::vec3>& path, float halfWidth, std::vector<glm::vec3>& positions, std::vector<uint32_t>& indices, std::vector<glm::vec2>* velocity = nullptr, float flow = 0.0f, int across =`: Its surface: five vertices across at each path point, `halfWidth` to each side, y the path's height (the shader adds the ripples). With `velocity`, also how fast the water moves at each vertex (riverFlow). `across` vertices across (2 or more; the drawn river uses kRiverAcross).
- `static float riverFoam(const glm::vec3& before, const glm::vec3& here, const glm::vec3& after, float across, float flow)`: How much extra foam a river point gets (0..1): on the outside of a bend, by how sharply it turns, and where the water runs fast (rapids). `across` -1..1 as riverFlow's.
- `static bool riverLevel(const std::vector<glm::vec3>& path, float halfWidth, const glm::vec2& xz, float& out, glm::vec2* velocity = nullptr, float flow = 0.0f)`: The river's surface height at (x, z) without ripples, if (x, z) is within halfWidth of its path; with `velocity`, the water's speed there.
- `static glm::vec2 riverFlow(const glm::vec3& a, const glm::vec3& b, float across, float flow)`: The water's velocity (x, z in m/s) on segment a->b, `across` from the middle (-1 one bank, 1 the other): `flow` along it, up to 2.5 times that down a steep stretch, 40% slower at the banks.
- `struct FlowBlend`: The two flow layers to blend and the weight of the first.
- `static FlowBlend flowBlend(float time)`: The flow blend at a time.
