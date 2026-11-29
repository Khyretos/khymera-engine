#pragma once

// The town's inside walls as the one building model (task 158-9b, khy/Blueprint.h): what the floor plans
// (FloorPlan.h) built, as a document with one wall place per cell edge, and hand edits laid over it again
// whenever the town is generated, so a wall taken out of a house stays out after a regenerate, as in the
// dungeon (task 158-9). Pure data: no GPU, no scene.
//
// Keys are the Blueprint's: "e:<storey>:<x>,<y>:<side>" with the plan's own cell (the town's grid: every
// unit has its own cells, so a key names one wall of one building) and the side a wall stands on, East
// or South of the cell (an edge is named from its west or north cell, whichever way the plan wrote it).
// The stair's and the lift's open sides are not wall places (they can never be walls).

#include "FloorPlan.h"

#include "khy/Blueprint.h"

#include <vector>

namespace khy_crowd {

// The inside walls of one building's storeys as wall places: a wall, a doorway (Door), an open edge (Open).
khy::blueprint::Document buildingBlueprint(const std::vector<StoreyPlan>& plans, uint64_t seed, float cellMetres);

// The plans after the edits: a wall removed from the document is gone from the plan, a doorway or an
// opening put in is there, a wall added stands. Edits that name a place of no storey of this building are
// ignored (they belong to another building). Returns how many walls changed (0: the plans are untouched).
int applyBlueprintEdits(std::vector<StoreyPlan>& plans, uint64_t seed, float cellMetres, const khy::blueprint::Edits& edits);

} // namespace khy_crowd
