#pragma once

// The town's rule sets (task 156e, docs/LIVING_TOWN.md "Rules per kind"): one per kind of generation,
// all on the same base algorithms (the kit grid of TownKit.h, the grammar of TownGrammar.h, the floor
// plans of FloorPlan.h), each with its own numbers. Kees 2026-11-15: "city has its rules, apartments,
// buildings, houses, interior they all have their own set of rules even though they use the same base
// algorithm". The defaults are written out in demos/crowd_demo/rules/town_rules.json (a test keeps the
// two the same); KHY_TOWN_RULES=<file> loads another set. What every result must then pass is
// TownValidate.h's.

#include "FloorPlan.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace khy_crowd {

// The city: which blocks are what and what goes between them.
struct CityRules {
    float densityRadius = 0.64f; // the built-up middle's radius, in blocks per side (heights fall off to the edge)
    bool courtyardTree = true;   // a tree in each shops block's courtyard
    int lampBudget = 1000;       // street, shop and flat lights at most (the engine's many lights: 1024)
    // Task 156i: shops blocks split into districts, each its own pack and rules (TownLayout.cpp): the
    // shopping streets round the plaza (TownRules::shopping, POLYGON Shopping Plaza's shop fronts), the
    // office district by the towers (TownRules::offices, POLYGON Office, offices over a lobby), the
    // centre's shops with flats over them (TownRules::shops) and the suburb (POLYGON Town's things).
    bool districts = true;
};

// A shops block's buildings (a shop with flats over it on each lot).
struct ShopRules {
    float cornerThreeChance = 0.45f; // a corner 3 cells (7.5 m) along a side, else 2
    float baseStoreys = 2.0f;        // at the town's edge
    float densityStoreys = 3.0f;     // more in the middle (density 1)
    float storeyJitter = 0.9f;       // a storey either way a lot
    int cornerExtra = 1;             // corners this many taller
    int minStoreys = 2, maxStoreys = 6;
    int setbackFrom = 5;             // storeys and up step the top floor back from the street
    int setbackMinDepth = 3;         // where the lot is this deep (2 cells stay: a flat's room)
    // Task 156j: a mixed tower: on buildings of `flatsOnTopFrom` storeys and up, the top `flatsOnTop`
    // storeys are flats over the offices (the office row had no households: 942 against 1262).
    int flatsOnTop = 0;
    int flatsOnTopFrom = 5;
};

// The flats over the shops.
struct ApartmentRules {
    int coreMinFrontage = 2; // a stair core of their own on lots this many cells along the street (156c: 3)
    int coreMinStoreys = 2;
    float coreAtEndChance = 0.5f; // the core at the frontage's far end, else its near end
    // Task 156i: corner lots get a core too (156c: none, so their flats had no way up), and a lift beside
    // the landing from this many storeys (and in every office building).
    bool coreOnCorners = true;
    bool elevators = true;
    int elevatorFromStoreys = 4;
    // Task 156m: the flats' types by their size (FloorPlan.h FlatType: one room, studio, student, one bedroom with a
    // hallway...), the first that fits a flat's cells; "flat_types" in the rules file.
    std::vector<FlatType> types = defaultFlatTypes();
};

// The suburb's houses.
struct HouseRules {
    float wideChance = 0.6f;          // 3 cells (7.5 m) along the front, else 2
    float twoStoreysNarrow = 0.75f;   // a narrow house's chance of an upper floor
    float twoStoreysWide = 0.45f;
    bool stairBehindDoor = true;      // the stair right behind the front door, open to the hall
};

// One piece of furniture a room kind gets: its model, its footprint (width along the wall, depth into
// the room, metres, measured with khy_model_info), whether it stands higher than a window's sill (then
// only against a blank wall), the room it needs clear in front, and how far it may shrink to fit.
struct FurnitureRule {
    std::string model;
    glm::vec2 size{ 0.5f };
    bool tall = false;
    float front = 0.0f;
    float minScale = 1.0f;
};
// Task 156d: the small things that make a room lived in, placed after the furniture by Wave Function
// Collapse (khy/Wfc.h) on a 0.5 m grid over the room's free floor (RoomClutter.h): where each may stand
// (along a wall, in a corner, anywhere free), how likely against an empty cell, and how many at most.
// No two touch (a free cell between), none in a doorway's or a piece's room in front.
enum class ClutterSpot : uint8_t { Wall, Corner, Floor };
struct ClutterRule {
    std::string model;
    glm::vec2 size{ 0.4f };  // footprint, metres (at most a cell of the grid: 0.5)
    ClutterSpot spot = ClutterSpot::Wall;
    float weight = 1.0f;     // against an empty cell's RoomRule::emptyWeight
    int max = 1;             // in one room
};
// Things standing on a piece of furniture's top (a lamp on the bedside table, a microwave on the
// counter): up to `count` of `items` (in turn, from a different one each room), spread along its width.
struct TopRule {
    std::string on;                 // the furniture's model, as in its FurnitureRule
    std::vector<std::string> items;
    int count = 1;
};
struct RoomRule {
    RoomKind kind = RoomKind::Living;
    std::vector<FurnitureRule> items;       // the important first (it sets the room)
    std::vector<FurnitureRule> smallItems;  // instead, in a room of one cell (empty: the same)
    bool rug = false;                       // a rug in front of the first piece
    // Task 156d: a piece in front of the first one, on the rug (a coffee table before the couch).
    FurnitureRule centre;                   // model "" for none
    std::vector<ClutterRule> clutter;
    float emptyWeight = 10.0f;              // an empty cell's weight against the clutter's (more: sparser)
    std::vector<TopRule> tops;
    std::vector<std::string> art;           // pictures for a blank wall (an inside one, nothing in front)
    int artCount = 0;                       // at most this many in the room
    // Task 156m (Kees 2026-12-06: "you start with the essentials... the bed, and then the living room stuff, and then
    // bathroom stuff... then the accessories"): the rooms' big pieces go in by this order, lowest first, each piece kept
    // only when every room and every piece already in can still be walked to; the small things and pictures after all.
    int order = 5;
};
// Task 156g: a model whose own size or facing differs from the real thing it stands for (measured on
// soucouyant: the demo's "furniture size:" lines). Placed `turn` degrees more about its up axis (its
// front not +z: 90 or -90) and `scale` times its own size, so it fills its rule's footprint at a real
// size (Synty's laundry bin is a metre wide, its rug_02 almost six).
struct ModelFit {
    std::string model;
    float turn = 0.0f;  // degrees, added to its yaw
    float scale = 1.0f; // times the model's own size, all axes
    // Task 156j: a flat thing (a rug, a mat) stretched along each side to its rule's footprint exactly,
    // whatever its file's proportions (a rug of another shape left the spot too short or too narrow).
    bool stretch = false;
};
struct InteriorRules {
    float wallGap = 0.03f;       // between a piece's back and its wall
    float pieceGap = 0.03f;      // between two pieces
    float doorAlong = 0.75f;     // a doorway's clear zone: half its width along the wall
    float doorDepth = 1.0f;      // and how far into each room
    float shrinkStep = 0.05f;    // a piece that fits nowhere tries again this much smaller
    // Task 156m, the scenario's walking rule (Kees 2026-12-06: "in every scenario has their own fixed rules that should
    // never be overridden ... for basic house building or town building, everything needs to be reachable from the
    // entrance"): EverySpot (the livable town: every room and the side every piece is used from), Rooms (every room;
    // a piece may stand in another's way), None (no walk check: a world where a barricade or rubble blocks on purpose).
    enum class Reach : uint8_t { EverySpot, Rooms, None };
    Reach reach = Reach::EverySpot;
    std::vector<RoomRule> rooms;
    // The pack the rooms' and gardens' models are looked for in first (TownPiece::preferPack): names like
    // SM_Prop_Rug_01 are in six packs, and the first found was POLYGON Dungeon's (task 156g).
    std::string pack = "POLYGON_Town";
    std::vector<ModelFit> models; // by model name (TownPiece::model); every room kind's and the gardens'
    const RoomRule* ruleFor(RoomKind kind) const;
    const ModelFit* fitFor(const std::string& model) const; // null: the model as it is
    // Task 156j: the furniture's footprints from its models' own sizes. `ownSize` gives a model's size
    // (width x, height y, depth z, metres, as in its file) when it is installed; each room rule's piece
    // whose model, turned and scaled by its ModelFit, is more than `tolerance` off its rule's footprint
    // takes the model's, so the floor plans make room for the real thing (Synty's Desk_02 is a corner
    // desk, 1.96 x 1.96 m, not a 1.40 x 0.70 one). Returns how many rules changed; `notes` says which.
    int fitMeasured(const std::function<bool(const std::string& model, glm::vec3& size)>& ownSize, float tolerance = 0.12f,
                    std::vector<std::string>* notes = nullptr);
};

// Task 156d: a house's back garden, scattered like a room's clutter (on a 1 m grid between the house
// and the back fence; RoomClutter.h): a few of these, never on the path, apart from each other.
struct GardenRules {
    std::vector<ClutterRule> items;
    float emptyWeight = 10.0f;
    int maxItems = 4;
};

struct TownRules {
    CityRules city;
    ShopRules shops;
    ShopRules shopping; // task 156i: the shopping district's
    ShopRules offices;  // and the office district's
    ApartmentRules flats;
    HouseRules houses;
    InteriorRules interiors;
    GardenRules gardens;
};

// The built-in rules (the same as rules/town_rules.json).
const TownRules& defaultTownRules();
// The rules as JSON, and back (a missing key keeps the default; an unknown one is an error).
std::string townRulesJson(const TownRules& rules);
bool townRulesFromJson(const std::string& text, TownRules& out, std::string* error = nullptr);
bool loadTownRules(const std::string& path, TownRules& out, std::string* error = nullptr);

} // namespace khy_crowd
