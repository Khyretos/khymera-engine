#pragma once

// Floor plans for the town's houses and flats (task 156c, docs/LIVING_TOWN.md "Floor plans";
// research note research/procedural-buildings-156a.md). Pure data from one seed, no GPU.
//
// A storey of a building is a grid of the kit's 2.5 m cells (TownKit.h). Its rooms are grown on that
// grid, so every inside wall stands on a cell edge and is a real kit piece, and the furniture is set
// against those walls. Learned from, and written anew (no code copied):
// - Lopes, Tutenel, Smelik, de Kraker and Bidarra 2010, "A Constrained Growth Method for Procedural
//   Floor Plan Generation": a seed cell per room, rooms grown as rectangles first, then into any free
//   cell next to them, until the footprint is full.
// - Merrell, Schkufza and Koltun 2010, "Computer-Generated Residential Building Layouts": the room
//   program and which rooms open to which (the public rooms, hall and living room, by the door; the
//   private ones off them; the bathroom off the hall, landing or a bedroom, never the kitchen).
// - Merrell, Schkufza, Li, Agrawala and Koltun 2011, "Interactive Furniture Layout Using Interior
//   Design Guidelines" and Yu et al. 2011, "Make It Home": furniture against a wall facing into the
//   room, clear of doorways and of each other (a first, rule-based pass; 156d refines it).

#include "khy/Random.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy_crowd {

enum class RoomKind : uint8_t { Hall, Living, Kitchen, Bedroom, Bath, Landing, Stair, Shop, Corridor, Elevator, Office };
const char* roomKindName(RoomKind kind);
// Task 156i: the rooms people walk through to reach the others (the hall, a landing, a corridor and,
// in a home, the living room), and the rooms that must open onto one of them (a bedroom, a bathroom,
// a kitchen, an office): never reached only through another bedroom or a kitchen.
bool isCirculation(RoomKind kind);
bool needsCirculation(RoomKind kind);

// A room of a storey: its cells (the plan's grid) and which flat it belongs to (-1: the house's own,
// the stair core's or the shop's).
struct PlanRoom {
    RoomKind kind = RoomKind::Living;
    std::vector<glm::ivec2> cells;
    int flat = -1;
    bool kitchenCorner = false; // task 156m: a living room with the kitchen in a corner (RoomWant::kitchenCorner)
};

// An edge between cell `cell` and cell `cell + dir` (dir one of the four axes) with an inside wall on it,
// a doorway in it or not.
struct PlanWall {
    glm::ivec2 cell{ 0 };
    glm::ivec2 dir{ 1, 0 };
    bool door = false;
    // Task 156e: no wall at all, the edge open from floor to ceiling (a stair's open side: the whole
    // flight is reached from the room it opens to, not through a doorway half in front of it).
    bool open = false;
    // Task 156i: the doorway is an elevator's (its landing door: KitRole::ElevatorDoor, not an inside door).
    bool lift = false;
};

// One storey's plan.
struct StoreyPlan {
    std::vector<PlanRoom> rooms;
    std::vector<PlanWall> walls;
    int entrance = -1; // the room the storey is entered by (its street door's, or the stair's)
    std::vector<glm::ivec2> blankBeyond; // as the brief's
    std::vector<PlanWall> outerDoors;
    // The room cell (i, j) is in, -1 when the storey hasn't it.
    int roomAt(glm::ivec2 cell) const;
};

// What a storey must hold. `cells`: the storey's cells. `fixed`: rooms placed before growing (the stair,
// the core's hall or landing). `entryCell`: the cell people come in by (its room is the entrance);
// `entryFrom`: the fixed room that cell is entered from (-1: the street). `front`: the street side
// (grid direction), where living rooms like to be. `forcedDoors`: doorways that must be there (a
// stair's top step onto a landing).
struct StoreyBrief {
    std::vector<glm::ivec2> cells;
    std::vector<PlanRoom> fixed;
    glm::ivec2 entryCell{ -1 };
    int entryFrom = -1;
    glm::ivec2 front{ 0, 1 };
    std::vector<PlanWall> forcedDoors;
    int flat = -1; // the grown rooms' flat
    // For the furniture: cells past whose edge the wall is blank (another unit's: a party wall), so tall
    // pieces may stand against it (the outside walls have windows), and the doors in the outside walls.
    std::vector<glm::ivec2> blankBeyond;
    std::vector<PlanWall> outerDoors;
};

// The rooms a storey of `cells` free cells is given (Merrell et al.'s program, cut to the kit's
// 6.25 m² cells): a house's ground floor (hall, living room, kitchen; and a bedroom and bathroom when
// it has no upper floor), a house's upper floor (bedrooms and a bathroom), or a flat.
// Task 156i: an office floor (a reception by the stair and lift, offices, the toilets).
enum class Program : uint8_t { HouseGround, HouseOnly, HouseUpper, Flat, Office };
struct RoomWant {
    RoomKind kind;
    int target; // cells
    bool kitchenCorner = false; // task 156m: a living room with the kitchen's pieces too (open plan)
};
std::vector<RoomWant> roomProgram(Program program, int cells);
// Task 156m, the flat's type (Kees 2026-12-06: "a one bedroom flat would be a hallway, a bathroom, a living room, a bedroom
// ... or a one room flat, or a student flat"): the rooms a flat of `minCells` to `maxCells` cells is given, in the order
// they grow (the first takes the entry cell), each of `target` cells; one of target 0 takes the cells left over.
struct FlatType {
    std::string name;
    int minCells = 1, maxCells = 1;
    std::vector<RoomWant> rooms;
};
// One room; studio (the room and a bathroom); student (a bedroom, a bathroom, the room); one bedroom (a hallway, the living
// room, a bathroom, a bedroom); two and three bedrooms (and a kitchen of its own).
const std::vector<FlatType>& defaultFlatTypes();
// The rooms of the first type a flat of `cells` cells fits (`name` gets its name); the last type when none fits.
std::vector<RoomWant> flatProgram(const std::vector<FlatType>& types, int cells, std::string* name = nullptr);

// Grows the program's rooms over the brief's free cells (Lopes et al.'s constrained growth), then
// puts the inside walls on every edge between two rooms and a doorway on one edge of each pair that
// joins the rooms into one tree from the entrance (public rooms first). Every cell ends in a room and
// every room can be reached.
//
// Task 156i (Kees 2026-11-15: "just rooms are generated, not a hallway"): a room that must open onto
// a hall, landing, corridor or living room (needsCirculation) but touches none gets a corridor, cut
// from the rooms between it and the nearest one (Marson and Musse 2010, "Automatic Real-Time
// Generation of Floor Plans Based on Squarified Treemaps Algorithm", section 3.4: the shortest path
// over the inside walls from the living room to every room without a way in, then widened into a
// corridor; here on the kit's cells, the shortest run of cells, taken from rooms that keep at least
// one cell and stay in one piece). The doors then come from the circulation first: a room reached
// through a hall, landing or corridor is never given its door from a bedroom or a kitchen.
StoreyPlan planStorey(const StoreyBrief& brief, const std::vector<RoomWant>& program, khy::Rng& rng);
// Task 156m: the bedrooms with more than one doorway (walked through: in a small one no bed fits with the doorways free).
size_t passageBedrooms(const StoreyPlan& plan);

// A piece of furniture placed in a plan room (the plan's frame, metres, cell (0, 0)'s corner at the
// origin, y up): its model, footprint middle and the direction its front faces (into the room), and
// its nominal footprint (width along the wall, depth into the room).
struct PlanFurniture {
    std::string model;
    glm::vec2 at{ 0.0f };
    glm::vec2 facing{ 0.0f, 1.0f };
    glm::vec2 size{ 0.0f }; // width, depth
    float lift = 0.0f;
    float scale = 1.0f;     // its model's own size times this (a bed shrunk to fit a small room)
    int room = -1;          // its room in the StoreyPlan
};

// The room's furniture by its kind (a bed and a wardrobe in a bedroom, a couch and a TV in the living
// room, the counters, oven and fridge in the kitchen, a bath, toilet and sink in the bathroom), each
// against a wall, inside the room, 0.9 m clear of every doorway and of the other pieces.
std::vector<PlanFurniture> furnishPlan(const StoreyPlan& plan, int room, uint32_t look);
// The same by another rule set's furniture lists and clearances (TownRules.h).
struct InteriorRules;
// Task 156m: asked of each spot a piece could go, best first, with the room's pieces placed before it: false passes it
// over for the next (the town's walk check: every room and every piece used must still be walked to).
using FurnitureAccept = std::function<bool(const std::vector<PlanFurniture>& before, const PlanFurniture& candidate)>;
std::vector<PlanFurniture> furnishPlan(const StoreyPlan& plan, int room, uint32_t look, const InteriorRules& rules, const FurnitureAccept& accept = {});

// A footprint (middle, width along `facing`'s side, depth along `facing`) is inside the plan room's
// cells, `margin` metres in from its walls.
bool footprintInRoom(const PlanRoom& room, glm::vec2 at, glm::vec2 facing, glm::vec2 size, float margin);

// Every room can be reached from the entrance through the plan's doorways (the stair's included).
bool planConnected(const StoreyPlan& plan);

// Task 156i: the rooms of `plan` that need circulation (needsCirculation) and have no doorway onto a
// circulation room (isCirculation) of the storey: reached only through another bedroom, a kitchen or
// a bathroom. A bathroom whose doorway is a bedroom's is that bedroom's en-suite (an office's: its own toilet), not one of them.
std::vector<int> roomsWithoutWayIn(const StoreyPlan& plan);

} // namespace khy_crowd
