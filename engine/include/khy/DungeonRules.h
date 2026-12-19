#pragma once

// The dungeon rule book, round 2 (task 210, docs/DUNGEON_RULES.md): a generated dungeon is made in
// layers and kept only when every layer passes. "We need to focus on the rule book and how we can
// apply rules and define rules to make better dungeons" (Kees, 2026-11-15).
//
//   ./khy gen dungeon --seed 42 --tier hard                 a hard dungeon, its sections and its check
//   ./khy gen dungeon --seed 42 --tier easy --players 4     scaled for four friends
//   ./khy gen dungeon --seed 42 --tier hard --style fortress  floors above and below
//
// The layers, each a stage of the "dungeon" generator (khy/Gen.h):
//
// 1. rooms and graph: the tier sets how many rooms (easy 3-5, medium about 8, hard about 12, epic
//    up to 20), scaled by the player count (more friends, more rooms: 5 rooms for 4 players is dull).
// 2. mission: the paths that part and meet again (a loop over the room tree whose two arms each
//    hold one half of the seal on the boss door: divide and conquer, or all go one way), and the
//    floors of a fortress (each room a storey above or below the one it opens from).
// 3. corridors and the 195 rule book: keys and locked doors at the narrow places on the way, a
//    cracked wall with its fallback; the grid checked by the full state search.
// 4. puzzles: the sections in order along the way (key, slay, torches, button, lure, boss) as room
//    clear conditions: bars ('!') on the room's ways on that close until the room is cleared; the
//    seal ('&') on the boss room; a guard behind a window door ('w') lured out by a noise; no bare
//    dead ends (each gets a reward, or a hidden wall '$' with a treasure behind it); doors by rule
//    (push or pull, rusty ones that can be bashed open, loud).
// 5. dress and spawns: kit pieces, then enemies and props by the rules (the slay rooms get their
//    quota, scaled by players; the guard; the boss).
// 6. check: the finished grid as a khy::dep graph (task 211): one area per open region between
//    gates, every gate a lock with what opens it, every condition a slay/puzzle/button node. The
//    dungeon is kept only when dep::check() passes (a start, an end, no lock whose key is behind
//    it, no co-op step needed to finish: dep's solo check) and this book's own rules pass
//    (no-bare-dead-end, sections-in-order, tier-size). Else the generator makes another.
//
// Every rule is data: a Tier is a row (tiers()), a section and a room clear condition are names
// (sections(), conditions()), and every number is a generator parameter, so the editor's World
// Blueprint view (task 174) shows them all. Ideas from Dormans 2010 ("Adventures in Level Design:
// Generating Missions and Spaces for Action Adventure Games": the mission apart from the space,
// lock and key), Dormans and Bakkes 2011 ("Generating Missions and Spaces for Adaptable Play
// Experiences": rules that fit the player), Mark Brown's Boss Keys series (2016-2019: dungeons
// as lock-and-key graphs, the "Zelda dungeon" shapes) and Ron Gilbert's puzzle dependency charts
// (Grumpy Gamer 2014); written anew. Pure CPU, no GPU, no window.

#include "khy/DepGraph.h"
#include "khy/Gen.h"

#include <string>
#include <vector>

namespace khy::gen::rules {

// ---------------------------------------------------------------- the data

// One difficulty tier. Every field is a generator parameter's default (a parameter set to
// something else wins), so a tier is only a starting point: tune it afterwards.
struct Tier {
    std::string name;          // "easy", "medium", "hard", "epic"; "custom" uses the plain parameters
    int roomsMin = 3, roomsMax = 5; // for one player (scaled by players, see roomsFor)
    float minutes = 8.0f;      // the play time it aims at (the dep critical path's estimate)
    std::vector<std::string> sections; // in order along the way; "boss" or "treasure" ends it
    int forks = 0;             // pairs of paths that part and meet again (each holds half a seal)
    int cracked = 0;           // the 195 cracked walls on the way (-1: the book's)
    int enemies = 2;           // per slay room for one player
    int floors = 1;            // a fortress's storeys (a cave stays at 1)
    bool lure = false;         // a guard behind a window door
};

// The difficulty tiers.
const std::vector<Tier>& tiers();
const Tier* findTier(const std::string& name); // nullptr when unknown

// Rooms a tier makes for `players` people: its range's top for one, about one more room per player
// after that... see roomsFor's comment in the .cpp for the curve; capped at 40.
int roomsFor(const Tier& tier, int players);
// Enemies in a slay room for `players` people (more friends, more to fight).
int enemiesFor(const Tier& tier, int players);

// The section names the "sections" parameter takes, in any order, comma separated:
//   key       a key from a room before a locked door (the 195 rule book places it)
//   slay      clear the room of its enemies (a slay quota): the room's ways on open
//   torches   light every torch in the room (the first puzzle)
//   button    push the crate onto the plate (a weighted button)
//   lure      a guard behind a window door: make a noise so he opens it
//   boss      the end: slay the boss (behind the seal when the dungeon has forks)
//   treasure  the end: take the treasure (instead of the boss)
const std::vector<std::string>& sectionNames();
// The room clear conditions a section can be (slay, torches, button).
const std::vector<std::string>& conditionNames();

// ---------------------------------------------------------------- the generator

// The parameters this book adds: tier, players, sections, goal, forks, style, floors, storey,
// rewards, rusty, coop, lure, enemies. A generator that has them is a tiered dungeon.
void addParams(Generator& generator);
// Whether the params carry this book's parameters, and the tier they name (nullptr: "custom").
bool tiered(const Params& params);
const Tier* tierOf(const Params& params); // the tier named, or nullptr ("custom" or no book params)
// What the parameters ask for once the tier's defaults are filled in.
struct Wanted {
    // False for a plain dungeon (tier custom, no sections, forks or fortress): the stages leave it as
    // task 170/195 made it.
    bool active = false;
    std::string tier = "custom";
    int players = 1;
    int rooms = 0;              // 0: the generator's own "rooms" parameter
    std::vector<std::string> sections;
    std::string goal = "boss";  // "boss" or "treasure"
    int forks = 0;
    int keys = -1, cracked = -1; // for the 195 rule book (-1: its own)
    std::string style = "cave"; // "cave" (flat) or "fortress" (floors)
    int floors = 1;
    float storey = 4.0f;        // metres between floors
    float rewards = 1.0f;       // chance a dead end's reward is in a hidden niche instead of in the open
    float rusty = 0.25f;        // chance a door off the way is rusty (can be bashed open; loud)
    bool coop = true;           // an optional co-op chest (two plates at once); never needed to finish
    bool lure = false;
    int enemies = 2;            // per slay room, players included
    float minutes = 0.0f;
};
// What a dungeon should contain for these settings.
Wanted wanted(const Params& params);

// The stages (GenDungeon.cpp puts them in order): mission after the graph, puzzles after the 195
// rules, populate after dress (GenDungeon runs it instead of the plain spawns when active), check last.
Stage missionStage();
Stage puzzlesStage(); // sections as room clear conditions, the seal, the lure, dead-end rewards, doors by rule
Stage populateStage(); // enemies, guard, boss and props by the rules; a fortress's heights and stairs
Stage checkStage(); // the dungeon as a khy::dep graph, checked with the rules; made again when it fails

// ---------------------------------------------------------------- the check

// The finished layout as a dependency graph (one area per open region between gates; see the top
// of this file). `players` 0: the layout's own "players" parameter (1 without one).
dep::Graph depGraph(const Layout& layout, int players = 0);

// This book's own rules over a finished layout (the dep check is separate).
struct Finding {
    std::string rule; // "no-bare-dead-end", "sections-in-order", "tier-size", "boss-sealed"
    bool ok = true;
    std::string why;
};
// Checks a dungeon against the rules and lists what is wrong.
std::vector<Finding> checkRules(const Layout& layout, const dep::Graph& graph, const dep::Report& report);

// The glyphs this book adds to a layout's grid (next to khy/RuleBook.h's):
//   '!' bars across a room's way on (open when the room is cleared)   '&' the sealed boss door
//   'w' a window door (the guard opens it)                            '$' a hidden wall (a bomb)
//   'g' a small reward (coins, a heart)   'h' a seal half   'i' a puzzle torch (unlit)
//   'p' a pressure plate   'q' a crate to push   '<' stairs (a floor up or down)   'P' a co-op plate
constexpr const char* kLegend = "! bars (room clear)  & sealed door  w window door  $ hidden wall  g reward  h seal half  i puzzle torch  p plate  q crate  < stairs  P co-op plate";
bool isGate(char glyph); // a gate of either book (doors, cracked, outside, bars, seal, window, hidden)

} // namespace khy::gen::rules
