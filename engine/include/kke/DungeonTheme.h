#pragma once
// Credit: the idea of five corridor cell types (dead end, hallway, corner, junction, all-way) that a
// theme maps to pieces is catprisbrey/timchi_maze_generation (MIT, github.com/catprisbrey); the idea
// that a generator emits abstract markers (ground, wall, door, corridor straight/corner/T/cross, light,
// room centre, decor away from wall, ground clutter) and a theme maps markers to pieces with
// probabilities is the "theme graph" of a Godot 4.6 blueprint-dungeon plugin shown in a video
// (research/souls-dungeon-tools.md, row "Godot 4.6 procedural plugin"). Both are learned from and
// written anew here; no code is copied. The clutter fill is Wave Function Collapse (kke/Wfc.h,
// Gumin 2016).

#include "kke/Gen.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// Marker themes and the dungeon dressed from its graph (task 173, docs/WORLD_GENERATORS.md,
// plan research/souls-dungeon-tools.md section 9).
//
// A generator never names a mesh. It lays rooms out from the mission graph and emits markers; a
// theme file (assets/themes/<name>.theme.json) says which kit pieces a marker becomes, how often,
// and where. The same layout in another theme looks different.
//
//   corridor cell types   classify(): every corridor cell is a dead end, a hallway (straight), a
//                         corner, a T junction or a crossing, with the turn that fits it
//   theme graph           several themes in order; room i takes the theme of its depth band (the
//                         entrance the first, the boss room the last), a corridor cell the theme
//                         of the nearest room
//   dressing              each theme entry places pieces per room or per corridor cell; "ground-
//                         clutter" is filled by WFC so props never block a doorway and the free
//                         floor stays in one piece
namespace kke::gen::theme {

// What a corridor cell is, by how many of its four sides are open.
enum class Corridor : uint8_t { DeadEnd, Straight, Corner, Tee, Cross };

// The marker kind of a corridor type: "corridor-dead-end", "corridor-straight", "corridor-corner",
// "corridor-tee", "corridor-cross".
const char* corridorMarker(Corridor kind);

// One corridor cell and what it is. yaw (degrees, as Marker::yaw): straight 0 runs east-west and
// 90 north-south; a corner's open sides are (+x,+z) 0, (-x,+z) 90, (-x,-z) 180, (+x,-z) 270; a tee's
// closed side is -z 0, +x 90, +z 180, -x 270; a dead end's open side is +x 0, +z 90, -x 180, -z 270.
struct CorridorCell {
    glm::ivec2 cell{ 0 };
    Corridor kind = Corridor::Straight;
    float yaw = 0.0f;
};

// Whether a cell is part of a room (not a corridor).
using IsRoom = std::function<bool(int x, int y)>;

// The room test of a layout: inside a node's rectangle, or a WFC room or door block.
IsRoom roomTest(const Layout& layout);

// Every open cell that is not in a room, row by row, with its type. A cell with no open side is skipped.
std::vector<CorridorCell> classify(const Layout& layout, const IsRoom& isRoom);

// ---------------------------------------------------------------- theme files

// Which kit piece: a role (kit::Role name) with all of `all` tags and none of `none`.
struct PieceWant {
    std::string role;
    std::vector<std::string> all, none;
};

// One rule: where a marker goes in a room or corridor, and which pieces it becomes.
struct Entry {
    std::string marker;           // "room-centre", "decor-away-from-wall", "decor-along-wall",
                                  // "ground-clutter", "corridor-<type>", "corridor-light"
    std::vector<PieceWant> picks; // one is chosen per marker, by the layout's seed
    float chance = 1.0f;          // per marker (corridor markers and clutter); 1 always
    int every = 0;                // corridor markers: only every Nth cell of the type (0 every one)
    int minCount = 1, maxCount = 1; // per room (decor markers)
    std::string rooms;            // "" every room, else "entrance", "boss" or "dead-end"
    glm::vec3 offset{ 0.0f };     // metres, in the marker's own turn
    float yaw = 0.0f;             // added to the marker's yaw
    bool randomYaw = false;       // a quarter turn picked at random on top
    bool collide = false;
    float height = 0.0f;          // metres above the floor
    bool tall = false;            // clutter: a tall piece (never beside another piece)
};

// A theme: a name, the kit it picks from and its entries.
struct Theme {
    std::string name, title, kit = "POLYGON_Dungeon";
    std::vector<Entry> entries;
    // How the WFC clutter weighs an empty cell, a small piece and a tall piece (a theme's "clutter" object).
    double emptyWeight = 6.0, smallWeight = 1.2, tallWeight = 0.5;
};

// Reads a theme from JSON text. False with `why` (line-free, names the entry) when it is not one.
bool parse(const std::string& json, Theme& out, std::string* why = nullptr);
// Loads assets/themes/<name>.theme.json (KKE_THEMES_DIR first; the project's assets/themes folder when
// the layout runs in a project). False with `why` when missing or not valid.
bool load(const std::string& name, Theme& out, std::string* why = nullptr);
// Looks for theme files only in these folders (tests); an empty list goes back to the usual ones.
void setFolders(std::vector<std::filesystem::path> folders);
// The names of the theme files found, sorted.
std::vector<std::string> available();
// Checks a theme against a kit: every pick must find a piece (the entries that find none).
std::vector<std::string> unresolved(const Theme& theme);

// ---------------------------------------------------------------- dressing

// The theme (index into the list) each node takes: the entrance (the node of kind "entrance") 0, the boss
// room (kind "boss") the last, the rest by intensity in equal bands.
std::vector<int> assign(const Layout& layout, size_t themeCount);

// Dresses the layout: classifies the corridors, emits the markers and places the pieces of each room's
// theme (stage `ctx.stage()`). `names` is the theme graph (one or more). Fails the context when a theme
// cannot be loaded. Stats: theme-rooms, theme-markers, theme-pieces, theme-clutter, corridor-*.
void dress(Context& ctx, const std::vector<std::string>& names);

// A top-down picture of the layout (rooms tinted by theme, corridor types coloured, pieces as dots):
// RGBA, width * height * 4 bytes, `scale` pixels a cell. For stills and the editor's plan.
struct Still {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
};
// `themes` is how many themes dressed it (their rooms get one tint each; 1 when it is not known).
Still renderStill(const Layout& layout, int scale = 8, size_t themes = 1);
// Writes a still as a PNG. False when it cannot be written.
bool writeStill(const Still& still, const std::string& path);

} // namespace kke::gen::theme
