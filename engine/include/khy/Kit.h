#pragma once

// Kit tags (task 171, docs/KITS.md; plan research/souls-dungeon-tools.md section 3 "Kit tagger"):
// every piece of an asset pack tagged once, so every generator can ask for "a wall", "a door with
// bars" or "a torch for a wall" instead of knowing file names.
//
//   assets/kits/POLYGON_Dungeon.kit.json   one file a pack (format "khy.kit" v1)
//   ./khy kit guess <pack folder | listing> --pack POLYGON_Dungeon     the first guess, measured
//   ./khy kit report POLYGON_Dungeon --needs dungeon                   roles, hit rate, what it lacks
//
// A piece has a role (floor, wall, door, stair, prop ...), tags (the words of its name, and the
// game words of task 158-6/158-10: interactable, pickup, garbage, openable ...), its size in the
// pack's grid cells, sockets (where it joins the next piece) and, for a weapon, its grip: where
// the hand holds it (hilt), the guard, and what strikes (edge, face or point, as task 196's
// strike surfaces). The first guess comes from the name's words and the model's bounds; a person
// (or a thread) fixes the misses by hand ("by": "hand"), and a new guess keeps those.
//
// Generators read the tags (pick()): the dungeon's floors, walls, gates and props, the city's
// roads, pavements and street things. The packs themselves never enter git: only these files.
// Pure data, no GPU, no window; safe on any thread (library() locks).

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace khy::kit {

// What a piece is, to a generator. "prop" is also what a piece is when no rule knew its name
// (Piece::fallback says so): the hit rate counts those as misses.
enum class Role : uint8_t {
    Floor, Wall, Corner, Door, Window, Stair, Ceiling, Roof, Pillar, Trim,
    Road, Path, Sidewalk, Building,
    Light, Plant, Rock, Water,
    Prop, Furniture, Container, Vehicle, Character, Weapon, Item, Effect, Backdrop,
    Count
};
// The role's name.
const char* roleName(Role role);
// Finds a role from its name; false when unknown.
bool roleFromName(const std::string& name, Role& out);

// The size of a piece's box, in metres.
struct Bounds {
    glm::vec3 min{ 0.0f }, max{ 0.0f }; // model space, metres (after the pack's scale)
    bool known = false;                 // measured (the model was loaded), not guessed
    // The size of the box.
    glm::vec3 size() const { return max - min; }
};

// Where a piece joins its neighbour: a wall's two ends and top, a floor's four edges.
// Model space (metres when the piece is measured, else in cells: Piece::bounds.known says).
struct Socket {
    std::string name; // "start", "end", "top", "north", "doorway" ...
    glm::vec3 pos{ 0.0f };
    glm::vec3 dir{ 0.0f, 0.0f, 1.0f }; // the way out of the piece
};

// Where a hand holds a weapon and what of it strikes, as fractions of its length from the
// handle's end (0) to the far end (1) along its long axis.
struct Grip {
    std::string kind;   // sword, longsword, dagger, axe, hammer, mace, spear, shield, bow, arrow, staff
    int axis = 1;       // the long axis: 0 x, 1 y, 2 z
    int handleEnd = -1; // -1 the low end of that axis, +1 the high end, 0 unknown
    float hiltFrom = 0.02f, hiltTo = 0.18f; // where the hand(s) go
    float guard = 0.2f;                     // the cross guard (-1: none)
    std::string strike = "edge";            // "edge", "face", "point" (task 196's StrikeKind), "none"
    float strikeFrom = 0.25f, strikeTo = 1.0f;
    std::string hand = "power";             // khy::interact::Hand name (158-6)
    std::string hands = "either";           // either, both (a greatsword, a bow)
    bool measured = false;                  // from the model's shape (kit guess --measure), not from its name
};

// One piece of a kit: its name, file, role, tags and size.
struct Piece {
    std::string name;  // file stem, e.g. "SM_Env_Wall_01" (what Placement::asset and the catalog use)
    std::string file;  // path inside the pack ("FBX/SM_Env_Wall_01.fbx"), "" unknown
    Role role = Role::Prop;
    std::vector<std::string> tags; // lower case, sorted, unique
    std::string family;            // its name without the number ("SM_Env_Wall")
    int variant = 0;               // its number (1 for _01), 0 none
    Bounds bounds;
    glm::ivec2 cells{ 1, 1 };      // its footprint on the pack's grid (x, z), from bounds and Kit::module
    bool fitsCell = false;         // measured, and its footprint is whole cells (within 15%)
    std::string pivot;             // where its origin is: "centre", "start" (a wall's left end), "corner", "" unknown
    std::vector<Socket> sockets;
    bool hasGrip = false;
    Grip grip;
    float weight = 1.0f;           // how often a generator picks it among its kind
    std::string by = "guess";      // "guess" or "hand" (a person fixed it: a new guess keeps it)
    std::string rule;              // why the guess said so ("word 'Wall' after 'Env'")
    bool fallback = false;         // no rule knew its name: role prop by default

    // True when the piece has the tag.
    bool has(const std::string& tag) const;
};

// A kit: a pack's pieces and the grid step they fit on.
struct Kit {
    std::string pack;                 // folder name in assets/synty (or unity-store)
    std::vector<std::string> aliases; // other names for it ("POLYGON_City" for POLYGON_City_SourceFiles)
    float module = 0.0f;              // metres a grid cell: the plainest wall's width (0 unknown)
    float height = 0.0f;              // metres a storey: the plainest wall's height (0 unknown)
    float scale = 1.0f;               // the engine's scale for this pack's files (POLYGON_City's buildings are in cm)
    std::string source;               // what the guess read ("listing synty-fbx-list.txt", "folder", "measured")
    std::vector<std::string> notes;   // what a person should know
    std::vector<Piece> pieces;        // by name

    // A piece by name, or null.
    const Piece* find(const std::string& name) const;
    // A piece by name, to change, or null.
    Piece* find(const std::string& name);
};

// ---------------------------------------------------------------- guessing

// The name's words: "SM_Env_Wall_Window_Bars_01" -> SM Env Wall Window Bars 01; CamelCase splits
// ("DoorDouble" -> Door Double, "TorchStick" -> Torch Stick), "Coner" reads as "Corner".
std::vector<std::string> words(const std::string& name);

// A piece's role, tags, family and variant from its name alone (bounds unknown).
Piece guess(const std::string& name);

// Its footprint, pivot and sockets from its bounds and the kit's module (0: in cells of 1).
void measure(Piece& piece, const Bounds& bounds, float module);

// The module and storey height: the plainest measured wall's width and height, rounded to half a metre (pieces overlap a few cm at their joints).
// 0 when no wall is measured.
void guessModule(Kit& kit);

// A whole pack: every name guessed, the bounds given measured (by name, may be empty), the
// module found, and the pieces a person fixed in `previous` kept as they were.
Kit guessKit(const std::string& pack, const std::vector<std::string>& names,
             const std::map<std::string, Bounds>& bounds = {}, const Kit* previous = nullptr);

// A weapon's grip from its name (the kind's usual hilt, guard and strike), and from its shape:
// the points of its mesh (model space). The shape version finds the long axis, the handle's end
// (khy::modelHandleEnd's rule: a cross guard near the handle, a head at the far end) and the
// guard as the widest slice in the handle's half, and puts the hilt between the end and it.
bool guessGrip(const Piece& piece, Grip& out);
Grip gripFromShape(const std::vector<glm::vec3>& points, const Grip& byName); // the shape version, starting from the name's grip

// ---------------------------------------------------------------- files

// format "khy.kit" v1; keys and numbers written the same way every time (diff-friendly).
std::string toJson(const Kit& kit);
[[nodiscard]] bool fromJson(const std::string& text, Kit& out, std::string* error = nullptr); // false with the reason
[[nodiscard]] bool load(const std::filesystem::path& file, Kit& out, std::string* error = nullptr); // fromJson() on a file
[[nodiscard]] bool save(const Kit& kit, const std::filesystem::path& file, std::string* error = nullptr); // toJson() to a file

// ---------------------------------------------------------------- asking

// What a generator wants: a role with all of `all` tags and none of `none`; `fits`: only pieces
// measured to whole cells (a variant of another size would stick out or leave a gap).
struct Want {
    Role role = Role::Prop;
    std::vector<std::string> all, none;
    bool fits = false;
};

// Every piece that matches, plainest first: fewest name words, then the lowest number, then by name.
std::vector<const Piece*> matches(const Kit& kit, const Want& want);
// The plainest match (nullptr none): the same answer every time, for the same kit.
const Piece* pick(const Kit& kit, const Want& want);
// A match by weight from `roll` (0..1): variety from a generator's own seed tree.
const Piece* pickVaried(const Kit& kit, const Want& want, float roll);

// ---------------------------------------------------------------- reports

// How well the kit was sorted: pieces named, measured and set by hand.
struct Report {
    int pieces = 0;
    int named = 0;     // a rule knew its name (not the prop fallback)
    int measured = 0;  // bounds known
    int byHand = 0;
    int grips = 0;
    std::map<std::string, int> perRole;
    // The share of pieces a rule recognised.
    float hitRate() const { return pieces ? static_cast<float>(named) / static_cast<float>(pieces) : 0.0f; }
    std::string text() const; // a few lines for a person
};
// Counts how well a kit was sorted.
Report report(const Kit& kit);

// The guess against a person's answers (name -> role): the share it got right, and the misses
// ("SM_X: guessed prop, is wall"). Pieces not in `truth` don't count.
float accuracy(const Kit& kit, const std::map<std::string, Role>& truth, std::vector<std::string>* misses = nullptr);

// What a scenario needs that the kit lacks: "dungeon" (floor, wall, door, corner, stair, torch,
// chest), "city" (road, crossing, pavement, building, street lamp, tree, bench, bin), "weapons"
// (a sword, a shield, a bow, a hammer). Each line names the want. Unknown scenario: one line saying so.
std::vector<std::string> missing(const Kit& kit, const std::string& scenario);
std::vector<std::string> scenarios(); // the scenario names missing() knows

// ---------------------------------------------------------------- the library

// The process's kits, loaded once from the first folder that has <pack>.kit.json:
// KHY_KITS_DIR, then <runtime>/assets/kits, then assets/kits from the working folder.
// A pack is found by its name or an alias. nullptr when no file has it.
const Kit* find(const std::string& pack);
// Every kit file in the folders (by pack).
std::vector<const Kit*> all();
// Tests and tools: look only in these folders from now on (clears what was loaded).
void setFolders(std::vector<std::filesystem::path> folders);
std::vector<std::filesystem::path> folders(); // the folders looked in now (setFolders', or the defaults)
// Why the last file failed to load ("" none failed).
std::string lastProblem();

} // namespace khy::kit
