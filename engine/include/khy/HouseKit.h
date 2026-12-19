#pragma once

// HouseKit (G433, Kees 2026-12-08: "make a rijtjeshuis of 3 ... a 2 onder 1 kap ... and the villa ... part of our general
// town making system inside of the engine"): houses with real (Dutch) proportions, generated as data, for any game that
// builds towns. Pure CPU, no world, no window: a game turns the plan into pieces of its own (Kreative Destruction builds
// them as breakable structures, joined by the joint library; a demo as plain boxes).
//
//   khy::housekit::Params p;              // p.type = Type::Row, p.units = 3, p.seed = 7
//   const khy::housekit::House h = khy::housekit::generate(p);
//   // h.rooms, h.walls (with their doors and windows), h.stairs, h.plot (gardens, the brandgang, sheds, a pool),
//   // h.pieces (every wall, floor and roof cut into its layers: brick, cavity, inner leaf, plaster ...), h.joints
//   // (which joint types tie two materials where they touch), h.report (the livable check, khy/WalkReach.h).
//
// Each house is a floor plan per unit and storey, laid out as such houses are (a template per type, sized from the seed
// within typical Dutch ranges; theory, docs/HOUSE_KIT.md): a rijtjeshuis has the hall with the stairs and the toilet at the
// front, the living room through to an open kitchen at the back, three bedrooms and a bathroom off the landing upstairs;
// a twee-onder-een-kap the same, wider, with a utility room and a drive to a shed; a villa a central hall, study, living
// room, kitchen and dining room, four bedrooms (one with its own bathroom) round a gallery.
//
// The livable rule (Kees 2026-12-06, project memory livable-buildings-156): from the street, a person (0.6 m across) walks
// to every room, the foot of every stair, every fixture they use (bed, toilet, shower, sink, cooker, fridge, sofa) and,
// outside, the back garden, the shed and the brandgang. Every storey is checked on its own (an upper one is entered at its
// stair's top). h.report.ok() is that rule; generate() keeps it (a test runs every type over many seeds).
//
// Coordinates: x across the street front, z away from the street (the street is at z < 0), y up; metres. A house is
// generated at the origin; the caller moves it.

#include "khy/WalkReach.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace khy {

class ScriptVM;

namespace housekit {

using Rect = walkreach::Rect;

// The kind of house: what generate() lays out.
enum class Type : uint8_t {
    Row,   // a rijtjeshuis row (units in a row, every other one mirrored, party walls between)
    Semi,  // a twee-onder-een-kap: two mirrored homes under one roof, each with a drive and a shed
    Villa, // a detached villa on a big plot with a pool
};
// The type's name in files and scripts: "row", "semi", "villa".
const char* typeName(Type type);
// The type called `name` ("row", "semi", "villa"); false for any other name.
bool typeFromName(const std::string& name, Type* type);

// What is under a row's or a semi's roof (G482, Kees 2026-12-08: "variants with and without an attic, and a slanted roof
// that gives a room a sloped ceiling").
enum class Roof : uint8_t {
    Loft,  // a gable roof over a closed loft: no room up there (the attic floor is its floor; reached by a hatch, not a stair)
    Attic, // a gable roof over an attic room (zolderkamer): a fixed stair over the main one goes up to it, its ceiling the
           // roof's slopes; a person stands where the clear height is at least Params::headroom (a villa builds Loft)
    Flat,  // a flat roof (bitumen on insulation on the concrete deck, a parapet round it): no attic
};
// The roof's name in files and scripts: "loft", "attic", "flat".
const char* roofName(Roof roof);
// The roof called `name` ("loft", "attic", "flat"); false for any other name.
bool roofFromName(const std::string& name, Roof* roof);

// Where a car stands (G483, Kees 2026-12-08: "a villa with a driveway, a parking spot or a small garage; garages on the end
// houses of a row"). A villa: at the end of its drive beside the house. A row: beside each end house, its garden widened
// behind it. A twee-onder-een-kap keeps its drive and shed.
enum class Garage : uint8_t {
    None,    // no place for a car (a villa still has its drive)
    Parking, // a paved spot a car fits on
    Garage,  // a small brick garage (a car and room to walk round it), a garage door to the drive, a door to the garden
};
// The garage's name in files and scripts: "none", "parking", "garage".
const char* garageName(Garage garage);
// The garage called `name` ("none", "parking", "garage"); false for any other name.
bool garageFromName(const std::string& name, Garage* garage);

// A change by hand to the generated plan (G484): the editor's House kit panel makes them with its buttons, the house file
// keeps them and generate() makes them after laying the template out. They are made in a home's own plan, so every home of
// a row or a twee-onder-een-kap gets them (the homes stay alike, mirrored). Rooms are named as in their ids without the
// unit and storey ("hall", "bedroom2"). An edit that can't be made is left out and said why in the report (House::editNotes).
struct Edit {
    // What the edit does.
    enum class Op : uint8_t {
        Move,   // the wall between rooms a and b moves `by` m into b (a grows; negative: into a); its whole straight line moves
        Open,   // no wall between a and b: one open space (as a kitchen open to the dining room)
        Close,  // a wall between a and b again (an Open undone, or a plan's open pair closed: give it a door)
        Door,   // a doorway (0.83 m) in the middle of the longest stretch of wall between a and b
        NoDoor, // the doorways between a and b walled up
        Kind,   // room a becomes a room of kind `kind` (bedroom, study, ...: Room::kind)
    };
    Op op = Op::Move;
    int storey = 0;
    std::string a, b; // the rooms (b: not for Kind)
    float by = 0.0f;  // Move: m
    std::string kind; // Kind: the new kind
};
// "move", "open", "close", "door", "nodoor", "kind".
const char* editOpName(Edit::Op op);
// The op called `name`; false (op left as it is) when there is none.
bool editOpFromName(const std::string& name, Edit::Op* op);

// What a house is made from: its type, how many homes, sizes (0: from the seed within the type's range) and gardens.
struct Params {
    Type type = Type::Row;
    int units = 3;             // homes in the row (Row; Semi is always 2, Villa 1)
    uint32_t seed = 1;         // sizes within the type's range, which way the first home faces
    float width = 0.0f;        // m, one home's width (0: from the seed: row 5.1-5.7, semi 7.0-8.0, villa 12-15)
    float depth = 0.0f;        // m, one home's depth (0: from the seed: row 8.5-10, semi 9-11, villa 10-14 (scaled with width))
    float storeyHeight = 2.9f; // m floor to floor (2.6-2.7 clear under a 0.25 m floor)
    float floorThick = 0.25f;  // m: the floor build-up (concrete and screed)
    float roofPitch = 0.0f;    // degrees (0: 45 for row and semi, 35 for a villa)
    float frontGarden = 0.0f;  // m (0: row 3.5, semi 6, villa 8)
    float backGarden = 0.0f;   // m (0: row 10, semi 12, villa 18)
    float brandgang = 2.4f;    // m: the path behind a row's gardens, 2-3 people side by side (Kees 2026-12-08; 0: none)
    float walkerRadius = 0.3f; // m: half the walker's width for the livable check
    Roof roof = Roof::Loft;    // what is under the roof (row and semi; a villa has Loft or Flat)
    float headroom = 1.9f;     // m: an attic counts as floor where the clear height under the slopes is at least this
    Garage garage = Garage::None; // a villa's, or a row's end houses' place for a car
    float carLength = 4.6f;    // m: the car a parking spot or garage must hold (a family estate car)
    float carWidth = 1.9f;     // m, without its mirrors
    std::vector<Edit> edits;   // changes by hand (G484), made in this order after the template is laid out
};

// A place for a car (Params::garage): the spot or the garage's floor, where the car stands in it, and whether it fits.
struct Bay {
    std::string id;            // "u1.garage", "u3.parking"
    int unit = 0;
    bool covered = false;      // a garage (walls and a roof); false: an open parking spot
    Rect rect;                 // the floor: a spot's paving, a garage's inside (between its walls' faces)
    Rect car;                  // where the car stands, its nose to the street
    float doorWidth = 0.0f;    // m: the garage door (0 for a spot)
    float beside = 0.0f;       // m: the narrower clear width beside the car (to open a door and walk past)
    bool fits = false;         // the car, its doors' room (0.5 m one side) and, in a garage, its door, all fit
};

// A doorway or a window in a wall: `at` m along the wall from its start to the opening's middle.
struct Opening {
    // What the opening is: a door between rooms, a home's door to the outside, a window, a garden gate.
    enum class Kind : uint8_t {
        Door,      // between two rooms
        OuterDoor, // a home's front or back door
        Window,    // a window (sill over the floor)
        Gate,      // a garden gate in a fence
    };
    Kind kind = Kind::Door;
    float at = 0.0f, width = 0.8f;
    float sill = 0.0f, top = 2.1f; // m over the wall's foot
};

// A straight wall (axis aligned), its centre line from `a` to `b` on the floor (x, z).
struct Wall {
    enum class Kind : uint8_t {
        Outer, // the outside wall: brick, cavity, inner leaf, plaster
        Party, // between two homes: two inner leaves and a cavity
        Inner, // between two rooms of one home: a block wall, plastered
        Rail,  // a balustrade round a stairwell (1 m)
        Fence, // a garden fence or hedge
        Shed,  // a shed's wall (timber)
        Garage, // a garage's wall (brick on blocks)
    };
    Kind kind = Kind::Inner;
    glm::vec2 a{ 0.0f }, b{ 0.0f };
    float y = 0.0f, height = 2.65f, thickness = 0.1f;
    int storey = 0, unit = -1;        // unit -1: shared (a party wall, the plot's)
    int outside = 0;                  // Outer: which side is outside: +1 the left of a->b (seen from above, +y up), -1 the right
    std::vector<Opening> openings;
    std::string id;
    // How long the wall is along its centre line, in metres.
    float length() const { return glm::length(b - a); }
};

// A room of one storey of one home: one or more rectangles of floor (between the walls' centre lines).
struct Room {
    std::string id, kind; // kind: hall, living, kitchen, wc, bath, bedroom, landing, stair, study, dining, utility, ensuite
    int unit = 0, storey = 0;
    std::vector<Rect> rects;
    // Its floor area in m^2: its rectangles added up.
    float area() const;
};

// A straight flight from `bottom` (its first step's edge, middle) up to `top` (its last), on `rect` (the stairwell).
struct Stair {
    int unit = 0, fromStorey = 0;
    Rect rect;
    glm::vec2 bottom{ 0.0f }, top{ 0.0f };
    int risers = 15;
};

// Something on the plot (ground level): gardens, paths, a shed's floor, a pool, a terrace, a drive.
struct PlotArea {
    std::string id, kind; // garden, front_garden, path, brandgang, shed, pool, terrace, drive, street, parking, garage
    int unit = -1;
    Rect rect;
};

// A piece to use (a fixture): its box from above, the side a person uses it from, and the room it is in.
struct Fixture {
    std::string id, kind; // bed, wc, shower, sink, cooker, fridge, counter, sofa, desk, bath
    int unit = 0, storey = 0;
    std::string room;
    Rect box;
    float height = 0.9f;
    walkreach::Side side = walkreach::Side::Front;
    glm::vec2 front{ 0.0f, 1.0f };
};

// One box of the house, one layer of one part: what a game builds.
struct Piece {
    std::string id, material, role; // role: wall, party, inner, rail, fence, shed, floor, roof, gable, lintel, frame, pane, door, pool, shed_roof, garage, garage_roof
    std::string owner;               // the wall's, floor's or roof's id it is cut from
    int unit = -1, storey = 0;
    glm::vec3 pos{ 0.0f };           // the box's middle
    glm::vec3 size{ 0.0f };          // along its own x (the wall's run), y (up), z (through it)
    glm::quat rot{ 1.0f, 0.0f, 0.0f, 0.0f };
};

// A material: kg/m^3 and what it is like (for a game's physics); the names are the joints' keys.
struct Material {
    float density = 1000.0f;
    std::string like; // brick, concrete, wood, glass, metal, soft
};

// The livable check's answer, per storey of each home and for the plot.
struct Report {
    int unreached = 0;
    int targets = 0;
    std::vector<std::string> lines; // one per plan checked, then each target not reached ("u1 storey 1 bed bed-2: walled off")
    // True when every target was reached.
    bool ok() const { return unreached == 0; }
};

// One check plan with its targets and result (for pictures, a walk-through route, a test).
struct Check {
    std::string name;   // "plot" (ground level, with the house's ground floor) or "u<unit> storey <n>"
    int unit = -1, storey = 0;
    walkreach::Plan plan;
    std::vector<walkreach::Target> targets;
    walkreach::Result result;
};

// A generated house: its homes' rooms, walls, stairs, plot, fixtures, the pieces to build and the livable check.
struct House {
    Params params;
    float width = 0.0f, depth = 0.0f;  // one home
    int storeys = 2;                   // full storeys (the roof stands on the top of the last)
    bool attic = false;                // an attic storey (index `storeys`) under the roof: Roof::Attic on a row or a semi
    Rect footprint;                    // all homes, between the outer walls' centre lines
    Rect plot;                         // everything, the street included
    std::vector<Rect> unitRects;       // each home's footprint
    std::vector<glm::vec2> frontDoors; // just outside each home's front door (x, z)
    std::vector<Room> rooms;
    std::vector<Wall> walls;
    std::vector<Stair> stairs;
    std::vector<PlotArea> plotAreas;
    std::vector<Bay> bays;             // the places for a car (Params::garage)
    std::vector<Fixture> fixtures;
    std::vector<Piece> pieces;
    std::map<std::string, Material> materials;
    std::map<std::string, std::vector<std::string>> joints; // "a|b" (sorted) -> joint types of the joint library; "*" any other
    std::map<std::string, std::vector<std::pair<std::string, float>>> layers; // build-up per wall/floor/roof kind, outside first
    std::vector<Check> checks;
    Report report;
    float mass = 0.0f; // kg, every piece (volume x density)
    std::vector<std::string> editNotes; // per edit of params.edits that could not be made: "edit 2 (move hall|living): why"
    // The room called `id`, nullptr when there is none.
    const Room* room(const std::string& id) const;
    // The storeys a person walks on: the full ones and the attic.
    int levels() const { return storeys + (attic ? 1 : 0); }
};

// What a picked point of a storey's plan (x, z) is next to, for the editor's buttons (G484): the room `a` it is in and,
// across that room's nearest edge, the room `b` (empty when that edge is an outside wall). Names as in Edit. False when the
// point is in no room.
bool roomsAt(const House& house, int storey, glm::vec2 p, std::string* a, std::string* b);

// The clear height (m) under a gable roof's slopes over the top floor (storeys x storeyHeight) at `z` (m from the street,
// as the plan's z): 0 at the eaves' wall line, the most under the ridge; 0 for a flat roof.
float roofClearance(const House& house, float z);

// A house's parameters as a file (the editor's House kit panel saves them, house.plan{file = "<name>"} reads them):
// <folder>/houses/<name>.house.json; a name ending in .json is a path (relative to the folder). Always with '/'.
std::string paramsPath(const std::string& folder, const std::string& name);
// Writes `params` to the file at `path`; false, with the reason in *why, when it can't.
bool saveParams(const Params& params, const std::string& path, std::string* why = nullptr);
// Reads the params at `path` into *params; false, with the reason in *why, when the file is missing or wrong.
bool loadParams(const std::string& path, Params* params, std::string* why = nullptr);
// The params as the JSON text a .house.json file holds.
std::string paramsToJson(const Params& params);
// Params from .house.json text (fields left out keep their defaults); false, with the reason in *why, when it is wrong.
bool paramsFromJson(const std::string& text, Params* params, std::string* why = nullptr);

// The house of `params`. Deterministic: the same params give the same house.
// The sizes (m) a home is built at: a width or depth outside them is moved to the nearest end.
struct SizeRange {
    float widthLo, widthHi, depthLo, depthHi;
};
// The widths and depths a home of this type is built at (generate clamps to them; the editor's fields keep to them).
SizeRange sizeRange(Type type);
// What a typed size field holds: 0 (auto, the type's own) stays; under half of `lo` goes back to auto; under `lo` is
// raised to it and over `hi` lowered, so the field never shows a size that is not built (G433 PC n125).
float sizeField(float typed, float lo, float hi);

// A house from the params (the same params, the same house), checked into house.report.
House generate(const Params& params);

// The livable check of a house's rooms, walls, stairs, plot and fixtures (generate() runs it into house.report and
// house.checks); a game that moves or adds things runs it again.
Report check(House& house);

// Every piece of the house's walls, floors and roof (generate() fills house.pieces with it).
std::vector<Piece> buildPieces(const House& house, float* mass = nullptr);

// A walk-through of one check: from its entrance to every room (and, outside, the garden, shed, brandgang, pool) in turn,
// nearest first, each leg the shortest walk the livable check finds. For films, bots and a game's tour.
struct Route {
    std::string name; // the check's
    int unit = -1, storey = 0;
    std::vector<glm::vec2> path;    // x, z; corners only
    std::vector<std::string> stops; // the rooms and areas in the order walked to
    bool toStairs = false;          // the walk from the storey's entrance to the foot of the stairs up from it (an attic's)
};
// One walk-through route per check of the house (see Route).
std::vector<Route> routes(const House& house);

// A grid path with its straight runs joined (corners kept).
std::vector<glm::vec2> simplifyPath(const std::vector<glm::vec2>& path);

// house.plan{file = "<name>" (params saved by the editor; the fields below override them), type = "row"|"semi"|"villa",
//             units, seed, width, depth, storeyHeight, roofPitch, frontGarden, backGarden, brandgang, walkerRadius,
//             roof = "loft"|"attic"|"flat", headroom}
//   -> {type, roof, attic (true when it has an attic storey, index storeys), width, depth, storeys, footprint = {min, max}, plot = {min, max}, frontDoors = {Vec...}, rooms = {...},
//       walls = {...}, stairs = {...}, plotAreas = {...}, fixtures = {...}, pieces = {{id, material, role, owner, unit,
//       storey, pos, size, rot}...}, materials = {name = {density, like}}, joints = {["a|b"] = {...}}, mass,
//       report = {ok, unreached, targets, lines}, routes = {{name, unit, storey, toStairs, path = {Vec...}}...}}
// (Vecs on the floor: x, 0, z; pieces' pos and size in 3D; quat = {x, y, z, w} as physics.box reads it; routes from housekit::routes.) Called from ScriptGen::bind.
// writeFolder, readFolder: where house.plan{file} looks (the project's folder, then the game's); empty: file is a path.
void bindLua(ScriptVM& vm, std::function<std::string()> writeFolder = {}, std::function<std::string()> readFolder = {});

} // namespace housekit
} // namespace khy
