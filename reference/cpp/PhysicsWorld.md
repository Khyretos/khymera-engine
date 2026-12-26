# khy/PhysicsWorld.h

Every physics engine at once (khy::IPhysicsWorld, issue #31). Pass app.findCapability<IPhysicsWorld>(): a game with FEMFX and Jolt asks both, a game with one asks that one, a game with none gets no hit.

- `IPhysicsWorld::Hit physicsRaycast(const std::vector<IPhysicsWorld*>& worlds, const glm::vec3& origin, const glm::vec3& direction, float maxDistance)`: The closest hit over all worlds.
- `size_t physicsBlast(const std::vector<IPhysicsWorld*>& worlds, const glm::vec3& center, float radius, float speed)`: A blast in every world (IPhysicsWorld::physicsBlast); total pushed.
- `IPhysicsWorld::Stats physicsStats(const std::vector<IPhysicsWorld*>& worlds)`: Sum of every world's stats (step times add: the worlds step one after the other).
- `glm::vec3 blastVelocity(const glm::vec3& center, float radius, float speed, const glm::vec3& point)`: The velocity change a blast gives something at `point` (0 outside the radius; straight up at the very centre).
- `glm::vec3 blastedVelocity(const glm::vec3& velocity, const glm::vec3& dv)`: What a blast does to something already moving at `velocity`: it is brought up to the blast's speed (`dv`) along the blast's direction, and no faster. Blasts don't stack: a crate between five barrels going up one after another flies as fast as the strongest push, not five times it (on soucouyant it flew 32 or 63 m depending on the order).
