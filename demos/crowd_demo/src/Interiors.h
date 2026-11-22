#pragma once

// Furnished rooms for the crowd demo (docs/LIVING_TOWN.md "Interiors"):
// what stands in a cottage on the town's edge, in the town's cafes,
// bakeries and shops and in the flats over them, and where people lie, sit
// and work in them. Pure data in the room's own frame, metres: x across, +z
// towards the front (the door, the street), y up from the floor, made for
// the rooms of the modular kit (TownKit.h). CrowdDemoModule and TownLayout
// put them in the world (roomToWorld) as model pieces and kke::CrowdSpot
// spots with `inside` set, and kke::LifeSim sends people to them.

#include "kke/BigCrowd.h"
#include "kke/LifeSim.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke_crowd {

struct RoomPiece {
    std::string model;      // pack name, or "Pack/Name" where packs share a name
    glm::vec2 at{ 0.0f };   // its footprint's middle
    float turn = 0.0f;      // degrees: its front (+z in its file) turned this much from the room's front
    float lift = 0.0f;      // metres above the floor (a cake on the counter)
};

struct RoomSpot {
    enum class Use { Bed, Seat, Post };
    Use use = Use::Seat;
    glm::vec2 at{ 0.0f };
    float turn = 0.0f;      // degrees: the way they face (in bed: head to the opposite side)
    float height = 0.0f;    // above the floor: the mattress's top; chairs and the floor 0
    kke::CrowdAction action = kke::CrowdAction::Sit;
    float spread = 0.0f;    // > 0: people stand within this (a queue, an aisle)
    int capacity = 1;
    float row = 0.0f;       // > 0: side by side this far apart instead (kke::CrowdSpot::row: the staff)
};

struct Interior {
    std::vector<RoomPiece> pieces;
    std::vector<RoomSpot> spots;
};

// A room of the modular kit (TownKit.h), in its own frame: x across, +z to the street (the door and
// the windows), the inside walls at +-half. What stands in it keeps 0.15 m clear of them.
// A cottage (3 x 2 kit cells: 7.24 x 4.74 m inside, the door in the middle of the front): a double and
// a single bed, the kitchen, the couch and a table.
Interior cottageInterior();
// A town shop of kind Cafe, Bakery, Shop or CornerShop (a kit shop, 4.74 m square inside, glass at the
// front): the counter at the back, staff behind it, tables or shelves for the customers. Empty for other kinds.
// Task 156i: laid out from the room's inside half size (KitRoom::half, x across, y front to back), its
// counter and staff against the back wall whatever its depth; 4.74 m square by default (133i's shop).
Interior shopInterior(kke::LifePlaceKind kind, glm::vec2 half = glm::vec2(2.37f));
// A flat over a shop (4.74 m square): a couch, a rug, a table and chairs, a shelf; `look` picks which.
// Nobody is seen in the flats (kke::LifeSim keeps people at home out of sight), so it has no spots.
Interior flatInterior(uint32_t look);

// A point of a room whose middle is `mid` (its floor), turned `yaw` degrees (its front to
// (sin yaw, cos yaw)), to the world.
glm::vec3 roomToWorld(const glm::vec3& mid, float yaw, glm::vec2 at, float up = 0.0f);

// A room's spot as a CrowdSpot at `mid`/`yaw`: inside, staff only (passers-by never take it).
kke::CrowdSpot roomCrowdSpot(const RoomSpot& s, const glm::vec3& mid, float yaw);

} // namespace kke_crowd
