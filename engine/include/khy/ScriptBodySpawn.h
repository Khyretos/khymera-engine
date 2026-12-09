#pragma once

// physics.box, sphere, capsule, wedge and hull from Lua (task G42, docs/api/lua/physics.yaml): one reading of their
// options for the game (ScriptModule) and the dedicated server (ServerScripts), the RigidWorld body they make, and
// the triangles a capsule or a hull is drawn with. A turn is `yaw` (degrees about up, as before), `rot`
// (Vec(pitch, yaw, roll) in degrees) or `quat` ({x, y, z, w}); the last one given in that order wins.

#include "khy/RigidWorld.h"
#include "khy/net/ScriptSpawns.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

struct lua_State;

namespace khy::script_body {

using Shape = script_net::BodySpawn::Shape;

// Half a box's size at most: a moving box 200 m a side, a static one 10 km (ground to the horizon).
inline constexpr float kMaxMovingHalfExtent = 100.0f;
inline constexpr float kMaxStaticHalfExtent = 5000.0f;

// The shapes physics.* makes, by the function's name.
enum class Kind : uint8_t { Box, Sphere, Capsule, Wedge, Hull };

// Reads the options table at `table` for that kind into `out`; a bad value (a hull with too few corners, a
// quaternion of length 0) raises a Lua error naming the function.
void read(lua_State* L, int table, Kind kind, script_net::BodySpawn& out);

// A list of fade groups (physics.box fadeGroup) at `index` into `out` (player.cameraFadeGroups): a table of numbers
// read up to its first non-number, each 1 or more kept; anything but a table (nil) gives none.
void readFadeGroups(lua_State* L, int index, std::vector<uint32_t>& out);

// The turn the options give: `quat`, else `rot`, else `yaw`, else none.
glm::quat readRotation(lua_State* L, int table);

// A turn given on its own at `index` (physics.setRotation, physics.setPosition): Vec(pitch, yaw, roll) in degrees,
// or a quaternion table {x, y, z, w}.
glm::quat readTurn(lua_State* L, int index);

// physics.setPosition(body, pos [, turn]) on a body that is there: straight to `pos` (the body's centre) at once, no
// sweep, standing still (speed and spin zero), awake. Argument 2 must be a place with finite numbers (a Lua error
// otherwise); argument 3 turns it too, left out it keeps its turn.
void teleport(lua_State* L, RigidWorld& world, RigidWorld::BodyId body);

// character.spawn{pos, radius, height, stepUp, maxSlope, solid} and character.move(id, velocity, jump): one reading for the game's scripts
// and the dedicated server's (the arguments start at stack index `at`).
RigidWorld::CharacterDesc readCharacter(lua_State* L, int at);
// The speed to walk at (y ignored) and whether to jump.
RigidWorld::CharacterInput readCharacterInput(lua_State* L, int at);

// Vec(pitch, yaw, roll) in degrees <-> a quaternion: yaw about up (Y), then pitch about the turned X, then roll
// about the turned Z (q = yaw * pitch * roll), so rot = Vec(0, y, 0) is the same as yaw = y.
glm::quat fromEulerDegrees(const glm::vec3& pitchYawRoll);
glm::vec3 eulerDegrees(const glm::quat& q); // pitch, yaw, roll in degrees, as physics.rotation gives

// A wedge's six corners in a box of these half sizes: the floor is the whole box's bottom, and the slope rises
// toward +z to the full height at the back (the Level panel's wedge, khy/Level.h).
std::vector<glm::vec3> wedgePoints(const glm::vec3& half);

// The RigidWorld body for this description (shape, size, turn, material, motion).
RigidWorld::BodyDesc toDesc(const script_net::BodySpawn& b);

// A capsule's surface in body space, along the body's up: 8 rings and 12 segments, as the sphere is drawn.
void capsuleTriangles(float radius, float halfHeight, std::vector<glm::vec3>& positions, std::vector<glm::vec3>& normals,
                      std::vector<uint32_t>& indices);

} // namespace khy::script_body
