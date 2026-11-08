#pragma once

// Furnished rooms for the crowd demo (docs/LIVING_TOWN.md "Interiors"):
// what stands in a cottage on the town's edge and in the town's cafes,
// bakeries and shops, and where people lie, sit and work in them. Pure data
// in the room's own frame, metres: x across, +z towards the front (the
// door, the street), y up from the floor. CrowdDemoModule and TownLayout
// put them in the world (roomToWorld) as model pieces and kke::CrowdSpot
// spots with `inside` set, and kke::LifeSim sends people to them.

#include "kke/BigCrowd.h"
#include "kke/LifeSim.h"

#include <glm/glm.hpp>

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
};

struct Interior {
    std::vector<RoomPiece> pieces;
    std::vector<RoomSpot> spots;
    // Floor rectangles (x0, z0, x1, z1) for the walls-off view, when the building's own floor
    // goes with its walls (the cottages' floors are a metre up).
    std::vector<glm::vec4> floors;
    float floorHeight = 0.0f; // the floor above the building's bottom
};

// The cottages' (POLYGON Farm SM_Bld_Farmhouse_01 and _02): a double and a single bed, a kitchen,
// the couch and a table. Empty for another building.
Interior cottageInterior(const std::string& building);
// A town shop of kind Cafe, Bakery or Shop (a POLYGON City SM_Bld_Shop, 5 x 5 m): the counter,
// staff behind it, tables or shelves for the customers. Empty for other kinds.
Interior shopInterior(kke::LifePlaceKind kind);

// A point of a room whose middle is `mid` (its floor), turned `yaw` degrees (its front to
// (sin yaw, cos yaw)), to the world.
glm::vec3 roomToWorld(const glm::vec3& mid, float yaw, glm::vec2 at, float up = 0.0f);

// A room's spot as a CrowdSpot at `mid`/`yaw`: inside, staff only (passers-by never take it).
kke::CrowdSpot roomCrowdSpot(const RoomSpot& s, const glm::vec3& mid, float yaw);

} // namespace kke_crowd
