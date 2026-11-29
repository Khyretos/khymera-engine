#pragma once

// Task 156d: the small things that make a room lived in (and a garden used), placed by Wave Function
// Collapse (khy/Wfc.h, task 162) on a grid over the free floor. Kees 2026-11-15: "a functional city
// with proper interior and decoration ... feel natural".
//
// The grid's cells are the floor not taken by furniture, the room in front of it, the doorways' ways
// through or the stair; each cell knows whether it is along a wall (and which way it faces) or in a
// corner. The tiles are "empty", "blocked" and one per kind of thing (TownRules.h ClutterRule); a
// thing only stands where its spot is offered, never next to another thing (a free cell between, so
// the room keeps its paths), at most its `max` of each and `maxTotal` in all. An empty cell's weight
// against the things' sets how full the room gets. The same seed gives the same room.
//
// Learned from Gumin's WaveFunctionCollapse (simple tiled model, adjacency + weights) and Stalberg's
// talks on using it for dressing (Bad North, EPC 2018); the solver is the engine's own.

#include "FloorPlan.h"
#include "TownRules.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy_crowd {

struct ScatterGrid {
    int width = 0, height = 0;
    float cell = 0.5f;
    glm::vec2 origin{ 0.0f };      // cell (0, 0)'s corner
    std::vector<uint8_t> usable;   // free floor
    std::vector<uint8_t> wall;     // along a wall (its back to it)
    std::vector<uint8_t> corner;   // two walls
    std::vector<glm::vec2> inward; // the way a thing there faces (away from its wall; any for the middle)
    std::vector<glm::vec2> away;   // each wall it is along, as a unit step away from it (a corner: two)
    glm::vec2 centre(int i) const {
        return origin + (glm::vec2(static_cast<float>(i % width), static_cast<float>(i / width)) + glm::vec2(0.5f)) * cell;
    }
};

struct Scattered {
    int item = -1;     // in the rules' list
    glm::vec2 at{ 0.0f };
    glm::vec2 facing{ 0.0f, 1.0f };
    glm::vec2 away{ 0.0f };
};

// The things for `grid`, or none when the solver gives up (its reason in `failure`).
std::vector<Scattered> wfcScatter(const ScatterGrid& grid, const std::vector<ClutterRule>& items, float emptyWeight, int maxTotal, uint64_t seed,
                                  std::string* failure = nullptr);

// A plan room's grid: its cells at `cell` metres, without `taken` (the furniture placed and the room in
// front of it, as footprints) and the storey's doorways' ways through and the stair.
ScatterGrid roomScatterGrid(const StoreyPlan& plan, int room, const std::vector<PlanFurniture>& taken, const InteriorRules& rules, float cell = 0.5f);

// A room's clutter as plan furniture (its rule's things, by WFC), ready for validateFurniture.
std::vector<PlanFurniture> clutterRoom(const StoreyPlan& plan, int room, const std::vector<PlanFurniture>& placed, const InteriorRules& rules, uint64_t seed,
                                       std::string* failure = nullptr);

} // namespace khy_crowd
