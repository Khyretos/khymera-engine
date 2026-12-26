# khy/ai/Steering.h

Craig Reynolds' steering behaviours ("Steering Behaviors For Autonomous Characters", GDC 1999) and boids ("Flocks, Herds, and Schools", 1987): the standard formulas, on the ground plane (y is up and ignored, so animals on hills steer the same as on the flat). Each behaviour returns a desired change of velocity (a steering force, in m/s^2 once scaled by maxAccel); blend() adds them with weights and truncates, the usual "weighted truncated sum". Pure maths, no world: khy::ai::AiWorld and games call these. Unit-tested in tests/test_ai.cpp.

- `struct Mover`: What steers: position, velocity and speed limits.
- `inline glm::vec3 flat(const glm::vec3& v)`: A vector with its up part removed.
- `glm::vec3 truncate(const glm::vec3& v, float max)`: Length of `v` limited to `max` (the zero vector stays zero).
- `glm::vec3 seek(const Mover& m, const glm::vec3& target)`: Straight at the target at full speed.
- `glm::vec3 flee(const Mover& m, const glm::vec3& threat, float panicDistance = 0.0f)`: Straight away from the threat at full speed; nothing beyond `panicDistance` (0 = always).
- `glm::vec3 arrive(const Mover& m, const glm::vec3& target, float slowRadius = 2.0f)`: Seek that slows down inside `slowRadius` and stops on the target.
- `glm::vec3 pursue(const Mover& m, const glm::vec3& targetPos, const glm::vec3& targetVel, float maxPrediction = 1.5f)`: Seek / flee where a moving target will be (its position plus velocity times the time to reach it, capped at `maxPrediction` seconds).
- `glm::vec3 evade(const Mover& m, const glm::vec3& threatPos, const glm::vec3& threatVel, float panicDistance = 0.0f, float maxPrediction = 1.5f)`: 
- `struct WanderParams`: Wander: a target that jitters around a circle in front of the mover. `angle` is the mover's own wander state (radians), updated in place; `random01` a random number in [0, 1).
- `glm::vec3 wander(const Mover& m, float& angle, float dt, float random01, const WanderParams& p = {})`: Wandering: a gentle random change of direction.
- `struct Neighbour`: Neighbours for the group behaviours: positions and velocities of the others close enough to matter (the caller does the spatial query).
- `glm::vec3 separation(const Mover& m, std::span<const Neighbour> near, float distance = 1.0f)`: Push away from neighbours closer than `distance` (plus both radii), harder the closer.
- `glm::vec3 alignment(const Mover& m, std::span<const Neighbour> near)`: Match the neighbours' average heading.
- `glm::vec3 cohesion(const Mover& m, std::span<const Neighbour> near)`: Head for the neighbours' centre.
- `struct FlockWeights`: How strongly a flock separates, aligns and sticks together.
- `glm::vec3 flock(const Mover& m, std::span<const Neighbour> near, const FlockWeights& w = {})`: The three boid rules together, already weighted.
- `struct CircleObstacle`: Round obstacles (trees, posts, troughs) on the ground plane.
- `glm::vec3 avoidObstacles(const Mover& m, std::span<const CircleObstacle> obstacles, float lookAhead = 1.0f)`: Steers sideways around the nearest obstacle in a box `lookAhead` seconds long in front of the mover (Reynolds' obstacle avoidance).
- `struct Weighted`: Weighted sum of steering forces, truncated to maxAccel.
- `glm::vec3 blend(const Mover& m, std::span<const Weighted> forces)`: Blends weighted forces into one.
- `glm::vec3 integrate(Mover& m, const glm::vec3& steering, float dt)`: Moves `m` by `steering` for `dt` seconds (explicit Euler, speed capped), on the ground plane. Returns the new velocity.
- `class SpatialGrid`: Uniform grid over the ground plane for neighbour queries: O(1) insert, a query looks at the cells the radius touches. Rebuilt every frame (clear + insert) by whoever owns the movers.
- `void clear()`: Empties the grid.
- `void insert(uint32_t id, const glm::vec3& position)`: Adds something to the grid.
- `void query(const glm::vec3& position, float radius, PositionOf&& positionOf, std::vector<uint32_t>& out) const`: Every id within `radius` of `position` (by cell, then exact distance using `positionOf`). Appends to `out`.
- `float cellSize() const`: The size of a cell.
