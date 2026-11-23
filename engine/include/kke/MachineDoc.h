#pragma once
// MachineDoc: a state machine as a file you edit (task 158-36, docs/EDITOR.md "The State Machine panel").
// The State Machine panel shows machines that are running; this is the other half: a machine saved as JSON
// (kke::fsm::Definition::fromJson's format, usually animation/<name>.fsm.json) that the editor changes
// state by state and transition by transition, checks after every edit and saves. Every edit is validated by
// building the machine; one that would make it invalid is refused with the reason and changes nothing.
// No ImGui here, so it is tested by itself (tests/test_machine_doc.cpp).
#include "kke/StateMachine.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke::editor {

// An animation state machine being edited in the State Machine panel: its states, transitions and clips, with
// undo/redo, checks and save/load (the flat JSON form fsm::Definition::toJson writes).
class MachineDoc {
public:
    // One state ("Idle") and nothing else: a machine to start from.
    static MachineDoc blank(const std::string& name);
    // Reads and checks a file. The result is in the flat form Definition::toJson writes (transitions listed at the top).
    // False with `error` set ("states[2]: ...") and `out` untouched.
    static bool load(const std::string& path, MachineDoc& out, std::string& error);
    // The same from text already in memory.
    static bool parse(const std::string& text, MachineDoc& out, std::string& error);
    // Writes the machine (indented, ends with a newline). Clears dirty().
    bool save(const std::string& path, std::string& error);

    // The machine as JSON, in the form save() writes.
    const nlohmann::json& spec() const { return m_spec; }
    // The machine as the engine would run it; null with `error` set when the spec does not build.
    std::shared_ptr<fsm::Definition> build(std::string& error) const;
    // Changes since the last save or load.
    bool dirty() const { return m_dirty; }
    // Up by one with every change, so a view knows to rebuild.
    uint64_t revision() const { return m_revision; }
    const std::string& name() const { return m_name; }
    void setName(const std::string& name);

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
    std::string setTransitionEvent(size_t index, const std::string& event);
    std::string removeTransition(size_t index);
    size_t transitionCount() const;

    // Whether there is an edit to take back.
    bool canUndo() const { return !m_undo.empty(); }
    // Whether there is a taken-back edit to do again.
    bool canRedo() const { return !m_redo.empty(); }
    // Takes back the last edit (nothing when there is none).
    void undo();
    // Does the last taken-back edit again (nothing when there is none).
    void redo();

private:
    std::string commit(nlohmann::json next);
    nlohmann::json m_spec;
    std::string m_name;
    std::vector<nlohmann::json> m_undo, m_redo;
    bool m_dirty = false;
    uint64_t m_revision = 0;
};

} // namespace kke::editor
