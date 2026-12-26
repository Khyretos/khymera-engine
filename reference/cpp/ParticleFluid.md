# khy/ParticleFluid.h

The fluid's settings: particle size, density, gravity and the solver.

- `struct ParticleFluidParams`: The fluid's settings: particle size, density, gravity and the solver.
- `struct FluidMaterial`: Per-particle-material behaviour (up to 8 materials): lava and the water melting out of an ice block share one simulation but not one viscosity or freezing point. Material 0 uses ParticleFluidParams' own values unless set.
- `class FluidNeighbourSearch`: Finds the fluid's neighbours somewhere other than this CPU thread (khy::FluidGpu: on the GPU). The fluid hands over its particles in cell order and the counting-sorted grid; the answer is every slot's neighbours within sqrt(radius2), in the order the CPU finds them, `stride` words per slot.
- `struct Query`: One substep's particles in cell order and the hash table that finds their cells.
- `virtual bool search(const Query& q, uint32_t& stride, std::vector<uint32_t>& list, std::vector<uint32_t>& counts) = 0`: Fills list (count * stride words: slot s's neighbours start at s * stride) and counts (one per slot). False: the CPU must search this time (no answer in time, or a slot had more than `stride` neighbours; the search may then raise stride for next time).
- `virtual bool checkAgainstCpu() const`: Also search on the CPU and count differences (testing; slow).
- `class ParticleFluid`: Performance (docs/OPTIMIZATION.md #18, #44): particles are counting-sorted by grid cell every substep and the solver runs on copies in that order, so a cell's particles sit side by side in memory and the neighbour search walks 27 small contiguous ranges — O(n), no allocations after warm-up. Every pass is per particle, so with setTaskPool() each one is split over the pool's threads (the results do not depend on the thread count). Pure CPU and render-agnostic: unit-tested in tests/test_particle_fluid.cpp.
- `Params& params()`: The settings, to read or change.
- `const Params& params() const`: The settings (read only).
- `bool add(const glm::vec3& position, const glm::vec3& velocity, float temperature, uint8_t material = 0)`: Adds a particle; returns false (and drops it) at the capacity cap — the fluid's budget (docs/OPTIMIZATION.md rule 5).
- `void clear()`: every particle gone (the settings and colliders stay)
- `void removeIf(const std::function<bool(size_t)>& pred)`: Removes particles for which `pred(index)` is true (order not kept).
- `void setMaterial(uint8_t id, const FluidMaterial& m)`: Sets a fluid material by number.
- `void addCollider(Collider c)`: Adds something the fluid collides with.
- `void clearColliders()`: Removes every collider.
- `void setTaskPool(TaskPool* pool)`: Splits each step's passes over the pool's threads (null: one thread, the default). The pool must outlive the fluid or be reset first.
- `void setNeighbourSearch(std::shared_ptr<FluidNeighbourSearch> search)`: Neighbour search elsewhere (khy::FluidGpu::create(app.gpu()); null: on the CPU, the default). Used from 1,024 particles up, and only while it is the faster of the two: the CPU's search is timed every 64th substep, as khy::ClothGpu does. Its lists match the CPU's but for a rare pair right at the kernel's edge (float rounding).
- `struct SearchStats`: How the neighbour search went: elsewhere (the GPU) or on the CPU, and how long each took.
- `const SearchStats& searchStats() const`: How the neighbour search did.
- `void step(float dt)`: Moves the fluid forward by dt seconds.
- `size_t size() const`: How many particles there are.
- `size_t capacity() const`: How many it can hold.
- `const std::vector<glm::vec3>& positions() const`: The particles' positions.
- `const std::vector<glm::vec3>& velocities() const`: The particles' velocities.
- `std::vector<float>& temperatures()`: The particles' temperatures, to read or change.
- `const std::vector<float>& temperatures() const`: The particles' temperatures.
- `const std::vector<uint8_t>& materials() const`: Each particle's material.
- `const std::vector<float>& densities() const`: Density of each particle from the last step (kg/m^3), for tests/debug.
- `float kernelRadius() const`: h: how far a particle's neighbours reach (m)
