# khy/FloatingBodies.h

Rigid bodies that float, bob, roll and sink in khy::OceanWaves.

- `struct FloatingBody`: Deliberately small and separate from FEMFX (which has no fluids): semi-implicit Euler, box inertia, capsule contacts between bodies (along each box's longest axis), a flat sea floor. Unit-tested in tests/test_floating_bodies.cpp.
- `glm::mat4 transform() const`: The body's place in the world.
- `class FloatingBodies`: Bodies that float, bob and sink in the waves.
- `size_t add(const glm::vec3& halfExtents, float density, const glm::vec3& position, const glm::quat& orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f))`: Returns the body's index: valid until that body is removed (or clear()). A removed body's slot is reused by a later add(), so a game that throws thousands of things over a session keeps a short list.
- `void remove(size_t index)`: its slot is free for the next add()
- `size_t aliveCount() const`: the bodies not removed
- `void clear()`: every body gone
- `void applyForce(size_t index, const glm::vec3& force, const glm::vec3& worldPoint)`: A force at a world-space point (engines, rudders, explosions).
- `void step(float dt, const OceanWaves& ocean, float time)`: Moves the bodies forward by dt seconds.
- `std::vector<FloatingBody>& bodies()`: The bodies.
- `const std::vector<FloatingBody>& bodies() const`: The bodies (read only).
- `struct Capsule`: The capsule a body pushes others with: its longest axis, as wide as its beam (public for tests and for games that want the same shape).
- `static Capsule capsuleOf(const FloatingBody& body)`: (see above)
- `static void closestPoints(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2, glm::vec3& c1, glm::vec3& c2)`: The closest points c1 on segment p1-q1 and c2 on p2-q2 (Ericson 2005, "Real-Time Collision Detection", 5.1.9).
