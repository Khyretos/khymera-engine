#pragma once

// Rule books for generated places (task 195, docs/RULE_BOOKS.md): a dungeon, a building or a
// level is only good when it can be finished. "Everything that starts must end" (Kees, as in
// BPMN): every place has a start and an end, there is a traced way from one to the other, and
// no choice the player makes (a bomb thrown at the wrong wall, a key used, a one-way drop)
// leaves them stuck. When a generator's result breaks its book, the generator makes another.
//
// Two layers, both pure CPU, no GPU, no window:
//
// 1. The graph every rule reads (Map): places, the ways between them, and the things lying in
//    them. A way can be locked (a key level), need an item (kept, like a hookshot, or used up,
//    like a bomb on a cracked wall), be one-way, or be dug through (diggable worlds). A thing
//    is a key, a pickup (2 bombs) or a refill (a bomb flower that tops you up each visit).
//    analyse() walks every state a player can be in (where they stand, what they opened, what
//    they picked up, how many bombs they carry) and check() runs a Book's rules over that.
//
// 2. Glyph grids (Grid): the map every generator in khy/Gen.h already writes ('#' rock, the
//    rest open). plan() adds a progression to a grid that has a start and an end: staged keys
//    with a locked door at each narrow place on the way, a cracked wall (bomb) with its
//    fallback, optional shortcut walls; mapOf() turns a grid into a Map (one place per open
//    area between gates), so the rules check the real cells, not what the generator meant;
//    route() traces the walk the check found, cell by cell.
//
// Books (books()): "static" (the default: strict, never stuck), "zelda" (a gate may need an
// item from outside the dungeon; you can always walk back out), "diggable" (Deep Rock
// Galactic, Valheim: digging is the fallback, dead ends are fine), "none". A book is a list of
// rule names; addRule() plugs in a new rule, addBook() a new book (task 204's buildings use the
// same engine with their own rules). Learned from the lock-and-key graphs of Dormans 2010
// ("Adventures in level design") and tcoxon/metazelda (key levels), and from reachability
// state search as speedrun and randomizer logic checkers do it; written anew.
//
// Glyphs plan() writes and mapOf() reads (GridGlyphs can rename them):
//   '1'..'9' a door locked with that key level      'K' a key (level in Grid::keys)
//   '='      a cracked wall: a bomb opens it         'b' bombs to pick up
//   'o'      a crawl hole (open, you crouch)         'f' a bomb flower: bombs again every visit
//   '%'      a gate that needs an item from outside  '#' rock; anything else is open floor

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy::rulebook {

// ---------------------------------------------------------------- the graph

// A way between two places: one-way or not, and the key level that opens it.
struct Way {
    int a = 0, b = 0;      // places
    bool oneWay = false;   // only from a to b (a drop, a ledge)
    int lock = 0;          // > 0: needs the key of this level (keys are kept: one opens every door of its level)
    std::string needs;     // an item: "bomb", "hookshot", "dig"; "" none
    bool usesUp = false;   // the item is used up opening it (a bomb); it then stays open
    bool looksDifferent = true; // a player can tell it apart (a cracked wall, a keyhole): rule "gates-look-different"
    std::string kind;      // for people: "door", "cracked-wall", "crawl", "outside", "dig"
    int cell = -1;         // the grid cell it stands on (Grid layer), -1 none
};

// What a thing placed in a map is: a key, a pickup, a refill and so on.
enum class ThingKind : uint8_t { Key, Pickup, Refill };

// A thing in the map: its kind, place, key level and item.
struct Thing {
    ThingKind kind = ThingKind::Key;
    int place = 0;
    int level = 0;     // Key: its level
    std::string item;  // Pickup, Refill: "bomb"
    int count = 1;     // Pickup: how many
    int cell = -1;     // the grid cell (Grid layer)
};

// A map to check: its places, the ways between, the things, and where the player starts.
struct Map {
    int places = 0;
    std::vector<Way> ways;
    std::vector<Thing> things;
    int start = -1; // where the player comes in
    int end = -1;   // where the place is finished (the boss, the exit, the roof)
    int exit = -1;  // the way back out (-1: the start)
    std::vector<std::string> names; // optional, a name a place: messages use them
    std::vector<int> group;         // optional, per place: which group it belongs to (a flat, task 204), -1 none; rules read it
    // A place's name.
    std::string placeName(int place) const;
};

// ---------------------------------------------------------------- books and rules

// A rule book: a name, a title and the rules to run, with what a player may bring in.
struct Book {
    std::string name, title, tip;
    std::vector<std::string> rules;     // run in this order
    std::vector<std::string> outside;   // items a player may bring in from outside (zelda)
    bool dig = false;                   // the player can dig from any place to any other
    int carry = 9;                      // most of one used-up item a player carries
    int refill = 3;                     // what a refill tops up to
    // What plan() puts in a grid by default (a generator's parameters override them).
    int keys = 3;          // staged keys: each stage ends at the next locked door
    int cracked = 1;       // cracked walls on the way to the end (each needs a bomb)
    int shortcuts = 1;     // cracked walls that are only a shortcut (a place to waste a bomb)
    std::string fallback = "refill"; // for a cracked wall on the way: refill | spares | crawl
};

// Every state a player can be in, for one loadout (what they bring in), and what follows.
struct Analysis {
    // One state: where the player is, what they opened, picked up and carry.
    struct State {
        int place = 0;
        uint64_t opened = 0; // used-up ways opened (bit = index among them)
        uint64_t picked = 0; // things picked up (bit = thing index)
        uint8_t count = 0;   // used-up items carried (one kind of used-up item a map; see usedUpItem)
    };
    // What a step of a walk was: walking through a way, or opening one.
    enum class StepKind : uint8_t { Walk, Open };
    // One step of a walk through the map: what it was, which way, where the player ends up and what was picked up.
    struct Step {
        StepKind kind = StepKind::Walk;
        int way = -1;   // the way walked through or opened
        int place = 0;  // where the player stands after it
        uint64_t picked = 0; // things picked up on arriving
    };
    std::vector<std::string> loadout; // the items brought in
    std::vector<State> states;        // every reachable state; [0] the start
    std::vector<uint8_t> canFinish;   // a state from which the end can still be reached
    std::vector<uint8_t> canLeave;    // ... from which the exit can still be reached
    std::vector<Step> solution;       // the shortest way to finish (empty: none)
    std::vector<int> parent;          // per state: the state it was reached from (-1 for the first): the way back to the start
    std::vector<Step> via;            // per state: the step that reached it
    bool complete = true;             // false: more states than maxStates (nothing proved)
    std::string usedUpItem;           // "bomb" (or "" when no way uses anything up)
};

// Walks every way a player could go and reports what is reachable.
Analysis analyse(const Map& map, const Book& book, const std::vector<std::string>& loadout, size_t maxStates = 2000000);

// A way to get stuck (task 212): the fewest moves after which the end can no longer be reached, told in plain words with what to change.
struct SoftLock {
    int state = -1;                    // the stuck state (an index into the analysis it came from)
    std::vector<Analysis::Step> steps; // from the start to it, one step each
    std::string trace;                 // the steps, numbered, in plain words
    std::string cause;                 // why the end is out of reach from there
    std::vector<std::string> fixes;    // what to change, in plain words, most useful first
    std::vector<int> region;           // the places you can still reach from the stuck state
    // What to add so the end is in reach again, as data (a tool can act on it): "items" (a refill of the used-up item) or "key" (of `level`).
    struct Remedy {
        std::string kind;
        int level = 0;
    };
    std::vector<Remedy> remedies;      // most useful first
    std::string text() const;          // trace, cause and fixes as one message
};

// The fewest-move ways to get stuck, shortest first, at most `most`, each a different last move (one bomb on the wrong wall, one
// drop taken): traced from the analysis's states, which are found shortest first. Empty when nothing can get stuck, or when the
// analysis stopped at its limit (nothing is proved then).
std::vector<SoftLock> softLocks(const Map& map, const Book& book, const Analysis& analysis, size_t most = 3);

// One result of a rule: its name, whether it holds and why not.
struct Finding {
    std::string rule;
    bool ok = true;
    std::string why; // what is wrong, for a person ("from area 3 after a bomb on the cracked wall ...")
};

// The report of a check: each rule's finding and how many states were walked.
struct Report {
    bool ok = true;
    std::string book;
    std::vector<Finding> findings;
    size_t states = 0;             // states walked, every loadout
    Analysis full;                 // with every outside item (and digging): the solution's
    std::string text() const;      // one line a rule
    std::string firstFailure() const; // "rule: why" of the first rule that failed, "" when all passed
};

// A rule: a name, a tip and the code that checks the map.
struct Rule {
    std::string name, tip;
    // Writes ok/why. `withOutside` is `full`; `alone` the analysis without outside items
    // (the same as full for a book without them).
    std::function<void(const Map&, const Book&, const Analysis& withOutside, const Analysis& alone, Finding&)> check;
};

void addRule(Rule rule); // the same name replaces it
const Rule* findRule(const std::string& name); // null when no rule has that name
std::vector<std::string> ruleNames();          // every rule's name, sorted

void addBook(Book book); // the same name replaces it
const Book* findBook(const std::string& name); // null when no book has that name
std::vector<const Book*> books();              // every book, by name

// Runs the book's rules over the map (unknown rule names are a failed finding).
Report check(const Map& map, const Book& book);

// ---------------------------------------------------------------- glyph grids

// Which characters mean what when a grid is drawn as text.
struct GridGlyphs {
    char rock = '#', key = 'K', bomb = 'b', flower = 'f', cracked = '=', crawl = 'o', outside = '%';
    // Doors are '1'..'9' (their key level).
};

// A key's cell and its level.
struct GridKey {
    glm::ivec2 cell{ 0 };
    int level = 1;
};

// A grid drawn as text, with the start, the end and the keys.
struct Grid {
    std::vector<std::string> rows; // rows[y][x]
    glm::ivec2 start{ -1 }, end{ -1 };
    std::vector<GridKey> keys;     // the 'K' cells and their levels
    std::vector<std::string> outsideItems{ "hookshot" }; // what '%' gates need, by order of appearance
    GridGlyphs glyphs;
    int bombsAPickup = 2;

    // How many columns.
    int width() const { return rows.empty() ? 0 : static_cast<int>(rows[0].size()); }
    // How many rows.
    int height() const { return static_cast<int>(rows.size()); }
    char at(glm::ivec2 c) const; // rock off the grid
    void set(glm::ivec2 c, char g); // ignored off the grid
    bool isGate(char g) const;   // a door, a cracked wall or an outside gate
    bool walkable(char g) const; // open floor (not rock, not a gate)
};

// What to plan: seed, how many keys, cracked walls and shortcuts.
struct PlanOptions {
    uint64_t seed = 1;
    int keys = -1, cracked = -1, shortcuts = -1; // -1: the book's
    std::string fallback;                        // "": the book's
    int minShortcutWalk = 10;                    // a shortcut wall saves at least this many cells of walking
    // Cells plan() may put a key, bombs or a flower on (plain floor); others are left alone.
    std::string freeGlyphs = ".,";
};

// What a plan made: success or why not, and counts of what it placed.
struct PlanResult {
    bool ok = false;
    std::string why;            // why not (the start is in rock, no way to the end, a rule failed)
    int keys = 0, cracked = 0, shortcuts = 0, pickups = 0, flowers = 0, crawls = 0, outside = 0;
    std::vector<std::string> notes;
    Map map;
    Report report;
    std::vector<glm::ivec2> route; // the traced walk: start, keys, doors, bombs, walls, end
};

// Adds a progression to the grid (keys, doors, cracked walls with their fallback) and checks it.
// The grid must have a start and an end on open cells joined by open cells. Same grid, book
// and options: the same result.
PlanResult plan(Grid& grid, const Book& book, const PlanOptions& options = {});

// A change to a grid that gets rid of a soft lock (task 212b): put one thing on a plain floor cell.
struct GridFix {
    std::string title; // what the button says: "Put a bomb flower at (4, 7)"
    glm::ivec2 cell{ 0 };
    char glyph = 'f';  // the grid's flower glyph or key glyph
    int level = 0;     // a key's level
    std::string why;   // the soft lock it cures, one line
};

// The fixes for the soft locks of a grid, each tried on a copy and kept only when the copy passes every rule of the book (so
// applying one is safe). Empty when the grid has no soft lock or no data-level fix cures it (then softLocks() still says what to change).
std::vector<GridFix> gridFixes(const Grid& grid, const Book& book, size_t most = 3);
// Applies a fix: puts its glyph on its cell (and a key's level on the grid's key list).
void applyGridFix(Grid& grid, const GridFix& fix);

// A soft lock the editor lists in Problems (task 212b): what is wrong, in plain words, and the safe fix its button applies.
struct SoftLockProblem {
    int id = 0;
    std::string source;              // who asked: the script or the name the Lua call gave
    std::string cause, trace;        // as in SoftLock
    std::vector<std::string> fixes;  // the plain-words fixes, most useful first
    std::vector<GridFix> safe;       // the ones that can be applied by a click (may be empty)
    Grid grid;                       // the grid as it was checked
    std::string book;
    bool fixed = false;              // a fix was applied: `grid` is the fixed grid
};

// Records the soft locks of a grid under `source` (replacing what that source listed before; a grid with none clears it).
// Called by the Lua checks; the editor's Problems list reads them.
void reportSoftLocks(const std::string& source, const Grid& grid, const Book& book);
// The listed soft locks, oldest first.
std::vector<SoftLockProblem> softLockProblems();
// Applies the first safe fix of problem `id` to its grid, re-checks and marks it fixed (it stays listed, saying so, until its
// source reports again). False when the id is unknown or no safe fix exists. `title` gets what was done.
[[nodiscard]] bool applySoftLockFix(int id, std::string* title = nullptr);
// Forgets every listed soft lock.
void clearSoftLockProblems();

// The grid as a Map: one place a connected open area between gates; the gates as ways. With
// `cellPlace`, which place each cell is in (-1 rock or gate), rows first.
Map mapOf(const Grid& grid, const Book& book, std::vector<int>* cellPlace = nullptr);

// Checks a grid as it is (plan() included this); fills report and route.
PlanResult checkGrid(const Grid& grid, const Book& book);

// The analysis's solution as cells: every cell walked from the start to the end, through the
// keys, the bombs and the gates in the order the check found.
std::vector<glm::ivec2> route(const Grid& grid, const Map& map, const Analysis& analysis);

} // namespace khy::rulebook
