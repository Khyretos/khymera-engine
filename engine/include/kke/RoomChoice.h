#pragma once

// Rooms that choose on first entry (task 216, docs/DEPENDENCY_GRAPHS.md "Rooms that choose"): the
// dependency graph (kke/DepGraph.h) of a dungeon may hold slots, placeholders that are not decided
// yet ("an obstacle here", "a reward here": the non-terminals of Dormans's mission grammar). The
// first time the player enters a slot's room the resolver picks what goes there from how they have
// been playing, and keeps only a choice after which the game can still be finished.
//
//   dep::RoomResolver resolver(graph);
//   resolver.addSlot("room4", "obstacle", { {"guards", NodeKind::Slay, 3, {"fight"}}, {"torches", ...} });
//   dep::Choice c = resolver.enter("room4", style);     // decides now (the same answer on every later call)
//
// How it picks (the numbers are plain, so a maker can read them):
//   - an option is tried by putting it into a copy of the graph and running dep::check(): an option
//     with any error (a cycle, a goal nothing reaches, a co-op step needed, a soft lock) is rejected
//     and the reason is kept. "empty" (the slot left as it was) is always offered, so a slot always
//     resolves, and it is the answer when the graph was broken before the slot was touched.
//   - the rest are scored 1 - load for each of the option's tags, averaged: the player who has been
//     fighting a lot (fight load high) gets something else (a puzzle, a quiet room); one who has not
//     fought gets a fight. A hurt player (health low) is pushed away from "fight" and towards
//     options with relief "heal".
//   - ties go to a hash of the seed, the room and the option, so the same seed and the same play
//     give the same dungeon (a replay or a bug report can be reproduced).
// The graph passed in must have passed check() already; only then are slots resolved by this rule.
// Ideas from Dormans and Bakkes 2011 ("Generating Missions and Spaces for Adaptable Play
// Experiences": the rules fit the player), Yannakakis and Togelius 2011 (experience-driven
// content generation), Hunicke 2005 (dynamic difficulty, "The Case for Dynamic Difficulty
// Adjustment in Games"); written anew. Pure CPU, no GPU, no window.

#include "kke/DepGraph.h"

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <string>
#include <vector>

namespace kke::dep {

// How the player has been playing: a load per kind of activity (0 none, 1 all the time, a running
// average over the last rooms) and their health.
class PlayerStyle {
public:
    // A room was finished: it was `tags` (for example "fight", "puzzle", "explore"). Every load
    // decays by 30 per cent and each tag in `tags` adds 30 per cent.
    void finishRoom(const std::vector<std::string>& tags);
    // 0 (nearly dead) to 1 (full).
    void setHealth(float health);
    // The health last set (1 when never).
    float health() const { return m_health; }
    // Sets a load directly (0 to 1), for a game that tracks its own numbers.
    void setLoad(const std::string& tag, float value);
    // The load for a tag, 0 when never seen.
    float load(const std::string& tag) const;
    // How many rooms were finished.
    int rooms() const { return m_rooms; }
    // Health, rooms and every load, for a playtest log.
    nlohmann::json toJson() const;

private:
    std::map<std::string, float> m_load;
    float m_health = 1.0f;
    int m_rooms = 0;
};

// One thing a slot may become.
struct Option {
    std::string name;                // "guards"; shown in the log
    NodeKind kind = NodeKind::Task;  // the node kind it makes (Slay, Puzzle, Button, Item, Task ...)
    int amount = 0;                  // slay: enemies; button: weight
    std::vector<std::string> tags;   // what it asks of the player: "fight", "puzzle", "explore"
    std::string relief;              // "heal" for a heart, "" otherwise
    float minutes = 0.0f;            // time it takes (the critical path)
    std::vector<std::string> needs;  // node ids it also needs (a key it uses)
};

// What happened when a slot resolved.
struct Choice {
    std::string slot;                // the slot node's id
    std::string option;              // the chosen option's name ("empty" when nothing fit)
    float score = 0.0f;              // its score (see the top of this file)
    bool changed = false;            // false when the answer is "empty" or the slot was already resolved
    bool fresh = false;              // true only on the call that decided
    std::vector<std::pair<std::string, std::string>> rejected; // option name, why (first error)
};

// Holds a graph and its unresolved slots.
class RoomResolver {
public:
    // `graph` should have passed check(); `seed` breaks ties between equal options.
    explicit RoomResolver(Graph graph, uint64_t seed = 1);
    // Marks a node as a slot with the options it may become. False when the node is missing or is
    // a slot already. `type` is for people ("obstacle", "reward").
    bool addSlot(const std::string& nodeId, const std::string& type, std::vector<Option> options);
    // Resolves the slot of that room (a node's id or its `room` field) the first time; later calls
    // return the same choice with fresh false. A room without a slot returns an empty Choice.
    Choice enter(const std::string& room, const PlayerStyle& style);
    // The graph as it stands now (resolved slots are real nodes).
    const Graph& graph() const { return m_graph; }
    // Slots still open.
    size_t open() const;
    // Every choice so far, as JSON, to save with a playtest.
    nlohmann::json toJson() const;
    // True when the graph passed check() on construction.
    bool baselineOk() const { return m_baseOk; }

private:
    // A slot and what became of it.
    struct Slot {
        std::string node, type;
        std::vector<Option> options;
        bool done = false;
        Choice choice;
    };
    Graph m_graph;
    uint64_t m_seed;
    bool m_baseOk = false;
    std::vector<Slot> m_slots;
};

} // namespace kke::dep
