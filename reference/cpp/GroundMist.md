# khy/GroundMist.h

Ground mist that moves out of the way (docs/RENDERING_PRINCIPLES.md "Ground mist"): a low layer of fog that parts round whoever walks or swings through it, curls behind them and slowly flows back.

- `struct GroundMistSettings`: Drawing: per pixel, along each view ray, exactly (lighting_ubo.glsl). It used to live in the volumetric fog grid, whose depth slices cut the thin layer into rings round the camera when seen from above.
- `class GroundMist`: Low mist that moves out of the way of things.
- `const GroundMistSettings& settings() const`: The settings.
- `void configure(const GroundMistSettings& settings)`: New numbers. A new `size` starts the map again from the resting pattern.
- `void setGround(std::function<float(float x, float z)> ground)`: The ground under the mist (world x, z -> y), for hills. Read for each cell as it comes into the map; without one the ground is baseHeight.
- `void follow(const glm::vec3& focus)`: Keeps the map centred on `focus` (the camera or the player): it moves in whole cells, so mist never swims as the focus moves.
- `void push(const glm::vec3& position, float radius, const glm::vec3& velocity = glm::vec3(0.0f))`: Something moves through the mist this frame: a ball of `radius` metres at `position`, moving at `velocity` (m/s). It shoves the mist outwards and along with it. Above the mist's top it does nothing. Call it every frame for as long as the thing is there.
- `void gust(const glm::vec3& origin, const glm::vec3& direction, float strength, float radius, float spread = 0.5f)`: A burst of air: from `origin` along `direction` (zero = all ways out, a blast), `strength` metres per second where it starts, reaching `radius` metres, fanning out by `spread` (0 = a narrow jet, 1 = a half circle). Once: an axe swing, a throw, a landing, an explosion. Mist in its way is thrown aside, piles up at its edge and rolls back. Above the mist's top it does nothing.
- `void setWind(const glm::vec2& wind)`: The wind (m/s along x and z), usually the weather's (Application passes it each frame). The mist feels a change of wind over a moment (heaviness: 0.6 s at 1), not at once; the first wind it gets before it has stepped is felt at once.
- `glm::vec2 wind() const`: The wind.
- `glm::vec2 windFelt() const`: The wind the mist is moving with now (catching up with wind()).
- `glm::vec2 driftVelocity() const`: Metres per second the whole mist drifts now: the felt wind's share plus the creep.
- `glm::vec2 driftOffset() const`: How far the resting pattern has drifted since the start (metres, x and z), and how far its rolling has turned: the GPU works the pattern out from these.
- `float rollPhase() const`: how far the rolling has turned (radians), with driftOffset
- `glm::vec2 changeOffset() const`: The change grid drifts with the wind: cells() hold the change at the map's cells moved by this many metres (0 .. one cell along x and z). The ground stays on the map's cells.
- `float rollReach() const`: How far the rolling moves the pattern, in metres (turbulence and the wind).
- `void update(float dt)`: Advances by dt seconds, in fixed 1/60 s steps (at most 4 a call: a long hitch slows the mist rather than stalling the game).
- `struct Cell`: The map: size * size cells, row by row along +x, rows along +z, each (the change from the resting pattern: -1 = all of it pushed away, +1 = a bank as thick again; ground y). Cell (0, 0)'s corner is at origin(). The mist drawn there is restAt + change (mistAt).
- `const std::vector<Cell>& cells() const`: The mist cells.
- `glm::vec2 origin() const`: world x, z
- `float cellSize() const`: metres per map cell
- `float mistAt(float x, float z) const`: The mist at a world point, 0..1 (0 outside the map): for gameplay ("is the player hidden?") and tests.
- `float groundUnder(float x, float z) const`: The ground the mist lies on at a world point (baseHeight outside the map): with mistAt and thickness, "is their head above the mist?".
- `float restAt(float x, float z) const`: The resting pattern there at the current time, 0..1 (drifting with the wind and rolling; lighting_ubo.glsl's groundMistRest is the same formula).
- `glm::vec2 stirAt(float x, float z) const`: How much the air is moving there (m/s, x and z) from pushes and gusts, wind not included.
- `float disturbance() const`: Sum of how much mist was moved from its rest over the map (cells: |change| summed), for tests and the demo's log: "how much did that swing move?".
- `float seeThrough(const glm::vec3& ro, const glm::vec3& rd, float dist, float amount = 1.0f, int steps = 0) const`: How much of what lies `dist` metres along the view ray (ro, rd normalised; dist < 0: the sky) gets through the mist, 0..1: the CPU copy of lighting_ubo.glsl groundMistAlong's light path (the same slab, drawSteps even steps, the exact average up and down each step). `steps` > 0 takes that many instead, for a reference. `amount` is the player's setting.
- `glm::vec2 drawnAt(float x, float z) const`: (mist, ground) at a world point as the shader reads it: blended between the four nearest drawn cells (drawDetail per map cell), each the resting pattern plus the change there, faded out over the map's last four cells. Ground is -1e6 off the drawn grid.
- `uint32_t drawnSize() const`: The drawn grid (what ground_mist_bake.comp writes): cells per side, and (mist, ground) at a drawn cell's middle, worked out from scratch.
- `glm::vec2 drawnCell(uint32_t x, uint32_t z) const`: (mist, ground) at drawn cell (x, z)'s middle
- `float fastestStir() const`: How the stirred air moves now, for tests and the demo's log (task 96d's "heavier" measure): the fastest cell (m/s) and the sum of every cell's velocity (m/s, x and z: its sign shows whether the mist is still going the way it was shoved, or sloshing back).
- `glm::vec2 totalStir() const`: the sum of every cell's air velocity (m/s, x and z)
- `uint64_t steps() const`: How many fixed steps update() has run (for tests and replays).
- `uint32_t pushesLanded() const`: How many of the last update's pushes touched mist (the rest were above its top, under the ground or off the map): 0 while things are being pushed means the pushes are in the wrong place.
