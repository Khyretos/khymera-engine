#pragma once

// What every generated building must pass, whatever rules made it (task 156e, docs/LIVING_TOWN.md
// "Rules per kind"). TownRules.h says how each kind is made; these say what a result may never be:
// Kees 2026-11-15, "a stair in front of a wall, stores without roof". Each check names what it found
// so a test (tests/test_town_validate.cpp, many seeds) and the demo's log can say where.
//
// - Shell (validateKit): every built cell of every storey has its floor (but a stair's hole) and,
//   on the unit's top there, a roof (flat, or the house's pitched one over its footprint); every
//   outside edge has a wall; no window beside a stair.
// - Plan (validatePlan): every room cell is a built cell of the storey and in one room only; every
//   room can be reached; doorways only between two rooms; the stair's open side is open (no wall,
//   no doorway half in front of the flight) onto a room of the storey, and its other sides walled.
// - Furniture (validateFurniture): inside its room, clear of every doorway's and the stair's way
//   through, no two pieces overlapping, a tall piece only against a blank wall, nothing in a stair.

#include "FloorPlan.h"
#include "TownKit.h"

#include <string>
#include <vector>

namespace kke_crowd {

struct InteriorRules;

struct TownProblem {
    std::string check;  // "roof", "floor", "outside wall", "stair window", "room cell", "reach", "door", "stair open", "stair wall", "furniture ..."
    std::string detail; // what and where, for a person
    int unit = -1;      // the plan's unit (not the town's numbering)
    int storey = -1;
};

// The shell buildKit made of `plan` (its pieces in the town's frame, `firstUnit` the town's number of
// the plan's first unit).
std::vector<TownProblem> validateKit(const KitPlan& plan, const KitBuilt& built, int firstUnit = 0);

// A unit's storey plans (planUnit's result).
std::vector<TownProblem> validatePlan(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys);

// Task 156i, circulation (Kees 2026-11-15: "if you want to reach the last floor, you should be able to
// reach that, whether it's by stairs or by elevator"): a building of two storeys or more has a stair or
// a lift on every storey; every room of every storey is reached from the street through doorways, up
// the stairs and in the lift; and no bedroom, bathroom, kitchen or office opens only onto another such
// room (it opens onto a hall, a landing, a corridor or the living room).
std::vector<TownProblem> validateCirculation(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys);

// Task 204, the building rule book (kke/RuleBook.h's engine, book "building"; docs/RULE_BOOKS.md "Buildings"): the
// building as a map of places (the street, every room of every storey, the roof) and the ways between them (doorways,
// the street doors, stairs, the lift, the stair shaft's top onto a flat roof), checked by rules:
//   street-reaches-every-room   from the street door every room of every storey can be reached
//   end-reachable, can-leave    the roof (or the top storey) can be reached, and the way back to the street
//   flats-are-whole             every flat has a front door, and from it every room of the flat is reached without
//                               leaving the flat (so an apartment door leads to its bathroom, living room, bedrooms)
// and one more that is about cells, not places: stairs-have-room-in-front: the stair's open side onto a hall, landing,
// corridor or living room (not a bedroom, bathroom or kitchen) with a free tile or two in line, never straight onto a
// wall or a doorway. A failed rule is a TownProblem named after it; none means the building can be walked.
std::vector<TownProblem> validateBuildingRules(const KitPlan& plan, size_t unit, const std::vector<StoreyPlan>& storeys);

// One storey's furniture (furnishPlan over its rooms), against the rules' clearances.
std::vector<TownProblem> validateFurniture(const KitPlan& plan, size_t unit, int storey, const StoreyPlan& sp, const std::vector<PlanFurniture>& items,
                                           const InteriorRules& rules);

// The problems as one line each ("unit 3 storey 1: roof: cell (2, 0) has no roof").
std::string describe(const TownProblem& problem);

} // namespace kke_crowd
