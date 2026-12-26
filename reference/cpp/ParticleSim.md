# khy/ParticleSim.h

The CPU half of khy::ParticleEffects (ENG-G18): every particle's motion, life and death, with no GPU in sight, so it is tested on its own (tests/test_particle_sim.cpp) and khy::ParticleLibrary can play effects into it anywhere. ParticleEffects owns one and draws it.

- `class ParticleSim`: Beyond drag, rise, wind and a floor, a particle can swirl round its emitter (vortex), be pulled to it (attract, negative pushes), bounce off the world (collide, through a ray function the game sets: one ray per moving particle per frame, within a budget), follow curves over its life (size, colour, opacity), and hand its death to the library (onDeath: a firework's shell bursting).
- `enum class Kind : uint8_t`: Smoke: soft lit puffs (alpha). Spark: hot streaks along their velocity (added light). Glow: soft round light (flames, embers, magic, a muzzle flash). Flake: a small lit card that tumbles and flutters (confetti, snow, leaves, wood chips, glass glints) and comes to rest on its floor. Ring: an expanding ring of light (a shockwave, a portal), facing the camera or lying flat.
- `enum class Shape : uint8_t`: a flake's outline (Star: five points, G887 r3)
- `struct Particle`: One particle: its kind, position, velocity and life.
- `struct OverLife`: Curves over a particle's life, as keys evenly spaced from birth (first) to death (last), linearly between them; an empty one changes nothing. size multiplies the radius, color replaces color/colorEnd, opacity multiplies the kind's own fade.
- `uint16_t addCurve(const OverLife& curve)`: Returns the 1-based index to put in Particle::curve.
- `const OverLife* curve(uint16_t index) const`: nullptr for 0 or an index never added.
- `static float sample(const std::vector<float>& keys, float t, float fallback)`: A curve's value at life t (0..1): keys evenly spaced over the life, blended in between; `fallback` when there are none.
- `static glm::vec3 sample(const std::vector<glm::vec3>& keys, float t, const glm::vec3& fallback)`: the same for colours
- `static glm::vec3 streakOf(const Particle& p)`: A spark's streak as it is drawn (ParticleEffects, effect_gpu.vert): from where it is back along its velocity times its stretch, metres; a hair upward when it stands still. Zero for other kinds.
- `struct Look`: What a particle looks like when it is not drawn as its kind: a model (a pack's FX mesh, a leaf, a shard) or a picture on a card that faces the camera (a pack's smoke or spark texture), by asset name. Whoever can load it (ScriptModule's fx sync) draws the particles that carry it and says so with setLookDrawn; until then, and in a build without the art (paid packs ship only in private builds), they are drawn as their kind.
- `uint16_t addLook(const Look& look)`: Returns the 1-based index to put in Particle::look (the same look twice gives the same index).
- `const Look* look(uint16_t index) const`: nullptr for 0 or an index never added
- `const std::vector<Look>& looks() const`: every look, index - 1
- `void setLookDrawn(uint16_t index, bool drawn)`: see Look::drawn
- `bool lookDrawn(uint16_t index) const`: see Look::drawn
- `void setCollider(RayFn ray, int raysPerFrame = 512)`: Sets what the particles bump into: a function that casts rays.
- `void emit(const Particle& p)`: Adds one (the oldest goes when full).
- `void emitGpu(const Particle& p)`: A particle that may live on the GPU (ENG-G18 part 4): with setGpuBorn(true) it is only recorded here, with its birth time, for khy::ParticleEffects to write once into a GPU ring (its motion is closed-form, see khy/ParticleMotion.h, or stepped on the GPU when it attracts, has turbulence or collides, see khy/ParticleStep.h); otherwise it is emit()ted like any other. It must not need the CPU: no onDeath or curve.
- `void setGpuBorn(bool on)`: emitGpu records particles for the GPU (else emits them here)
- `bool gpuBorn() const`: whether it does
- `struct Born`: A particle emitGpu recorded, and when.
- `void takeBorn(std::vector<Born>& out)`: Hands over the particles emitGpu() recorded since the last call.
- `float time() const`: Seconds of update() so far, and the wind of the last one.
- `const glm::vec3& wind() const`: m/s
- `void smoke(const glm::vec3& position, const glm::vec3& velocity, const glm::vec3& color, float radius = 0.35f, float life = 2.2f, float opacity = 0.55f)`: A puff of smoke: `color` grey-white for tyres, near-black for an engine fire.
- `void sparks(const glm::vec3& position, const glm::vec3& normal, int count, float speed, const glm::vec3& along = glm::vec3(0.0f))`: A burst of sparks off a surface (normal = away from it), `speed` m/s.
- `void carry(uint32_t carrier, const glm::vec3& delta)`: Task 133j: moves every particle `carrier` carries by `delta` x its follow (a flame on a torch that is carried about stays on it instead of leaving a trail of puffs behind).
- `void update(float dt, const glm::vec3& wind = glm::vec3(0.0f))`: Moves and ages every particle; `wind` (m/s) carries smoke with it.
- `void clear()`: every particle, death and GPU birth gone
- `size_t count() const`: particles alive on the CPU
- `size_t capacity() const`: the most there can be
- `const std::vector<Particle>& particles() const`: the CPU particles, to draw
- `struct Death`: The particles with an onDeath that died of age in the last update().
- `const std::vector<Death>& deaths() const`: The particles that died this step.
- `float random01()`: A random number between 0 and 1.
