# khy/ParticleEffects.h

Smoke, sparks, fire, flakes and rings: tyre smoke from a burnout, a cloud from a wrecked engine, dust, sparks off metal scraping a wall, flames, confetti, snow, wood chips, a shockwave. Simulated on the CPU (a few thousand at most: position, velocity, drag, rise, growth, fade) and drawn as camera-facing quads: smoke and flakes lit by the sun (shadowed) and the sky, sparks, glows and rings added as light. Draw it from renderTranslucent(), after everything opaque. khy::ParticleLibrary (khy/ParticleLibrary.h) plays ready-made effects ("explosion", "campfire", "confetti") from data files. See docs/PARTICLE_EFFECTS.md.

- `class ParticleEffects`: m_fx = std::make_unique<khy::ParticleEffects>(app);           // in init() m_fx->smoke(wheelPos, carVelocity * 0.3f, {0.85f, 0.85f, 0.85f}); m_fx->sparks(hit.point, hit.normal, 20, 6.0f); m_fx->update(dt, wind);                                        // in update() m_fx->draw(ctx);                                               // in renderTranslucent()
- `void emit(const Particle& p)`: Adds one (the oldest goes when full).
- `void smoke(const glm::vec3& position, const glm::vec3& velocity, const glm::vec3& color, float radius = 0.35f, float life = 2.2f, float opacity = 0.55f)`: A puff of smoke: `color` grey-white for tyres, near-black for an engine fire.
- `void sparks(const glm::vec3& position, const glm::vec3& normal, int count, float speed, const glm::vec3& along = glm::vec3(0.0f))`: A burst of sparks off a surface (normal = away from it), `speed` m/s.
- `void update(float dt, const glm::vec3& wind = glm::vec3(0.0f))`: Moves and ages every particle; `wind` (m/s) carries smoke with it.
- `void clear()`: every particle gone, the CPU's and the GPU's
- `size_t count() const`: Alive now: the CPU's particles and the GPU's.
- `size_t capacity() const`: how many CPU particles fit
- `ParticleSim& sim()`: The simulation: curves, colliders, deaths (khy/ParticleSim.h).
- `void lookNow(const Particle& p, glm::vec3& color, float& fade, float& radius) const`: How a CPU particle looks now (colour, fade 0..1, radius), curves included: for whoever draws it elsewhere (a particle with a ParticleSim::Look drawn as models, ScriptModule).
- `void draw(const RenderContext& ctx)`: From renderTranslucent (once per view in split screen).
- `void setGpuParticles(bool on)`: Layers marked gpu (and ParticleSim::emitGpu) are moved by the GPU (ENG-G18 part 4): each particle is written once, at birth, and effect_gpu.vert works out where it is from then on. One that attracts, has turbulence or collides is stepped by the GPU each frame instead (ENG-F11, khy/ParticleStep.h), colliding with the last frame's depth. On by default; off (or KHY_PARTICLES_CPU=1) they are ordinary CPU particles.
- `bool gpuParticles() const`: gpu layers go to the GPU (setGpuParticles)
- `void setGpuSort(bool on)`: ENG-F11: see-through GPU particles (smoke, flakes) are sorted back to front on the GPU each frame (a bitonic sort in compute; nothing comes back to the CPU), from the first view's camera of the last frame. Off, they are drawn in slot order (cheaper, and fine for small or sparse ones).
- `bool gpuSort() const`: see-through GPU particles are sorted back to front
- `struct FlameLook`: Task 203: how flames look (glows with Particle::flame; the built-in torch and campfire): each tongue a soft card with a hot yellow-white core grading to orange-red edges, its outline torn by noise rising through it (engine/shaders/effect_flame.glsl), and over it a light heat haze bending what is behind (engine/shaders/effect_haze.frag). Every part is a number; Lua's fx.flames{...} sets them, the player's "Heat haze" setting (graphics.heatHaze) scales the haze.
- `void setFlameLook(const FlameLook& look)`: Sets how flames look.
- `const FlameLook& flameLook() const`: How flames look.
- `size_t flamesDrawn() const`: Flames drawn last frame (CPU glows with Particle::flame), for a test or a panel.
