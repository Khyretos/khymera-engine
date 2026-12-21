#pragma once
// Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a
// visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9);
// the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics
// and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied.
// MachineDoc: a state machine as a file you edit (task 158-36, docs/EDITOR.md "The State Machine panel").
// The State Machine panel shows machines that are running; this is the other half: a machine saved as JSON
// (khy::fsm::Definition::fromJson's format, usually animation/<name>.fsm.json) that the editor changes
// state by state and transition by transition, checks after every edit and saves. Every edit is validated by
// building the machine; one that would make it invalid is refused with the reason and changes nothing.
// No ImGui here, so it is tested by itself (tests/test_machine_doc.cpp).
#include "khy/StateMachine.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy::editor {

// What an arrow waits for besides its event (task 158-36b), as the editor's boxes hold it. Every part left empty is not
// checked; all the parts that are set have to hold. The engine's form is khy::fsm::Guard.
struct ArrowGuard {
    std::string key;      // a value the machine holds (fsm.set): "" = no compare
    std::string op;       // "" = the key is true (or false, with expected = false); else == != < <= > >=
    std::string value;    // what op compares with, as typed: 3, 0.5, true, [1, 2, 3], or text
    bool expected = true; // with no op: the key has to be true (false: has to be false or unset)
    std::string when;     // a named condition (fsm.condition / Hooks::condition)
    float after = 0.0f;   // seconds in the source state first
    bool internal = false; // to a child of the source: the source is not left and entered again

    // True when nothing is checked (no compare, condition or time).
    bool empty() const { return key.empty() && when.empty() && after <= 0.0f; }
};

// A machine file open for editing: every edit is checked, undoable and saved as readable JSON.
class MachineDoc {
public:
    // One state ("Idle") and nothing else: a machine to start from.
    static MachineDoc blank(const std::string& name);
    // Reads and checks a file. The result is in the flat form Definition::toJson writes (transitions listed at the top).
    // False with `error` set ("states[2]: ...") and `out` untouched.
    [[nodiscard]] static bool load(const std::string& path, MachineDoc& out, std::string& error);
    // The same from text already in memory.
    [[nodiscard]] static bool parse(const std::string& text, MachineDoc& out, std::string& error);
    // Writes the machine (indented, ends with a newline). Clears dirty().
    [[nodiscard]] bool save(const std::string& path, std::string& error);

    // The machine as it would be saved (the flat form, transitions at the top).
    const nlohmann::json& spec() const { return m_spec; }
    // The machine as the engine would run it; null with `error` set when the spec does not build.
    std::shared_ptr<fsm::Definition> build(std::string& error) const;
    // Changes since the last save or load.
    bool dirty() const { return m_dirty; }
    // Up by one with every change, so a view knows to rebuild.
    uint64_t revision() const { return m_revision; }
    const std::string& name() const { return m_name; } // the machine's name ("" when it has none)
    void setName(const std::string& name); // "" removes it; undoable like any change

    // ---- Edits: each returns "" when done, or the reason it was refused (nothing changed) --------------------
    // Adds a state under `parent` ("" = the top level). A leaf that gets a child becomes a compound state.
    std::string addState(const std::string& parent, const std::string& name, bool parallel = false);
    // Removes the state with everything inside it, and the transitions that leave or enter any of them.
    std::string removeState(const std::string& name);
    // Renames a state everywhere it is named (transitions, initial states).
    std::string renameState(const std::string& from, const std::string& to);
    // The clip a state plays on entering ("" for none).
    std::string setAnim(const std::string& state, const std::string& anim, float fade = 0.2f, float speed = 1.0f, bool loop = true);
    // The child a compound state (or the machine, parent "") starts in.
    std::string setInitial(const std::string& parent, const std::string& child);
    // Parallel states run all their children at once.
    std::string setParallel(const std::string& state, bool parallel);
    // from --event--> to ("*" for from = from anywhere). `after` > 0 makes it wait that many seconds instead of an event when
    // `event` is empty.
    std::string addTransition(const std::string& from, const std::string& event, const std::string& to, float after = 0.0f);
    // The event an arrow waits for. "" makes it fire on its own once its condition holds (it needs one).
    std::string setTransitionEvent(size_t index, const std::string& event);
    // The condition, timing and internal flag of an arrow, as set (an empty ArrowGuard when there is none).
    ArrowGuard transitionGuard(size_t index) const;
    // Replaces them. Refused when the value does not suit the op, or when an arrow with no event would have no condition.
    std::string setTransitionGuard(size_t index, const ArrowGuard& guard);
    // A new arrow from -> to, as a drag from one box to another makes it: its event is the target's name in lower case
    // ("Patrol" -> "patrol", then "patrol2" when one from the same state already listens for that). `index` gets the new
    // arrow's number.
    std::string link(const std::string& from, const std::string& to, size_t* index = nullptr);
    // The animation layer a state and the states inside it play on (G158): index -1 removes it (the parent's then).
    // Refused when another state has that layer, or the index or weight is out of range.
    std::string setLayer(const std::string& state, const fsm::AnimLayerSpec& layer);
    // The layer set on a state (index -1 when none is set there).
    fsm::AnimLayerSpec layer(const std::string& state) const;
    // The behaviour tree (a bt.define name) a state runs while active (G158); "" removes it.
    std::string setBehaviour(const std::string& state, const std::string& behaviour);
    // A tag on a state: free text for tools and games ("ui": "menu"); the machine does not use it. value "" removes it.
    std::string setTag(const std::string& state, const std::string& key, const std::string& value);
    std::string removeTransition(size_t index); // "" when removed, else why not
    size_t transitionCount() const; // arrows between states

    // There is a change to take back.
    bool canUndo() const { return !m_undo.empty(); }
    // There is a taken-back change to do again.
    bool canRedo() const { return !m_redo.empty(); }
    // Takes back the last change.
    void undo();
    // Does the last taken-back change again.
    void redo();

private:
    // Takes `next` if it checks out (undo keeps the old one): "" or the error.
    std::string commit(const nlohmann::json& next);
    nlohmann::json m_spec;
    std::string m_name;
    std::vector<nlohmann::json> m_undo, m_redo;
    bool m_dirty = false;
    uint64_t m_revision = 0;
};

} // namespace khy::editor
