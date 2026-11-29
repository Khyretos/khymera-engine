#pragma once

#include <glm/glm.hpp>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Game Process Model Notation (task 209, docs/plans/gpmn.md): a small, checked diagram of how a
// game goes from start to finish. A token (the player's progress) moves along edges; events wait
// for something to happen, steps do something, gateways split and join paths, a Recover edge says
// where to go when a step fails.
//
// This file is the model, the file format and the validator. The meaning (nodes, edges and their
// settings) is apart from the layout (where a node is drawn), so any view can show the same game.
//
// Ideas from (our own shapes and code, nothing copied): OMG, "Business Process Model and Notation
// 2.0" (2011): tokens, gateways, boundary events, sub-processes; van der Aalst, "The application of
// Petri nets to workflow management" (1998): soundness, every started process can complete;
// Murata, "Petri nets: properties, analysis and applications" (1989): reachability in a state
// space; Harel, "Statecharts: a visual formalism for complex systems" (1987): nested scopes.

// What a node is. The names in files are lower case (kindName).
enum class ProcessKind : uint8_t {
    // events: wait for something
    Start, Win, Lose, Area, Collect, Defeat, Destroy, Timer, Message,
    // steps: do something, then the token moves on
    Do, Generate, Camera, Rule, Table,
    // gateways
    Either, All, Any, First,
    // structure
    Act, Needs, Loop,
};

// The kind's name as the file writes it ("start", "timer", "either", ...).
const char* kindName(ProcessKind k);
// The kind a name in the file stands for; false for a name that is none.
bool kindFromName(const std::string& name, ProcessKind& out);
bool isEnd(ProcessKind k);      // Win, Lose
bool isEvent(ProcessKind k);    // waits for something to happen (Start excluded: it only begins)
bool isGateway(ProcessKind k);  // Either, All, Any, First
// The settings a node of this kind must have ("seconds", "what", ...).
std::vector<std::string> requiredSettings(ProcessKind k);

// One box of the diagram: its id, its kind and its settings.
struct ProcessNode {
    std::string id;
    ProcessKind kind = ProcessKind::Do;
    std::string parent;          // an Act's id when it is inside one, "" at the top
    nlohmann::json settings = nlohmann::json::object(); // everything but id, kind and parent
};

// A way from one node to another. A Recover edge is the other way out of a step when it fails.
struct ProcessEdge {
    std::string from, to;
    bool recover = false;
    std::string on;              // Recover: "die", "timeout", "error" or "any" ("" = any)
    std::string when;            // a condition for Either and Any ("" = otherwise)
};

// How bad a problem is.
enum class ProcessSeverity : uint8_t { Error, Warning };

// One thing the validator found: a stable code, where, and what to do.
struct ProcessProblem {
    ProcessSeverity severity = ProcessSeverity::Error;
    std::string code;     // "has-start", "path-ends", "sound", ...
    std::string node;     // the node it is about ("" for the whole diagram)
    std::string message;  // plain words
};

// A whole diagram (docs/plans/gpmn.md): its nodes, the ways between them and where each is drawn.
struct Process {
    std::string name;
    std::vector<ProcessNode> nodes;
    std::vector<ProcessEdge> edges;
    std::map<std::string, glm::vec2> layout; // node id -> where it is drawn (a view only)

    const ProcessNode* find(const std::string& id) const; // the node with that id, or null
    // Reads the JSON of docs/plans/gpmn.md section 6. False with `error` for something that is not a diagram.
    [[nodiscard]] static bool fromJson(const nlohmann::json& j, Process& out, std::string* error = nullptr);
    nlohmann::json toJson() const;

    // The checks of docs/plans/gpmn.md section 4. Empty when the diagram is good.
    // `maxStates` bounds the state search; a diagram too big to search is an error, never a pass.
    std::vector<ProcessProblem> validate(size_t maxStates = 100000) const;
    // True when validate() has no error.
    bool ok(size_t maxStates = 100000) const;
};

} // namespace khy
