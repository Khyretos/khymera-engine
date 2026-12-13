#pragma once

// Learned from: shortest walks on the grid, Dijkstra 1959 ("A note on two problems in connexion with graphs"); solids
// grown by the walker's radius as Recast cuts a navmesh (Mononen 2009, recastnavigation, zlib; idea only, written anew).
// WalkReach: can a person walk from the way in to every room and to every piece they would use? (Kees 2026-12-06: "you
// should be able to get to all the places walking ... drawing a line with the width of the character ... if you put a bed,
// I should be able to get to the bed and lie on the bed ... If there is a night table next to the bed, it should not
// interrupt me ... there should be navigation from the entrance of whatever building space you make to each and every room".)
// Shared by every game that makes or dresses rooms: the crowd demo's city, Kreative Destruction's house, a dungeon's rooms.
// Pure CPU, no world, no window.
//
//   khy::walkreach::Plan plan;
//   plan.bounds = { { -6, -5 }, { 6, 5 } };                       // the floor, x and z (m)
//   plan.entrances = { { 0.0f, -5.4f } };                          // just outside the front door
//   plan.solids.push_back({ "wall-s-left", { { -6, -5.1f }, { -0.5f, -4.9f } } }); // walls with their doorways left open
//   plan.solids.push_back({ "<bed uuid>", { { 2, 1 }, { 3.6f, 3 } } });          // furniture, its box from above
//   std::vector<khy::walkreach::Target> t{ khy::walkreach::roomTarget("bedroom", bedroomFloor),
//                                          khy::walkreach::useSpot("<bed uuid>", "bed", bedBox, khy::walkreach::Side::Long) };
//   const khy::walkreach::Result r = khy::walkreach::check(plan, t);   // r.unreached == 0: livable
//
// How it decides: the floor is a grid of `cell` squares. A square is solid where any solid's box covers its centre, and
// "too close" where the walker's body (a circle of `radius`) would touch a solid with its centre there: the solids are
// grown by the radius, as a navmesh is cut (Recast's walkable radius; KD's tests/house_walk.lua did the same by hand).
// The free squares are flood-filled from every entrance (8 neighbours, a diagonal only where both of its sides are free,
// so the walker never squeezes between two corners). A target is reached when the walker's centre can stand in its area:
// a room's floor (the walker can enter it), a strip beside a bed (lie on it), in front of a sink or a wardrobe (use it).
// A target not reached names the solid that blocks it: the one whose removal alone would let the walker get there, else
// "walled off" (a wall or the plan itself). That tells a placer which piece to move.
// Ideas: walkable-space checks of interior layout research (Merrell, Schkufza and Koltun 2011, "Interactive Furniture
// Layout Using Interior Design Guidelines": circulation and clearance terms; Yu et al. 2011, "Make It Home": accessibility
// and pathway costs) and the grown-obstacle walkable grid of navmesh builders (Mononen, Recast); written anew.

#include "khy/RoomFit.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

class ScriptVM;

namespace walkreach {

using Rect = roomfit::Rect;

// Something on the floor plan a person can't walk through, seen from above at body height: a wall (its doorways left out
// as gaps), a piece of furniture (its turned box). Rugs and things under knee height that you step over are left out.
struct Solid {
    std::string id; // the piece's UUID, or a name for a wall
    Rect box;
    // Part of the building (a wall): named as what blocks a target only when no piece that can be moved does on its own
    // (as a nav mesh's static geometry against its obstacles).
    bool fixed = false;
};

// The floor and what stands on it.
struct Plan {
    Rect bounds;                      // the area looked at (x and z, m); outside it is solid
    float cell = 0.1f;                // m: the grid
    float radius = 0.3f;              // m: half the walker's width (a person's shoulders, about 0.6 m across)
    std::vector<glm::vec2> entrances; // where the walker comes in (x, z): just outside or inside the front door
    std::vector<Solid> solids;
    bool explain = true;              // name what blocks each target not reached (a flood fill more a solid near it, up to 12)
};

// A place the walker must be able to reach: their centre has to be able to stand somewhere in `area`.
struct Target {
    std::string id;   // the room's or the piece's id
    std::string kind; // "room", "bed", "sink", ... (what it is, for the report)
    Rect area;
    // A piece's own box (useSpot sets it): the walker must also see it from where they stand, with no wall between, so
    // a strip that reaches through a wall into the next room does not count. Empty (zero size) for a room.
    Rect piece;
    // Targets of one group count as one: it is reached when any of them is (a room of many squares, each its own target,
    // is walked into when any square is). Empty: on its own.
    std::string group;
};

// Which sides of a piece it is used from.
enum class Side : uint8_t {
    Front, // a sink, a wardrobe, a cooker, a sofa, a mirror: the side it faces
    Long,  // a bed, a table: either long side
    Any,   // any side (a table in the middle of a room)
};

// The target of a room: the walker can enter it (stand anywhere on its floor away from its walls).
Target roomTarget(const std::string& id, const Rect& floor);
// The target of a piece: a strip `depth` m wide along the side(s) it is used from, just outside its box. `front` is the
// way it faces (a unit vector on the floor, x and z); it is used for Side::Front only.
Target useSpot(const std::string& id, const std::string& kind, const Rect& box, Side side, glm::vec2 front = { 0.0f, 1.0f }, float depth = 0.6f);

// One target's answer.
struct TargetResult {
    std::string id, kind;
    bool reached = false;
    bool covered = false;        // reached, or another target of its group is: it counts as reached
    float walk = 0.0f;           // m: the length of the shortest walk to it on the grid (0 when not reached)
    glm::vec2 standAt{ 0.0f };   // where the walker stands: the nearest reached square in its area
    std::string blockedBy;       // not reached: the solid whose removal alone would let the walker reach it, or "walled off"
    std::vector<glm::vec2> path; // reached: the walk from an entrance to standAt, one point a square
};

// What a square of the grid is (Result::cells).
enum class Cell : uint8_t { Solid, TooClose, Free, Reached };

// Every target's answer, and the grid for a picture.
struct Result {
    std::vector<TargetResult> targets;
    int unreached = 0;         // targets not covered, a group counted once
    int cols = 0, rows = 0;    // the grid: column along x from bounds.min.x, row along z from bounds.min.z
    std::vector<Cell> cells;   // cols x rows, row by row
    float reachedShare = 0.0f; // of the free floor (not solid, not too close), how much the walker reaches (0..1)
    // Every target reached (or its group covered).
    bool ok() const { return unreached == 0; }
};

// The flood fill and every target, as above.
Result check(const Plan& plan, const std::vector<Target>& targets);

// A top-down picture of the result: RGB, `scale` pixels a square, row 0 at the plan's +z edge (north up as a plan is
// drawn). Solid dark grey, too close mid grey, free but not reached red, reached pale green; each reached target's walk
// a blue line, its area outlined green, an unreached target's area filled orange; entrances white.
std::vector<uint8_t> picture(const Result& result, const Plan& plan, const std::vector<Target>& targets, int scale, int* width, int* height);

// rooms.walk{min, max, cell, radius, entrances = {Vec...}, solids = {{id, min, max, fixed}...}, targets = {{id, kind, min, max, group}...},
//            } ->
//   {ok, unreached, share, targets = {{id, kind, reached, covered, walk, pos, blockedBy}...}}
// rooms.useSpot{id, kind, min, max, side = "front"|"long"|"any", front = Vec, depth} -> {id, kind, min, max, piece = {min, max}} (a target)
// (Vecs: x and z used.) Called from ScriptGen::bind next to rooms.fit.
void bindLua(ScriptVM& vm);

} // namespace walkreach
} // namespace khy
