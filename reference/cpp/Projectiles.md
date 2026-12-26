# khy/Projectiles.h

Projectiles: bullets that fly, drop, hit, push, go through or bounce off.

- `struct ProjectileMaterial`: Sheets (a container's steel, a car door, a cardboard box): set limitSpeed and the bullet goes through by the Recht-Ipson rule instead (Recht and Ipson 1963, "Ballistic Perforation Dynamics", J. Appl. Mech. 30(3) 384-390, https://doi.org/10.1115/1.3636566; the form v_r = a (v^p - v_bl^p)^(1/p) as Sun 2022 states it, eq. 3.7, https://arxiv.org/abs/2207.11314): through only faster than the limit speed v_bl, and out at v_r = a (v^p - v_bl^p)^(1/p), where a = m / (m + the plug it punches out) and p = 2 as in the paper. v_bl grows with how much wall is in the way per bullet width (limitSpeed x path / diameter), so a slanted hit, which has more wall to cross, loses more, and a small slow pellet never gets through. Tested against Jolt in the physics research (docs: research/impact-physics.md 8.3): 9 mm through a 2 mm container wall at 289 m/s, an airsoft BB stops.
- `class Projectiles`: Bullets that fly, drop, hit, push, go through or bounce.
- `struct Type`: A kind of bullet: its mass, drag, damage and what it does on a hit.
- `static Type pistol()`: ~9 mm, fired at ~380 m/s
- `static Type rifle()`: ~7.62 mm, fired at ~850 m/s
- `static Type pellet()`: a shotgun pellet (00 buck)
- `static Type arrow()`: A 30 g war arrow, shot at 45-70 m/s by a bow: drag 0.0024 /m (0.5 x air 1.2 x Cd 2 x 5e-5 m^2 / 0.03 kg: a fletched shaft loses about a tenth of 70 m/s over 40 m), drops 3 m over 40 m; a 1.5 mm steel helmet (steelSheet) stops it below about 55 m/s straight on, and below about 30 degrees off its surface at any speed.
- `struct Hit`: A hit: which shot, what body, where and how.
- `struct Shot`: One shot in flight: its id, position and velocity.
- `std::function<ProjectileMaterial(uint32_t material)> materialOf`: The material of a body (by its BodyDesc::material id); default: brick-like.
- `std::function<ProjectileMaterial(const RigidWorld::RayHit& hit)> materialAt`: Or by where it hit (a breakable of several materials: the piece there); wins over materialOf.
- `std::function<void(const Hit&)> onHit`: 
- `std::function<bool(RigidWorld::BodyId)> passes`: Bodies bullets fly through (true = pass): e.g. a game's purely cosmetic chips and spent cases. Empty = none.
- `std::function<IPhysicsWorld::Hit(const glm::vec3& from, const glm::vec3& dir, float reach)> otherCast`: The other world: its nearest hit from `from` along `dir` within `reach` m (IPhysicsWorld::physicsRaycast does). Empty = none.
- `std::function<void(const IPhysicsWorld::Hit& hit, const glm::vec3& impulse)> otherPush`: Its push: the bullet's momentum (N s, times pushScale) at the point.
- `uint32_t fire(const glm::vec3& origin, const glm::vec3& velocity, const Type& type, RigidWorld::BodyId ignore = RigidWorld::kNoBody)`: Fires a shot; returns its id.
- `void step(float dt)`: Moves all shots forward by dt seconds.
- `void clear()`: Removes all shots.
- `const std::vector<Shot>& shots() const`: The shots in flight.
- `size_t fired() const`: How many shots were fired.
- `static ProjectileMaterial wood()`: Materials for the usual things (ids are the game's: pass them on as BodyDesc::material).
- `static ProjectileMaterial brick()`: ricochets below 8 degrees
- `static ProjectileMaterial concrete()`: harder than brick
- `static ProjectileMaterial steel()`: the hardest here; glances off below 30 degrees
- `static ProjectileMaterial glass()`: easy to go through
- `static ProjectileMaterial flesh()`: a body
- `static ProjectileMaterial fromMaterial(const std::string& id)`: How a shared material takes bullets (khy/MaterialLibrary.h: bullet_resistance, bullet_limit, ricochet, shell as the sheet, density for the plug), so a game tunes them with materials.define. An unknown id: brick().
- `static ProjectileMaterial fromMaterial(const MaterialInfo& m)`: The same from a material already found (an object's own, khy::MaterialTuning).
- `static ProjectileMaterial steelSheet()`: Sheets by the Recht-Ipson rule (limitSpeed): a 2 mm steel container wall, 1 mm aluminium, 5 mm cardboard, 6 mm plastic. Tunable per game: they are only numbers.
- `static ProjectileMaterial aluminiumSheet()`: 1 mm
- `static ProjectileMaterial cardboard()`: 5 mm
- `static ProjectileMaterial plastic()`: 6 mm
