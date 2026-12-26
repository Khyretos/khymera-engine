# khy/ScriptBodySpawn.h

physics.box, sphere, capsule, wedge and hull from Lua (task G42, docs/api/lua/physics.yaml): one reading of their options for the game (ScriptModule) and the dedicated server (ServerScripts), the RigidWorld body they make, and the triangles a capsule or a hull is drawn with. A turn is `yaw` (degrees about up, as before), `rot` (Vec(pitch, yaw, roll) in degrees) or `quat` ({x, y, z, w}); the last one given in that order wins.

- `enum class Kind : uint8_t`: The shapes physics.* makes, by the function's name.
- `void read(lua_State* L, int table, Kind kind, script_net::BodySpawn& out)`: Reads the options table at `table` for that kind into `out`; a bad value (a hull with too few corners, a quaternion of length 0) raises a Lua error naming the function.
- `void readFadeGroups(lua_State* L, int index, std::vector<uint32_t>& out)`: A list of fade groups (physics.box fadeGroup) at `index` into `out` (player.cameraFadeGroups): a table of numbers read up to its first non-number, each 1 or more kept; anything but a table (nil) gives none.
- `glm::quat readRotation(lua_State* L, int table)`: The turn the options give: `quat`, else `rot`, else `yaw`, else none.
- `glm::quat readTurn(lua_State* L, int index)`: A turn given on its own at `index` (physics.setRotation, physics.setPosition): Vec(pitch, yaw, roll) in degrees, or a quaternion table {x, y, z, w}.
- `void teleport(lua_State* L, RigidWorld& world, RigidWorld::BodyId body)`: physics.setPosition(body, pos [, turn]) on a body that is there: straight to `pos` (the body's centre) at once, no sweep, standing still (speed and spin zero), awake. Argument 2 must be a place with finite numbers (a Lua error otherwise); argument 3 turns it too, left out it keeps its turn.
- `RigidWorld::CharacterDesc readCharacter(lua_State* L, int at)`: character.spawn{pos, radius, height, stepUp, maxSlope, solid} and character.move(id, velocity, jump): one reading for the game's scripts and the dedicated server's (the arguments start at stack index `at`).
- `RigidWorld::CharacterInput readCharacterInput(lua_State* L, int at)`: The speed to walk at (y ignored) and whether to jump.
- `glm::quat fromEulerDegrees(const glm::vec3& pitchYawRoll)`: Vec(pitch, yaw, roll) in degrees <-> a quaternion: yaw about up (Y), then pitch about the turned X, then roll about the turned Z (q = yaw * pitch * roll), so rot = Vec(0, y, 0) is the same as yaw = y.
- `glm::vec3 eulerDegrees(const glm::quat& q)`: pitch, yaw, roll in degrees, as physics.rotation gives
- `std::vector<glm::vec3> wedgePoints(const glm::vec3& half)`: A wedge's six corners in a box of these half sizes: the floor is the whole box's bottom, and the slope rises toward +z to the full height at the back (the Level panel's wedge, khy/Level.h).
- `RigidWorld::BodyDesc toDesc(const script_net::BodySpawn& b)`: The RigidWorld body for this description (shape, size, turn, material, motion).
- `void capsuleTriangles(float radius, float halfHeight, std::vector<glm::vec3>& positions, std::vector<glm::vec3>& normals, std::vector<uint32_t>& indices)`: A capsule's surface in body space, along the body's up: 8 rings and 12 segments, as the sphere is drawn.
