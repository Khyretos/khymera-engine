#pragma once

#include "khy/GameRules.h"
#include "khy/Process.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace khy {

// Runs a GPMN diagram (docs/plans/gpmn.md section 5): the player's progress is tokens that move along
// the edges. Events wait for something to happen, steps do something and move on, gateways split and
// join, an Act runs its own small diagram, and a failure sends tokens down a Recover edge.
//
// It is deterministic: it advances only when the game calls update(dt) (the fixed tick) and signal(),
// and its state saves and loads (saveState / loadState), so a replay or a saved game continues the
// same way. The first Win or Lose that a token reaches ends the whole run.
//
// Ideas from: OMG, "Business Process Model and Notation 2.0" (2011), token semantics for gateways,
// events and boundary events; Flowable (flowable.com, Apache-2.0): the idea of an engine that runs a
// checked definition; ideas only, no code.

// What a step does in the game. The engine's own host (209e) calls the Lua bindings; tests give their own.
class ProcessHost {
public:
    virtual ~ProcessHost() = default;
    // Runs a Do, Generate, Camera, Rule or Table step. False (with `error`) when it failed: the token then
    // takes the step's Recover path for "error".
    virtual bool step(const ProcessNode& node, std::string* error) {
        (void)node;
        (void)error;
        return true;
    }
};

// What happened in the run, in order (the live view and the `process.*` hooks read these).
struct ProcessEvent {
    // What kind of thing happened.
    enum class Kind : uint8_t {
        Entered, // a token arrived at `node`
        Left,    // a token left `node` along an edge
        Failed,  // a step at `node` failed (`text` says why)
        Ended    // the run is over: `text` is the outcome
    } kind = Kind::Entered;
    std::string node;     // the node ("" for Ended)
    std::string text;     // Failed: why; Ended: "win" or "lose"
};

// Plays a game process diagram (docs/plans/gpmn.md): tokens move from the Start along the edges as steps finish.
class ProcessRun {
public:
    // The diagram must outlive the run, and should have passed Process::validate().
    explicit ProcessRun(const Process& process, ProcessHost* host = nullptr);
    void setHost(ProcessHost* host) { m_host = host; } // who carries out the steps (null: nobody, for tests)

    // Puts the first token on the Start. False when the diagram has none, or it is running already.
    [[nodiscard]] bool start();
    // Time passes (timers).
    void update(double dt);
    // Something happened in the game: `kind` is an event kind ("area", "collect", "defeat", "destroy",
    // "message"), `key` what it is about (the zone, the item, the group, the set, the message name), `amount`
    // how many. For "destroy" with a percent goal, `total` is the size of the set.
    void signal(const std::string& kind, const std::string& key, double amount = 1.0, double total = 0.0);
    // The player failed ("die", "timeout" or "error"): tokens on steps that have a matching Recover edge
    // take it; if none does, the game is lost.
    void fail(const std::string& on);
    // A Needs group's goal was reached (the engine checked it against its dependency graph).
    void needsDone(const std::string& nodeId);

    // Facts the Either, Any and Loop conditions read ("score >= 10"); the host sets them.
    Facts& facts() { return m_facts; }
    const Facts& facts() const { return m_facts; } // the same, read-only

    bool running() const { return m_started && m_outcome.empty(); } // started and not yet won or lost
    // "" while it runs, then "win" or "lose".
    const std::string& outcome() const { return m_outcome; }
    // Where the tokens are, as node ids (the live view).
    std::vector<std::string> tokens() const;
    // The nodes the tokens have been on, in the order they were first entered (the path travelled).
    const std::vector<std::string>& path() const { return m_path; }
    // What happened since the last call, in order; the list starts empty again.
    std::vector<ProcessEvent> takeEvents();

    // The state as JSON, and back: tokens, counters, waits, facts, outcome.
    nlohmann::json saveState() const;
    [[nodiscard]] bool loadState(const nlohmann::json& state, std::string* error = nullptr); // false (and why, in `error`) when it is not a saved state of this diagram

private:
    // One place the run has got to: the node it waits on and what it has counted there.
    struct Token {
        int node = -1;
        double waited = 0.0;     // Timer
        double count = 0.0;      // Collect / Defeat / Destroy
        double total = 0.0;      // Destroy by percent: the size of the set
        int group = 0;           // tokens of one First gateway share it: the first to fire cancels the rest
        int act = -1;            // the Act node it runs in, -1 at the top
        int from = -1;           // the edge it came by (All joins)
    };
    void enter(int node, int act, int from, int group); // a token arrives at `node` (by edge `from`) and settles
    void leave(const Token& token, int edge);           // the token goes on along edge index `edge`
    void settle(Token token, bool ready = false); // ready: a Loop that has waited its update and now asks
    bool conditionHolds(const std::string& text) const; // the condition `text` parses and holds on the facts
    void finish(const std::string& outcome);             // the run is over ("win" or "lose"): every token goes
    void note(ProcessEvent::Kind kind, const std::string& node, const std::string& text = {});
    // A step failed `on` ("die", "timeout", ...): the token takes a matching Recover edge, else its
    // act recovers, else the game is lost.
    void failToken(const Token& t, const std::string& on, const std::string& why);
    int indexOf(const std::string& id) const;              // the node with this id (-1: none)
    std::vector<int> outsOf(int node, bool recover) const; // the node's outgoing edges, Recover ones or plain ones

    const Process& m_process;
    ProcessHost* m_host;
    bool m_started = false;
    std::string m_outcome;
    std::vector<Token> m_tokens;
    std::map<int, std::vector<int>> m_arrived; // All join node -> the incoming edges a token has come by
    int m_nextGroup = 1;
    // A counting event (Collect, Defeat, Destroy) left by its Recover path keeps what it had counted, for the token
    // the path brings back to it: falling off the city does not mend the buildings already down (task 209h).
    struct Kept {
        double count = 0.0, total = 0.0;
    };
    std::map<int, Kept> m_kept;
    Facts m_facts;
    std::vector<std::string> m_path;
    std::vector<ProcessEvent> m_events;
    std::map<std::string, int> m_index;
    int m_depth = 0;
};

} // namespace khy
