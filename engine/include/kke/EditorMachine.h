#pragma once
// EditorMachine: the editor's State Machine panel without the drawing
// (docs/EDITOR.md "The State Machine panel"). A kke::fsm definition laid out
// as nested boxes (a compound state holds its children in a grid, a
// parallel state its regions side by side), its transitions as arrows
// between them with a label each, and what to light up from a live
// machine. No ImGui here, so it is tested by itself
// (tests/test_editor_machine.cpp).
#include "kke/StateMachine.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace kke::editor {

// A box of a state on the canvas: its place and size.
struct StateBox {
    fsm::StateId state = fsm::kNoState;
    glm::vec2 pos{ 0.0f }, size{ 0.0f }; // canvas units, top left
    float header = 0.0f;                 // compound and parallel: the title band's height (0 for leaves and the root)
    // True when the point is in the box.
    bool contains(glm::vec2 p) const { return p.x >= pos.x && p.y >= pos.y && p.x <= pos.x + size.x && p.y <= pos.y + size.y; }
    // The centre of the box.
    glm::vec2 centre() const { return pos + size * 0.5f; }
};

// Where the state boxes are on the canvas.
struct MachineLayout {
    std::vector<StateBox> boxes; // index = StateId (0, the root, holds everything)
    glm::vec2 size{ 0.0f };
    float line = 16.0f;          // the text line it was laid out for
    // The box of a state, or null.
    const StateBox* box(fsm::StateId s) const { return s >= 0 && size_t(s) < boxes.size() ? &boxes[size_t(s)] : nullptr; }
};

// `textWidth` measures a name at the panel's font; `line` is a text line's height.
MachineLayout layoutMachine(const fsm::Definition& def, const std::function<float(const std::string&)>& textWidth, float line);

// The deepest state whose box holds `p` (the root when only it does; kNoState outside).
fsm::StateId stateAt(const MachineLayout& layout, const fsm::Definition& def, glm::vec2 p);

// An arrow for a transition: its shape and points.
struct MachineArrow {
    // How the arrow is drawn: a line, a loop on one box and so on.
    enum class Shape : uint8_t {
        Line,     // between two boxes (or into a child from its parent's band)
        Self,     // back into the same state: a loop on its corner
        Pop,      // Go back (no target): a short arrow out of its right side
        Anywhere, // from "*" (any state): a short arrow into the target from above
    };
    int transition = -1;
    Shape shape = Shape::Line;
    glm::vec2 a{ 0.0f }, b{ 0.0f }; // start and end, on the boxes' edges
    glm::vec2 label{ 0.0f };        // where its label sits
    glm::vec2 bend{ 0.0f };         // a Line that would cross another box curves: not 0 then (see bendControl)
};
// Works out the arrows for a machine's transitions.
std::vector<MachineArrow> machineArrows(const fsm::Definition& def, const MachineLayout& layout);

// What a transition waits for, in words: "see", "after 1.5 s", "when playerNear",
// "hp < 3", "stun if armed". Push and Pop add nothing here (the arrow's look says it).
std::string transitionLabel(const fsm::Definition& def, const fsm::Transition& t);
// Its kind for colour: 0 an event, 1 a condition (when / a blackboard test), 2 time only.
int transitionKind(const fsm::Transition& t);

// The transitions that most likely just fired, from which states were active
// before and after (per state, StateMachine::isActive): from a state active
// before to one that is newly active (a Pop: from one that is no longer active).
std::vector<int> transitionsTaken(const fsm::Definition& def, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after);

// The point where the segment from `inside` (in the box) to `outside` leaves the box.
glm::vec2 boxExit(const StateBox& box, glm::vec2 inside, glm::vec2 outside);
// A Self arrow is drawn as the cubic curve a, c1, c2, b.
void selfLoopControls(const MachineArrow& arrow, glm::vec2& c1, glm::vec2& c2);
// A bent Line is drawn as the quadratic curve a, bendControl(arrow), b (its label at the curve's middle).
glm::vec2 bendControl(const MachineArrow& arrow);
// Distance from p to the arrow's drawn path (a straight line, or the loop).
float arrowDistance(const MachineArrow& arrow, glm::vec2 p);

} // namespace kke::editor
