#pragma once

// The crowd demo's town (demos/crowd_demo/README.md): a grid of city blocks
// in POLYGON City pieces, the pavements people walk, the crossings they wait
// at and the places they stop. Pure data, no GPU: CrowdDemoModule places the
// pieces with ModelModule and hands the map and spots to khy::CrowdTown.
//
// Every block is 6 x 6 tiles of 5 m (the pack's road and pavement tiles):
// a ring of pavement round 4 x 4 tiles of shops, an office tower, the city
// hall, a park, the plaza or a suburb's houses. Roads between blocks are two
// tiles wide.
//
// The shops blocks are built from the modular kit (TownKit.h): lots of their
// own widths, depths and heights (TownGrammar.h, task 156b), each a shop with
// flats over it, round a courtyard. Every shop and flat is a room with a
// floor, a ceiling and windows, and its furniture and people stand inside it
// (docs/LIVING_TOWN.md "Buildings"). The suburb's blocks hold four detached
// houses each, with pitched roofs, gardens, fences and hedges.

#include "khy/BigCrowd.h"
#include "khy/LifeSim.h"

#include "TownKit.h"
#include "TownRules.h"
#include "TownRegional.h"

#include "khy/Blueprint.h"

#include <functional>
#include <memory>

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy_crowd {

struct TownPiece {
    std::string model;     // the pack's name, e.g. "SM_Env_Road_01"
    glm::vec3 pos{ 0.0f }; // where its footprint's middle goes, bottom at pos.y
    float yaw = 0.0f;      // degrees
    float scale = 1.0f;    // times the pack's own (cm-sized source files: 100)
    bool stretch = false;  // a tile: scaled to fill exactly tile x tile metres
    int stackOn = -1;      // >= 0: on top of that piece (pos.y is ignored; floors of a building)
    glm::vec3 nudge{ 0.0f }; // moved this much after placing (a stacked floor off its base's middle)
    bool keepPivot = false; // placed by its own pivot, not its bounds (parts made to sit on another: the walk light on its pole)
    float fitHeight = 0.0f; // > 0: scaled evenly to this height in metres (a piece from another pack, whatever its units)
    // When `model` isn't installed: this one instead, `fallbackScale` times, `fallbackLift` metres higher.
    std::string fallback;
    float fallbackScale = 1.0f;
    float fallbackLift = 0.0f;
    // In a room (TownLayout::rooms): its furniture. Hidden with the walls in the walls-off view when the
    // room is over the ground floor (the flats'), so the view from above sees the shops.
    int room = -1;
    // A floor plan's furniture (task 156e): the footprint its rule gives it at scale 1 (width along its
    // wall, depth into the room), so the demo can say when a model's own size differs.
    glm::vec2 planSize{ 0.0f };
    // Inside a floor plan's room (furniture, its small things, what stands on it, pictures): left out
    // past the demo's interior distance (KHY_TOWN_INTERIOR_FAR).
    bool interior = false;
    // Task 156g: the pack its model is looked for in first (a room's or garden's things: POLYGON_Town),
    // and what its rule's ModelFit did (TownRules.h): turned this many degrees more, scaled this much.
    std::string preferPack;
    float fitTurn = 0.0f;
    float fitScale = 1.0f;
    // Task 156j: > 0: stretched along its width and depth to this footprint (a rug, ModelFit::stretch).
    glm::vec2 stretchTo{ 0.0f };
};

// What the checks of TownValidate.h found while the town was made (task 156e): the buildings checked,
// their shell and plan problems (zero: a test keeps it so over many seeds), the plans drawn again and
// the furniture left out because it failed a check, and the first few, said for a person.
struct TownCheck {
    int buildings = 0;
    int shellProblems = 0;
    int planProblems = 0;
    int plansRetried = 0;
    int furnitureDropped = 0;
    // Task 156d: the dressing placed (small things, on tops, pictures, garden things) and the rooms
    // the WFC solver gave up on (none expected).
    int clutterPlaced = 0, topsPlaced = 0, artHung = 0, gardenItems = 0, clutterFailed = 0;
    // Task 156i (validateCirculation): problems getting round a building (zero: a test keeps it so), and
    // what the buildings have: those of two storeys or more, stairs, lifts, halls and landings, corridors.
    int circulationProblems = 0;
    // Task 156m (validateWalk, khy/WalkReach.h): pieces left out because a room or a piece already in could no longer be
    // walked to with them; rooms and pieces that can't be walked to on the storeys as built (zero: a test keeps it so),
    // of them those the empty storey already had (the plan's, not the furniture's); the storeys checked.
    int walkDropped = 0, walkProblems = 0, walkShellProblems = 0, walkStoreys = 0;
    int bedrooms = 0, bedroomsWithoutBed = 0; // the furnished bedrooms, those no bed could go in (none wanted)
    int tightStairFronts = 0; // task 204: stairs of shop/office blocks that open onto a one-cell core (counted, not a failure)
    int multiStorey = 0, stairs = 0, lifts = 0, halls = 0, corridors = 0;
    // The shops blocks of each district (FacadeKit: the centre, the shopping streets, the offices).
    std::array<int, 3> districtBlocks{ { 0, 0, 0 } };
    // Task 206 (TownRegional.h): the regional pack's suburb blocks, their problems (zero: a test keeps it so), the houses laid in
    // rows and the bike paths drawn beside the roads.
    int regionalBlocks = 0, regionalProblems = 0, rowHouses = 0, bikePaths = 0;
    std::vector<std::string> notes;
};

// A bike path beside a road (task 206): its centre line, world metres, and its width.
struct TownBikePath {
    glm::vec3 from{ 0.0f }, to{ 0.0f };
    float width = 2.0f;
};

// A crossing's walk light: a lens lit red or green as its crossing's light (khy::CrowdTown::lightGreen).
struct TownSignal {
    glm::vec3 pos{ 0.0f }; // the lens's middle, on the light box's face
    float yaw = 0.0f;      // degrees, as TownPiece: the lens faces its local +z
    int group = 0;         // the crossings it shows
};

// A building or an open space people go to (khy::LifeSim, TownLife.h): what it is and where its
// door is on the pavement. Its name, hours and jobs are TownLife's.
struct TownPlace {
    khy::LifePlaceKind kind = khy::LifePlaceKind::Home;
    glm::vec3 door{ 0.0f };   // on the pavement's walking line in front of it
    int homes = 0;            // Home: households in the flats over it
    int post = -1;            // a spot its outdoor worker stands at (the busker's pitch, behind the stand)
    std::vector<int> seats;   // spots people there take (benches, tables, the audience, the queue)
    bool interior = false;    // furnished (Interiors.h): its people are seen inside, at `seats` and `post`
    int block = 0;            // which block (for names: "Flats 7B")
    int room = -1;            // its room (TownLayout::rooms): a shop's ground floor
    int desks = 0;            // Office (task 156i, the office district): the desks on its floors, its workers
};

// A light the town switches on at night (CrowdDemoModule::updateLamps): a street lamp's, a shop's
// or a flat's. Street lamps hang from their pole's arm: `piece` is the pole and `pos` the bulb in the
// pole's own frame (its file's), so it follows however the pole is placed. Rooms' hang under the ceiling.
struct TownLamp {
    enum class Kind : uint8_t { Street, Shop, Flat };
    Kind kind = Kind::Street;
    glm::vec3 pos{ 0.0f };   // world (rooms) or the pole's frame (street)
    int piece = -1;          // Street: the pole (TownLayout::pieces)
    int room = -1;           // Shop, Flat: the room it lights
    int place = -1;          // Shop: whose opening hours it keeps (TownLayout::places)
    float on = 0.0f, off = 0.0f; // Flat: hours the household has it on (off < on: past midnight)
};

// One building's inside walls as the editor sees them (task 158-9b, TownBlueprint.h): its plans as a blueprint document,
// as the generator made it (the hand edits are not in it), and the frame its cells are in. Every building has its own
// cells starting at (0, 0), so its edits are kept apart (city-<seed>-b<unit>.json).
struct TownBuilding {
    int unit = 0;          // the building's first kit unit: its number, the same for the same seed
    glm::vec3 origin{ 0.0f }; // the plan's frame: cell (0, 0)'s corner in the town
    float yaw = 0.0f;         // degrees about that corner
    khy::blueprint::Document doc;
    int handEdits = 0; // wall places the hand edits changed in this building (0: none, or none that fit)
};

// Task 156m: one storey of a building's plan and the furniture that stayed, as the walk check saw them, kept for the
// editor's walk grid (khy::BlueprintHost::blueprintWalk). The plan is in the building's kit frame (TownKit.h kitToWorld).
struct TownStoreyWalk {
    int unit = 0;      // the building (TownBuilding::unit)
    int storey = 0;
    glm::vec3 origin{ 0.0f };
    float yaw = 0.0f;
    float floorY = 0.0f; // the storey's floor above the plan's origin, m
    StoreyPlan plan;
    std::vector<PlanFurniture> items;
};

struct TownLayout {
    std::vector<TownBuilding> buildings; // the buildings with plans, in the order they were made
    std::vector<TownStoreyWalk> walks;   // every storey of every plan, for the editor's walk grid
    std::vector<TownPiece> pieces;
    khy::CrowdWalkMap map;
    std::vector<khy::CrowdSpot> spots;
    std::vector<TownSignal> signals;
    std::vector<TownPlace> places;
    // The modular buildings (TownKit.h): their pieces and rooms, and the lights at night.
    std::vector<KitPiece> kit;
    std::vector<KitRoom> rooms;
    std::vector<TownLamp> lamps;
    std::vector<TownBikePath> bikePaths; // task 206: beside the roads, when a regional pack asks for them
    float extent = 0.0f;   // the town's side, metres (centred on 0)
    float pavementY = 0.0f;
    // A few points along the streets for the street-level camera (pavement height + 1.7 m).
    std::vector<glm::vec3> streetPath;
    // The same through the suburb (task 156b, KHY_CROWD_VIEW=suburb): the road between it and the town,
    // then back along the town's south edge. Empty without a suburb.
    std::vector<glm::vec3> suburbPath;
    // The middle suburb block (KHY_CROWD_VIEW=block): its centre on the ground and its side in metres, for a camera that frames
    // one block whole (rows of houses, yards, bike paths). `suburbBlockSide` is 0 without a suburb.
    glm::vec3 suburbBlock{ 0.0f };
    float suburbBlockSide = 0.0f;
    glm::vec3 plaza{ 0.0f }; // the plaza's middle
    TownCheck check;
};

struct TownOptions {
    int blocks = 5;          // blocks per side
    float tile = 5.0f;       // the pack's tile size
    uint64_t seed = 11;      // which shop where, how many floors
    bool furnishFlats = true; // the flats' living rooms (seen through their windows); KHY_TOWN_FLATS=0 leaves them bare
    // Task 156b (TownGrammar.h): every shops block cut into lots of their own widths, depths and
    // heights (KHY_TOWN_VARIED=0: task 133's ring of twelve alike), and a suburb of detached houses
    // with gardens along the south edge (KHY_TOWN_SUBURB=0: shops there, as before).
    bool varied = true;
    bool suburb = true;
    // Task 156c (FloorPlan.h): the houses and flats split into rooms with inside walls, doorways, a
    // stair and each room's furniture; flats over the wider shops reached by their own stair core
    // (KHY_TOWN_PLANS=0: one furnished room a storey, as before).
    bool plans = true;
    // Task 206 (TownRegional.h): a regional style pack, "none" or "dutch" (KHY_TOWN_REGION): the suburb as rows of joined houses with
    // front and back gardens, and a bike path beside every road.
    std::string region = "none";
    // Task 156e (TownRules.h): each kind of generation's own rules (KHY_TOWN_RULES=<file> loads them).
    TownRules rules = defaultTownRules();
    // Task 156d (RoomClutter.h): each room's small things by WFC, what stands on the furniture, the
    // pictures, and the back gardens' things (KHY_TOWN_DRESS=0: the furniture only, as 156e).
    bool dress = true;
    // Task 158-9b (TownBlueprint.h): hand edits to a building's inside walls (khy/Blueprint.h), laid over its floor
    // plans as they are made, so a wall taken out stays out when the town is made again from the same seed. Asked
    // once for each building's unit number; null: none for that building. Empty function: none at all.
    std::function<std::shared_ptr<const khy::blueprint::Edits>(int unit)> editsFor;
};

// Walls off (row 11): a piece of the town's goes with the walls when it is furniture of a room over the
// ground floor (the flats') or a shop's ceiling light, so the view from above sees into the shops; a
// kit piece by kitHidesWithWallsOff (TownKit.h).
bool hidesWithWallsOff(const TownLayout& town, const TownPiece& piece);

TownLayout buildTown(const TownOptions& options);

} // namespace khy_crowd
