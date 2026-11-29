#pragma once

// Game to graph (task 215, docs/DEPENDENCY_GRAPHS.md): the dependency graph of a scene that was made by hand.
// A designer who placed a key, a door, a button and a trigger zone and wired them has made a puzzle; this reads
// what they placed and wired, builds the graph khy::dep checks (khy/DepGraph.h), and so tells them whether the
// level can be finished and what to fix. Then, while the game runs, which steps are done, which can be done now
// and which wait for something (the token view), and the order a player really took, saved and replayed.
//
// What counts as a graph node: a thing named by a wire, by a "needs:" / "unlocks:" tag, or carrying a role tag.
//   role tags   start, goal (exit, win), key, item (pickup, inventory), lock (locked, door), button, puzzle, zone, area, slay
//   needs:A     this thing needs A first (A is a thing's name); a key needs by "needs:" makes an "unlocks" link into a lock
//   unlocks:B   this thing opens B
//   a wire      "when A fires, B is sent an input": B comes after A. Sending "win", "finish" or "complete" ends the game.
// The first things the player can do (nothing before them) hang off a "start" node, locks and goals do not: a lock
// nothing unlocks, or a goal nothing leads to, stays a problem check() names.
// Pure CPU, no engine.

#include "khy/DepGraph.h"
#include "khy/Wires.h"

#include <set>
#include <string>
#include <vector>

namespace khy::dep {

// A thing in the scene as far as the graph cares: its name and its tags (an interactable's, a zone's "zone", a part's).
struct SceneThing {
    std::string name;
    std::vector<std::string> tags;
    std::string room;      // where it stands, when the scene knows (lanes in the dependency view)
};

// What a scene gives: its things and its wires.
struct SceneFacts {
    std::string name;
    std::vector<SceneThing> things;
    WireSet wires;
};

// The graph read from a scene, and what could not be read (a plain-words note per thing left out or guessed).
struct Extracted {
    Graph graph;
    std::vector<std::string> notes;
};

// Reads the graph out of a scene's things and wires.
Extracted fromScene(const SceneFacts& facts);

// ---------------------------------------------------------------- the token view

// Where a step stands: done, can be done now, or waits for something.
enum class Token : uint8_t { Done, Available, Blocked };
// The token state's name.
const char* toString(Token token);

// Per node: done (in `done`), available (not done, everything it needs is), or blocked.
std::vector<Token> tokenView(const Graph& graph, const std::set<std::string>& done);
// The needs of a node that are not met yet (node indices), for "waiting for the red key".
std::vector<int> missingNeeds(const Graph& graph, const std::set<std::string>& done, int node);

// ---------------------------------------------------------------- play orders

// The order a player did the steps in (node ids), saved with the level.
struct PlayOrder {
    std::string name;                 // "first try", "speed run"
    std::vector<std::string> steps;
    // {"name": ..., "steps": [...]}, the shape saved next to the level.
    nlohmann::json toJson() const;
    // Reads what toJson wrote; false (with the reason in *error) when the shape is wrong.
    [[nodiscard]] bool fromJson(const nlohmann::json& data, std::string* error = nullptr);
};

// Plays the order through the graph. "" when every step could be done at its turn and the last one is the goal;
// else the first step that could not, in plain words.
std::string replay(const Graph& graph, const PlayOrder& order);

} // namespace khy::dep
