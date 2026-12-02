#pragma once

// RoomFit: furniture and other pieces fitted into rooms by their boxes (Kees 2026-12-01: "everything is boxed out
// already ... if it doesn't fit, you don't put it. But of course, you also need to define your own walls"). Shared by
// every game: a house's rooms, a shop's floor, a dungeon room's props. Pure CPU, no world, no window.
//
//   khy::roomfit::Room living{ "living", { { -3.6f, -2.3f }, { -1.3f, 2.3f } } };   // floor x/z, wall face to wall face
//   living.keepClear.push_back({ { -1.9f, 1.4f }, { -1.3f, 2.3f } });               // the doorway stays free
//   khy::roomfit::Item couch{ "7f3c...", { 1.83f, 1.13f }, { -2.9f, -1.4f } };     // id (UUID), footprint, wanted spot
//   const khy::roomfit::Result r = khy::roomfit::fit({ living }, { couch });
//   // r.placed: {id, room, centre, quarter}; r.rejected: {id, why}
//
// How it decides (each item in the order given, so what an item gets depends only on the rooms and the items before it
// in the list, never on anything else in the level: one prop more or less elsewhere moves nothing):
//   - its room: Item::room when named, else the room whose floor holds `want`, else the nearest one.
//   - its footprint is its box seen from above (Item::size, x along the room's x at quarter 0). Quarter turns are
//     tried after it standing as given, when Item::turns allows them (a turn swaps the footprint's sides).
//   - the gap to the walls is Settings::gap where the room has it, less (down to Settings::tight) for a piece that only
//     just fits across; narrower than size + 2 x tight, the turn is not tried further.
//   - Item::againstWall (a wardrobe, a bookshelf, a bed's head): its back to the wall nearest `want`, `tight` from the
//     face, turned so (a model faces +z: the -z wall takes it as given, -x a quarter turn, +z a half, +x three
//     quarters; without turns only the -z wall), slid along that wall to the nearest free spot (up to `tight` from
//     the corners: a fridge and a counter stand side by side into the corner); the next nearest wall when it's full.
//   - otherwise its centre is `want` held inside the room by that gap; when that spot overlaps a piece already placed or a
//     keep-clear area (with Settings::clearance between), the nearest free spot on a Settings::step grid is taken.
//   - no turn fits or no spot is free: rejected, with why ("2.89 x 0.60 m is bigger than room living (2.31 x 4.60 m), turned too",
//     "no free spot in room living"), so the game can log it and leave it out. Nothing is ever placed into a wall.
// Ideas: axis-aligned bounding boxes and first-fit placement as interior layout tools use them (Merrell, Schkufza and
// Koltun 2011, "Interactive Furniture Layout Using Interior Design Guidelines": clearance and pathway constraints;
// Yu et al. 2011, "Make It Home"); written anew.

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

class ScriptVM;

namespace roomfit {

// A rectangle on the floor plan: x and z, metres.
struct Rect {
    glm::vec2 min{ 0.0f }, max{ 0.0f }; // x and z, m
    // Its width (x) and depth (z).
    glm::vec2 size() const { return max - min; }
    // True when the point (x, z) is inside it, edges included.
    bool holds(glm::vec2 p) const { return p.x >= min.x && p.x <= max.x && p.y >= min.y && p.y <= max.y; }
};

// A room: the floor between its wall faces, and the areas to keep clear.
struct Room {
    std::string id;
    Rect floor;                  // wall face to wall face (what sticks out of a wall, a window frame, already taken off)
    std::vector<Rect> keepClear; // doorways, a path: nothing is placed over them
};

// A piece to place: its box from above, where it should stand and how it may be turned.
struct Item {
    std::string id;           // the piece's UUID (what the result is keyed by)
    glm::vec2 size{ 0.0f };   // its box from above: x, z (m) standing as given
    glm::vec2 want{ 0.0f };   // where it should go (its centre)
    std::string room;         // "" = the room holding `want`
    bool turns = true;        // quarter turns may be tried when it doesn't fit as given
    bool againstWall = false; // its back to the nearest wall (a wardrobe, a bed's head): `tight` from that wall's face
};

// How tightly pieces are packed (metres).
struct Settings {
    float gap = 0.25f;       // m kept to the walls where there is room for it
    float tight = 0.005f;    // m at least, for a piece that only just fits across
    float clearance = 0.03f; // m between pieces, and to a keep-clear area
    float step = 0.05f;      // m: the grid the free spot is looked for on
};

// Where a piece ended up: the room, its centre and its quarter turns.
struct Placed {
    std::string id, room;
    glm::vec2 centre{ 0.0f }; // x, z
    int quarter = 0;          // quarter turns about up, +z turning toward +x (0..3; free-standing pieces 0 or 1)
};

// A piece that could not be placed, and why.
struct Rejected {
    std::string id, why;
};

// Everything placed, and everything rejected.
struct Result {
    std::vector<Placed> placed;
    std::vector<Rejected> rejected;
};

// Fits each item into a room by its box: never through a wall, never over a keep-clear area or another piece.
Result fit(const std::vector<Room>& rooms, const std::vector<Item>& items, const Settings& settings = {});

// rooms.fit{rooms = {{id, min, max, keepClear = {{min, max}...}}...}, items = {{id, size, at, room, turns}...},
//           gap, tight, clearance, step} -> {placed = {{id, room, pos, quarter, yaw}...}, rejected = {{id, why}...}}
// (yaw = 90 x quarter degrees, as breakable.box{yaw} and physics.box take it)
// (Vecs: x and z used; pos keeps the item's `at` height). Called from ScriptGen::bind.
void bindLua(ScriptVM& vm);

} // namespace roomfit
} // namespace khy
