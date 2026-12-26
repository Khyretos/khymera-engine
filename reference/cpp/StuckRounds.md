# khy/StuckRounds.h

Bullets that stay where they stopped (task 188, Kees 2026-11-15: "having a bullet in a wall stuck or something like that ... if our physics allow for it ... and it does not cost so much performance"). A round that stopped in something (khy::Projectiles::Hit::stopped) is kept as a few numbers: the body, where it sits in that body's frame, and which way it went in. Each frame its world place follows the body (a crate that was shot and then knocked over carries its bullets along), and all of them are one small mesh: a six-sided stub of copper, its back end out of the surface. No physics body each (that would cost a body per bullet), no draw call each. The oldest goes past `max`; one whose body is gone (a piece broke away and was removed) goes with it.

- `class StuckRounds`: Bullets that stay where they stopped.
- `struct Settings`: How many are kept and how they look.
- `void add(const RigidWorld& world, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& velocity, float scale = 1.0f)`: A round stopped in `body` at `point`, flying along `velocity`. A static body keeps it in world space; a moving one in its own frame. `scale` sizes it (1: settings.length, a rifle round 1.1, a pistol 0.7).
- `void update(const RigidWorld& world)`: Drops the rounds whose body left the world.
- `void removeBody(RigidWorld::BodyId body)`: drops the rounds stuck in that body
- `void clear()`: drops them all
- `size_t count() const`: rounds stuck now
- `struct Placed`: A stuck round: where it went in, and its direction.
- `Placed placed(const RigidWorld& world, size_t i) const`: Where round i is now.
- `void build(const RigidWorld& world, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const`: All of them as one mesh, appended.
