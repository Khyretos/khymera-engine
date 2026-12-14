#pragma once

// Spawn guard (Kees 13 Dec: a mini loader fell through unbuilt yard ground and a truck stood inside the meteor
// house in a test scene; bad spawns must never reach his screen again). In a test run every vehicle a script
// spawns (vehicle.spawn: trucks, loaders, trailers, the barrow) and every place it puts the player
// (player.teleport) is checked at the moment it is placed:
//   1. ground: a ray straight down from its bottom finds something to stand on within `groundReach` (2 m);
//   2. room:   its box, its lowest `skipBottom` metres left out (the ground it stands on, a kerb), and `inset`
//              in from each side, touches no other body: no building, wall, breakable piece or vehicle;
//   3. map:    it is inside the map's bounds when they are given (KHY_SPAWN_BOUNDS="x0,z0,x1,z1"); without them
//              the ground check is what keeps a spawn on the map.
// A failure is logged as an error naming what was spawned and where, and makes the run end with exit code 3,
// so a scenario or proof film with a bad spawn fails instead of being looked at.
//
// On in a test or filming run (dev::proofRun: KHY_QUIT_AT_FRAME, KHY_SCENARIO, KHY_SHOTS, an input tape, ...) or with
// KHY_SPAWN_GUARD=1; KHY_SPAWN_GUARD=0 turns it off. Off in a game played by hand.
//
// Fall guard (13 Dec: a KD test flew a loader 141 m into the void and nothing said so: the checks above run only at
// placement). For the whole run the player and every vehicle a script spawned are watched (spawnguard::checkFalls,
// every 6th physics step): below `fallFloor` (y -5, KHY_FALL_FLOOR) with no static ground under it within
// `fallGroundReach` (200 m), or below `fallDeep` (-1000 m) whatever is under it, the run fails like a bad spawn:
// "fell: vehicle 'x' at (..) at physics step N (T s): ..." and exit code 3. A level that goes below -5 m is fine as long
// as ground is under it. KHY_FALL_GUARD=0 turns only this part off; a scripted fall opts out per thing
// (vehicle.spawn(..., {mayFall = true}), player.mayFall(true)).

#include "khy/RigidWorld.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace khy {

// What is placed: its middle and turn, and its box's half size about that middle (the bottom at centre.y - half.y).
struct SpawnShape {
    std::string what;  // "vehicle", "player"
    std::string name;  // the model or the script's name for it
    glm::vec3 centre{ 0.0f };
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 half{ 0.5f };
    // The way it faces (x and z count; zero = none). A player who starts facing a wall closer than clearAhead walks into it
    // the moment a scripted run starts (CB jumpfollow, 13 Dec: player 1 started inside the red base, facing its wall).
    glm::vec3 facing{ 0.0f };
    // Upright and round (a character's capsule: half.x is its radius): the room check uses an eight-sided prism inside
    // that circle, not the square box round it, whose corners reach 0.41 x the radius further out (Windows e9955afe5:
    // the house tour's walker failed by a door jamb's edge 0.33 m from its middle, its capsule 0.30 m, touching nothing).
    bool round = false;
};

// How far the guard looks for ground, how much of the bottom it may sink in, and the map's edges when they are known.
struct SpawnGuardSettings {
    float groundReach = 2.0f; // m under its bottom something must be there to stand on
    float skipBottom = 0.25f; // m of its box over the bottom the room check leaves out
    float inset = 0.05f;      // m in from each side of its box for the room check (a touch is not a clash)
    float clearAhead = 2.0f;  // m in front of its box (at chest height) that must be free when it has a facing
    float runClear = 8.0f;    // m free along a scripted run (player.steer in a test run: about 2 s at a run, guardRun)
    float stepUp = 0.45f;     // m: a face ahead no higher than this over the ground before it is a step (stairs, a kerb), not a wall
    float fallFloor = -5.0f;        // m: below this with no ground under it, a watched thing has fallen out of the level
    float fallGroundReach = 200.0f; // m down from it that static ground counts as under it
    float fallDeep = -1000.0f;      // m: below this it has fallen, whatever is under it
    bool haveBounds = false;  // the map's bounds (KHY_SPAWN_BOUNDS), x and z only
    glm::vec2 boundsMin{ 0.0f }, boundsMax{ 0.0f };
};

// The result of one check: ok, or why not (for a person: what is wrong and where).
struct SpawnCheck {
    bool ok = true;
    std::string why;
    RigidWorld::BodyId clash = RigidWorld::kNoBody; // the body it stands in (room)
    glm::vec3 clashPoint{ 0.0f };
};

// The three checks on `world` as it is now. `ignore` (may be empty): bodies that are the spawned thing's own.
SpawnCheck checkSpawn(const RigidWorld& world, const SpawnShape& shape, const SpawnGuardSettings& settings,
                      const std::vector<RigidWorld::BodyId>& ignore = {});

// The fall check for one thing now at `at`: "" when fine, else why it has fallen out of the level.
std::string checkFall(const RigidWorld& world, const glm::vec3& at, const SpawnGuardSettings& settings);

namespace spawnguard {

// Whether this run checks its spawns (see the top of this file). Read once.
bool enabled();
// The settings every check uses (KHY_SPAWN_BOUNDS sets the bounds).
SpawnGuardSettings& settings();
// Checks a spawn when enabled(): a failure is logged as an error and counted, and the process will exit with
// code 3. Returns the check (ok when not enabled).
SpawnCheck guard(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore = {});
// The same for a scripted run starting where `shape` stands along shape.facing: the way must be free for runClear, not
// clearAhead (CB jumpfollow, 13 Dec: player 1 ran from his start straight into the red base's wall). `upTo` >= 0: the run
// ends that far ahead (a route's leg to its next point), so only min(runClear, upTo) must be free (dungeon_demo's tour turns
// at a corner 5.7 m short of the wall it walks towards).
SpawnCheck guardRun(const RigidWorld& world, const SpawnShape& shape, const std::vector<RigidWorld::BodyId>& ignore = {}, float upTo = -1.0f);
// The settings guardRun checks with: `base` with clearAhead = runClear, or min(runClear, upTo) when upTo >= 0.
SpawnGuardSettings runSettings(const SpawnGuardSettings& base, float upTo = -1.0f);
// Failed spawns so far, each "vehicle 'models/x.obj' at (1.0, 2.0, 3.0): no ground under it within 2 m".
const std::vector<std::string>& failures();
// How many spawns were checked so far.
int checked();
// For tests: forget the failures (an exit with 3 once armed stays armed).
void reset();

// The fall guard (see the top of this file). Where a watched thing is now, or nothing once it is gone (then it is dropped).
using WhereNow = std::function<std::optional<glm::vec3>(const RigidWorld&)>;
// Whether falls are checked in this run: enabled() and not KHY_FALL_GUARD=0.
bool fallGuardOn();
// Watches `what` '`name`' for the rest of the run (or until forgetFall): its id, 0 when the fall guard is off.
int watchFall(const std::string& what, const std::string& name, WhereNow where);
// Stops watching it.
void forgetFall(int id);
// A scripted fall: allowed = true leaves it unchecked until set back.
void allowFall(int id, bool allowed);
// Checks every watched thing in `world` (RigidBodyModule calls it after each physics step; it looks every 6th):
// a fallen one is logged as an error "fell: ...", counted in failures() and dropped, and the run exits with 3.
void checkFalls(const RigidWorld& world, uint64_t step, float stepSeconds);

} // namespace spawnguard

} // namespace khy
