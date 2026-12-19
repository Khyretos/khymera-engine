#pragma once
// Where a town's people sit, sleep and work inside, taken from the furniture itself (row 31 step 2): a chair, a bed or
// a counter carries its spots in its interactions entry (the game's interactions.json, khy/Interactions.h; the
// editor's Interactions view draws and moves them), so they work wherever it is placed, by the editor, a scene or a
// prefab, with no code knowing the room.
//
//   - Each Sit shape is a seat: CrowdAction::Sit on the thing's floor under the shape, facing the shape's +z.
//   - On a thing tagged "bed", each Sit shape is a place to sleep instead: CrowdAction::Sleep on the shape's top (the
//     mattress), the sleeper's middle at the shape's middle, the feet towards its +z.
//   - On a thing tagged "counter", its first Use shape is where its staff stand (on the floor, facing the shape's +z):
//     side by side 0.85 m apart, as many as fit across the shape's width. Any more are where customers stand (the till).
//   - On a thing tagged "browse" (a shelf, a desk's front), each Use shape is where customers stand, within the
//     shape's half width or depth, two at a time, facing its +z.
// A copy with its own tags (interactions "copy:<key>") goes by those. Every spot is `inside` and `staffOnly`
// (khy::CrowdSpot): khy::LifeSim sends people to it and nobody else stops there.
//
//   std::vector<khy::LifeSpot> spots = khy::lifeSpots(table, placedFurniture);
//   khy::giveLifeSpots(places, placeInsides, spots, townIndexOfEachSpot); // LifePlace beds, seats, post, interior
#include "khy/BigCrowd.h"
#include "khy/Interactions.h"
#include "khy/LifeSim.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace khy {

// One placed thing: its asset (a pack model "Pack/Name", "prefab:<name>"), its copy's key for own tags ("" none), its
// world matrix, and the height of its lowest point in its own space (ModelData::boundsMin.y; where its floor is).
struct LifeThing {
    std::string asset;
    std::string copyKey;
    glm::mat4 transform{ 1.0f };
    float floor = 0.0f;
};

// A spot a thing gives, and what it is for.
struct LifeSpot {
    // What the spot is for.
    enum class Use {
        Seat,   // sit on it (chairs, couches, benches)
        Bed,    // lie on it
        Post,   // stand behind it and serve (counters)
        Browse  // stand in front and look (shelves)
    };
    Use use = Use::Seat;
    CrowdSpot spot;
    size_t thing = 0; // which of the things gave it
};
// The use's name ("seat", "bed", "post", "browse").
const char* lifeSpotUseName(LifeSpot::Use use);

// How far apart two of the staff stand behind a counter (their middles; a body is about 0.45 m across the shoulders).
inline constexpr float kLifeStaffApart = 0.85f;

// Every spot the things carry, in their order (a thing's shapes in its entry's order). Things with no entry give none.
std::vector<LifeSpot> lifeSpots(const interact::Table& table, const std::vector<LifeThing>& things);

// A place's inside, for giveLifeSpots: a box round its middle, turned `yaw` radians about +y (as glm::rotate: its +z
// goes to (sin yaw, cos yaw)), half sizes along its own x, y, z.
struct LifeRoom {
    glm::vec3 centre{ 0.0f };
    glm::vec3 half{ 0.0f };
    float yaw = 0.0f;
};
// Which room a point is in: the first that holds it, -1 none.
int lifeRoomOf(const std::vector<LifeRoom>& rooms, const glm::vec3& at);

// Gives each place the spots in its room (rooms[p] is places[p]'s inside; fewer rooms than places: the rest get none):
// beds to `beds`, seats and browse spots to `seats`, the first post as `post`, and `interior` set on a place that got
// a bed, a seat or a post. `townIndex[i]` is spots[i]'s index in the town (CrowdTown's spot list) once added there; a
// spot whose index is below 0 is left out. What the places had before is kept; a spot in no room is given to nobody.
// Returns how many spots were given.
int giveLifeSpots(std::vector<LifePlace>& places, const std::vector<LifeRoom>& rooms, const std::vector<LifeSpot>& spots,
                  const std::vector<int>& townIndex);

} // namespace khy
