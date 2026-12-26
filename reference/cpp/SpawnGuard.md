# khy/SpawnGuard.h

Spawn guard (Kees 13 Dec: a mini loader fell through unbuilt yard ground and a truck stood inside the meteor house in a test scene; bad spawns must never reach his screen again). In a test run every vehicle a script spawns (vehicle.spawn: trucks, loaders, trailers, the barrow) and every place it puts the player (player.teleport) is checked at the moment it is placed: 1. ground: a ray straight down from its bottom finds something to stand on within `groundReach` (2 m); 2. room:   its box, its lowest `skipBottom` metres left out (the ground it stands on, a kerb), and `inset` in from each side, touches no other body: no building, wall, breakable piece or vehicle; 3. map:    it is inside the map's bounds when they are given (KHY_SPAWN_BOUNDS="x0,z0,x1,z1"); without them the ground check is what keeps a spawn on the map. A failure is logged as an error naming what was spawned and where, and makes the run end with exit code 3, so a scenario or proof film with a bad spawn fails instead of being looked at.

- `struct SpawnShape`: What is placed: its middle and turn, and its box's half size about that middle (the bottom at centre.y - half.y).
- `struct SpawnGuardSettings`: How far the guard looks for ground, how much of the bottom it may sink in, and the map's edges when they are known.
- `struct SpawnCheck`: The result of one check: ok, or why not (for a person: what is wrong and where).
- `SpawnCheck checkSpawn(const RigidWorld& world, const SpawnShape& shape, const SpawnGuardSettings& settings, const std::vector<RigidWorld::BodyId>& ignore = {})`: The three checks on `world` as it is now. `ignore` (may be empty): bodies that are the spawned thing's own.
- `std::string checkFall(const RigidWorld& world, const glm::vec3& at, const SpawnGuardSettings& settings)`: The fall check for one thing now at `at`: "" when fine, else why it has fallen out of the level.
- `bool enabled()`: Whether this run checks its spawns (see the top of this file). Read once.
- `SpawnGuardSettings& settings()`: The settings every check uses (KHY_SPAWN_BOUNDS sets the bounds).
- `SpawnCheck guard(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore = {})`: Checks a spawn when enabled(): a failure is logged as an error and counted, and the process will exit with code 3. Returns the check (ok when not enabled).
- `SpawnCheck guardRun(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore = {}, float upTo = -1.0f)`: The same for a scripted run starting where `shape` stands along shape.facing: the way must be free for runClear, not clearAhead (CB jumpfollow, 13 Dec: player 1 ran from his start straight into the red base's wall). `upTo` >= 0: the run ends that far ahead (a route's leg to its next point), so only min(runClear, upTo) must be free (dungeon_demo's tour turns at a corner 5.7 m short of the wall it walks towards).
- `SpawnGuardSettings runSettings(const SpawnGuardSettings& base, float upTo = -1.0f)`: The settings guardRun checks with: `base` with clearAhead = runClear, or min(runClear, upTo) when upTo >= 0.
- `const std::vector<std::string>& failures()`: Failed spawns so far, each "vehicle 'models/x.obj' at (1.0, 2.0, 3.0): no ground under it within 2 m".
- `int checked()`: How many spawns were checked so far.
- `void reset()`: For tests: forget the failures (an exit with 3 once armed stays armed).
- `bool fallGuardOn()`: Whether falls are checked in this run: enabled() and not KHY_FALL_GUARD=0.
- `int watchFall(const std::string& what, const std::string& name, WhereNow where)`: Watches `what` '`name`' for the rest of the run (or until forgetFall): its id, 0 when the fall guard is off.
- `void forgetFall(int id)`: Stops watching it.
- `void allowFall(int id, bool allowed)`: A scripted fall: allowed = true leaves it unchecked until set back.
- `void checkFalls(const RigidWorld& world, uint64_t step, float stepSeconds)`: Checks every watched thing in `world` (RigidBodyModule calls it after each physics step; it looks every 6th): a fallen one is logged as an error "fell: ...", counted in failures() and dropped, and the run exits with 3.
