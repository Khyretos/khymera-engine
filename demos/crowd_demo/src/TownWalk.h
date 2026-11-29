#pragma once

// Task 156k: walking through a building without passing through its walls
// (docs/LIVING_TOWN.md "Buildings"). The interior walk (KHY_CROWD_VIEW=inside)
// went in a straight line from the street door to the lift, through the edge
// of a wall in the lobby (PC run 2026-11-15 21:20; Kees hates clipping). Here
// a storey's walls are line segments on the floor (doorways left open), and a
// way from one point to another goes from doorway to doorway, keeping a
// body's radius off every wall: the shortest such way over the doorways'
// approach points (a visibility graph, Lozano-Perez and Wesley 1979).
//
// Pure data, no GPU; tests/test_town_walk.cpp.

#include "TownKit.h"

#include <glm/glm.hpp>

#include <vector>

namespace khy_crowd {

// A solid stretch of wall on the floor plan (world x, z). a == b: a post (a pillar).
struct WalkWall {
    glm::vec2 a{ 0.0f }, b{ 0.0f };
    float thick = 0.0f; // its own half thickness (a pillar's half side)
};

// A doorway: its middle and the wall's normal there (either way).
struct WalkDoor {
    glm::vec2 mid{ 0.0f }, normal{ 0.0f, 1.0f };
};

struct WalkPlan {
    std::vector<WalkWall> walls;
    std::vector<WalkDoor> doors;
};

// The walls and doorways of storey `storey` (every unit's pieces there: party and outside walls
// too) within `reach` metres of `near` (x, z). Doorways are taken as the module's middle 0.9 m
// (the kit's door pieces; TownDresser::kitBox's stand-ins: 0.75..1.75 and 0.8..1.7). A lift's
// doorway counts as one only when `liftsOpen`. A stair's cell and a lift's shaft are solid.
// `cellsSolid` false leaves the stair and shaft cells open (a guard for a camera that rides the lift).
WalkPlan walkPlan(const std::vector<KitPiece>& kit, int storey, glm::vec2 near, float reach, bool liftsOpen = true, bool cellsSolid = true);

// The shortest way from `from` to `to` (both x, z) keeping `radius` off every wall: the points
// after `from`, `to` last. A straight line when it is clear; through the doorways' approach
// points (0.7 m either side of each) otherwise; just `to` when there is no clear way.
std::vector<glm::vec2> walkRoute(const WalkPlan& plan, glm::vec2 from, glm::vec2 to, float radius);

// Whether the straight line a..b keeps `radius` off every wall.
bool walkClear(const WalkPlan& plan, glm::vec2 a, glm::vec2 b, float radius);

// `p` moved the least way out of every wall it is within `radius` of (a camera's last guard).
glm::vec2 walkKeepClear(const WalkPlan& plan, glm::vec2 p, float radius);

} // namespace khy_crowd
