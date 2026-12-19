#pragma once

#include "khy/Process.h"

#include <glm/glm.hpp>

#include <map>
#include <string>
#include <vector>

namespace khy {

// Where the nodes of one level of a diagram are drawn, by themselves: layers left to right (what comes first is on
// the left), rows in each layer ordered so crossings are few. A level is the top diagram (scope "") or the inside
// of one Act (scope = the Act's id). When every node of the level has a saved place (Process::layout), that is used
// instead. Our own simple layered layout; the ordering by neighbours' average row is the textbook sweep of
// Sugiyama, Tagawa and Toda, "Methods for visual understanding of hierarchical system structures" (1981).
struct ProcessDrawing {
    std::map<std::string, glm::vec2> pos; // node id -> (layer, row), in units of one node cell
    int layers = 0;
    float rows = 0.0f;
    bool fromLayout = false;               // the saved places were used
};
// Where every node of `scope` ("" = the top) is drawn: its saved place, else layers left to right by the ways between them.
ProcessDrawing layoutProcess(const Process& p, const std::string& scope = {});

// A node in a few plain words for its box ("timer 30 s", "collect 3 coin", "area door"); its kind when it has no
// settings to say. `kids`: even plainer ("wait 30 seconds", "get 3 coin").
std::string describeNode(const ProcessNode& n, bool kids = false);

// What the editor does to a diagram, each change checked and undoable (the Process window and the kids' build menu
// use only this, so both write the same file). A refused change leaves the diagram as it was and says why in plain
// words.
class ProcessEdit {
public:
    ProcessEdit();
    // Starts over with a small valid game (start, then win), or with a diagram (checked: false and why when it is none).
    void reset(const std::string& name = "My game");
    // Reads a diagram file (as load; false and why when unreadable or not valid).
    [[nodiscard]] bool open(const std::string& file, std::string* error = nullptr);
    // Writes the diagram as JSON and marks it unchanged (false and why when it can't write).
    [[nodiscard]] bool save(const std::string& file, std::string* error = nullptr);
    // Takes this diagram JSON (undo and redo start empty); false and why when it isn't one.
    [[nodiscard]] bool load(const nlohmann::json& j, std::string* error = nullptr);
    // A sample to learn from: "good" (collect coins and reach the exit before a timer runs out) or "broken" (an
    // exclusive choice into a join that waits for both ways: the check says why it can never finish). False for
    // another name.
    bool sample(const std::string& name);

    const Process& process() const { return m_process; } // the diagram as it is now
    // The problems now (cached until the next change), in the words of the validator.
    const std::vector<ProcessProblem>& problems();
    bool finishable(); // no problem now is an error
    // The first error in plain words ("" when the game can be finished).
    std::string firstError();

    // A new node in `scope` ("" = the top), with default settings; its id, or "" and why.
    std::string addNode(ProcessKind kind, const std::string& scope = {}, std::string* why = nullptr);
    // A way from one node to another; "" when made, else why not ("A game cannot go into Start.").
    std::string link(const std::string& from, const std::string& to, bool recover = false, const std::string& on = {}, const std::string& when = {});
    bool unlink(size_t edge); // removes way number `edge`; false when there is none
    // The node and every way into or out of it (and an Act's inside).
    bool removeNode(const std::string& id);
    // One setting of a node (not its id, kind or parent); false when there is no such node.
    bool setSetting(const std::string& id, const std::string& key, const nlohmann::json& value);
    bool setWhen(size_t edge, const std::string& when); // way `edge`'s condition; false when there is none
    bool move(const std::string& id, glm::vec2 at); // saves a place for it (a view only)
    // Writes every node of `scope` its place from the automatic layout.
    void tidy(const std::string& scope = {});

    bool undo(); // back one change; false when there is none
    bool redo(); // the change undone last, again; false when there is none
    bool canUndo() const { return !m_undo.empty(); } // there is a change to undo
    bool canRedo() const { return !m_redo.empty(); } // there is an undone change to redo
    bool changed() const { return m_changed; } // changed since it was opened or saved
    int revision() const { return m_revision; } // goes up by one with every change (views redraw when it moves)

private:
    void remember();
    void touched(); // after a change: problems are checked again, the revision goes up

    Process m_process;
    std::vector<nlohmann::json> m_undo, m_redo;
    std::vector<ProcessProblem> m_problems;
    bool m_checked = false, m_changed = false;
    int m_revision = 0;
};

} // namespace khy
