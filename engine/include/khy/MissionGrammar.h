#pragma once

// The mission grammar (task 213, docs/DEPENDENCY_GRAPHS.md "Mission grammar"): a dungeon's mission, the
// graph of what the player must do and get (khy/DepGraph.h), written by rewrite rules that are data,
// not code. After Dormans 2010 ("Adventures in Level Design: Generating Missions and Spaces for Action
// Adventure Games", PCGames 2010): the mission is made apart from the space, from a start symbol by
// replacing symbols with small graphs until only terminals are left; written anew.
//
//   mission::Mission m = mission::generate(mission::defaultGrammar(), {.tier = "hard", .players = 2, .seed = 7});
//   // m.graph is a dep::Graph that passed dep::check(); m.tight names the edges whose child must be
//   // placed behind its parent in the space (the key behind the test that guards it).
//
// A rule replaces ONE non-terminal (its left side) with a small graph (its right side):
//   - nodes are symbols; a symbol with a rule is a non-terminal, one with a terminal entry becomes a dep node
//   - edges are needs / uses / unlocks; "tight" marks the placement rule (Dormans's tight edge: behind the
//     parent in space), anything else is loose (anywhere)
//   - `entry` nodes take over the edges that came into the replaced symbol, `exit` nodes those that left it
//     (a key-lock rule has two entries: the test that gives the key, and the lock on the way)
//   - `grow` marks a rule that makes more non-terminals; when the mission is as big as the tier asks, only
//     rules without it are used, so every derivation ends (validate() proves each symbol can end)
//   - `level` of a right-side node: "inherit" (the default), "+1" or a number: the act it belongs to. A slay
//     terminal has amount + perLevel * level foes (rising difficulty), times (1 + 0.5 (players - 1)) as in 210
//   - `newSkill` takes the next name from the grammar's pool for {skill} (and the last for {prev}); rules can
//     ask for minSkills / maxSkills already taught: kihon (learn alone), kihon-kata (repeat), kata (combine with an
//     older skill), kumite (test), the teaching structure of Dormans 2010
//
// The generator works from the goal's side as designers draw it: the start rule lays the three acts and
// the boss, the act rules grow them. A mission is kept only when dep::check() passes (a goal that can be
// reached, no key behind its own lock, no co-op step needed); else the next seed is tried. With two or more
// players every act also gets an optional co-op chest (minPlayers 2), never required.
// JSON (YAML through khy/DataFile.h):
//   { "name": "zelda3", "start": "Dungeon", "skills": ["sword", "bow"],
//     "terminals": { "Boss": { "kind": "goal", "label": "Boss", "minutes": 3 }, ... },
//     "rules": [ { "name": "dungeon", "lhs": "Dungeon", "weight": 1,
//                  "nodes": [ "Entrance", { "symbol": "Act", "level": "0" }, "Boss" ],
//                  "edges": [ [0, 1], [1, 2] ], "entry": [0], "exit": [2] } ] }
//   an edge is [from, to] or { "from": 0, "to": 1, "kind": "unlocks", "tight": true }.
// Pure CPU, no GPU, no window.

#include "khy/DepGraph.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy::dep::mission {

// What a terminal symbol becomes in the dep graph.
struct Terminal {
    std::string kind = "task";   // a dep node kind name ("slay", "puzzle", "key", "lock", "start", "goal" ...)
    std::string label;           // for people; {n} counts the terminals of this symbol, {skill} and {prev}
    int amount = 0;              // slay: foes; button: weight
    int perLevel = 0;            // slay: more foes per level (the rising difficulty)
    float minutes = 0.0f;        // time (critical path); grows 10 per cent per level
    std::vector<std::string> tags;
};

// One node of a rule's right side.
struct RhsNode {
    std::string symbol;
    std::string level = "inherit"; // "inherit", "+1" or a number
    std::string label;             // overrides the terminal's label
};

// One edge of a rule's right side (indices into its nodes).
struct RhsEdge {
    int from = 0, to = 0;
    EdgeKind kind = EdgeKind::Needs;
    bool tight = false;
};

// A rewrite rule.
struct Rule {
    std::string name;
    std::string lhs;
    std::vector<RhsNode> nodes;
    std::vector<RhsEdge> edges;
    std::vector<int> entry, exit; // empty: node 0 enters, the last node exits
    float weight = 1.0f;
    bool grow = false;            // makes more non-terminals (not used once the mission is big enough)
    bool newSkill = false;        // takes the next skill name from the pool
    int minSkills = 0, maxSkills = -1; // skills already taught (-1: no limit)
    int minLevel = 0, maxLevel = 99;   // the level of the symbol it replaces
    int minTarget = 0, maxTarget = 1000000; // the mission size asked for (a small dungeon takes a one-act start rule)
};

// A grammar: the start symbol, the terminals, the rules and the pool of skill names.
struct Grammar {
    std::string name;
    std::string start = "Dungeon";
    std::map<std::string, Terminal> terminals;
    std::vector<Rule> rules;
    std::vector<std::string> skills;
    // Whether the symbol has a rule (a non-terminal).
    bool nonTerminal(const std::string& symbol) const;
};

// Reads the format above. False with `error` naming the rule at fault.
[[nodiscard]] bool fromJson(const nlohmann::json& data, Grammar& out, std::string* error = nullptr);
// The grammar as JSON (to save or edit).
nlohmann::json toJson(const Grammar& grammar);
// The built-in grammar: three acts, a threshold guardian, a mid-boss with an item the boss needs, key-lock
// rules, and the teach-repeat-combine-test chain (also data/docs: docs/DEPENDENCY_GRAPHS.md).
const Grammar& defaultGrammar();
// What is wrong with a grammar: a symbol with no rule and no terminal, a non-terminal that cannot end
// (every rule of it grows, or a loop of rules without `grow`), a bad entry or edge, an unknown terminal kind.
std::vector<std::string> validate(const Grammar& grammar);

// What to make.
struct Options {
    std::string tier = "medium";  // "easy", "medium", "hard", "epic" (khy/DungeonRules.h) or "custom"
    int players = 1;              // 1 to 8: more foes and more steps; co-op chests from 2
    uint64_t seed = 1;
    int target = 0;               // mission size in nodes; 0: from the tier and players
    int tries = 60;               // seeds tried before giving up
    int sideRooms = 0;            // optional dead-end side rooms (forks) hung off the steps of each act, besides the co-op chests
};

// The result.
struct Mission {
    bool ok = false;              // the graph passed dep::check()
    Graph graph;
    // Edges (from id, to id) whose child must stand behind its parent in the space.
    std::set<std::pair<std::string, std::string>> tight;
    Report report;
    int attempts = 0;             // seeds tried (1 when the first worked)
    int levels = 0;               // acts made
    std::vector<std::string> log; // which rules fired, in order (for the editor and bug reports)
    std::string error;            // when !ok: why
};

// How many mission nodes a tier asks for with this many players.
int targetFor(const std::string& tier, int players);
// Makes a mission. The same grammar, options and seed give the same mission.
Mission generate(const Grammar& grammar, const Options& options = {});

} // namespace khy::dep::mission
