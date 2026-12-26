# khy/EditorMachine.h

EditorMachine: the editor's State Machine panel without the drawing (docs/EDITOR.md "The State Machine panel"). A khy::fsm definition laid out as nested boxes (a compound state holds its children in a grid, a parallel state its regions side by side), its transitions as arrows between them with a label each, and what to light up from a live machine. No ImGui here, so it is tested by itself (tests/test_editor_machine.cpp).

- `struct StateBox`: A box of a state on the canvas: its place and size.
- `bool contains(glm::vec2 p) const`: True when the point is in the box.
- `glm::vec2 centre() const`: The centre of the box.
- `struct MachineLayout`: Where the state boxes are on the canvas.
- `const StateBox* box(fsm::StateId s) const`: The box of a state, or null.
- `MachineLayout layoutMachine(const fsm::Definition& def, const std::function<float(const std::string&)>& textWidth, float line)`: `textWidth` measures a name at the panel's font; `line` is a text line's height.
- `fsm::StateId stateAt(const MachineLayout& layout, const fsm::Definition& def, glm::vec2 p)`: The deepest state whose box holds `p` (the root when only it does; kNoState outside).
- `struct MachineArrow`: An arrow for a transition: its shape and points.
- `enum class Shape : uint8_t`: How the arrow is drawn: a line, a loop on one box and so on.
- `std::vector<MachineArrow> machineArrows(const fsm::Definition& def, const MachineLayout& layout)`: Works out the arrows for a machine's transitions.
- `std::string transitionLabel(const fsm::Definition& def, const fsm::Transition& t)`: What a transition waits for, in words: "see", "after 1.5 s", "when playerNear", "hp < 3", "stun if armed". Push and Pop add nothing here (the arrow's look says it).
- `int transitionKind(const fsm::Transition& t)`: Its kind for colour: 0 an event, 1 a condition (when / a blackboard test), 2 time only.
- `std::vector<int> transitionsTaken(const fsm::Definition& def, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after)`: The transitions that most likely just fired, from which states were active before and after (per state, StateMachine::isActive): from a state active before to one that is newly active (a Pop: from one that is no longer active).
- `glm::vec2 boxExit(const StateBox& box, glm::vec2 inside, glm::vec2 outside)`: The point where the segment from `inside` (in the box) to `outside` leaves the box.
- `void selfLoopControls(const MachineArrow& arrow, glm::vec2& c1, glm::vec2& c2)`: A Self arrow is drawn as the cubic curve a, c1, c2, b.
- `glm::vec2 bendControl(const MachineArrow& arrow)`: A bent Line is drawn as the quadratic curve a, bendControl(arrow), b (its label at the curve's middle).
- `float arrowDistance(const MachineArrow& arrow, glm::vec2 p)`: Distance from p to the arrow's drawn path (a straight line, or the loop).
