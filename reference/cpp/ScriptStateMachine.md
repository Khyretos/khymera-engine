# khy/ScriptStateMachine.h

Credit: hierarchical states, parallel (orthogonal) regions and history are D. Harel 1987, "Statecharts: a visual formalism for complex systems" (Science of Computer Programming 8(3), doi:10.1016/0167-6423(87)90035-9); the behaviour tree conditions and blackboard are M. Colledanchise and P. Ogren 2018, "Behavior Trees in Robotics and AI: An Introduction" (arXiv:1709.00084). Idea only, nothing copied. ScriptStateMachine: the state machines Lua scripts and node graphs run with fsm.* (docs/STATE_MACHINES.md).

- `class ScriptStateMachine`: enter(m, state) and exit(m, state) run as the machine goes in and out of a state, update(m, dt) every step it is active; a `when` function(m) returns true to let its transition fire. Machines step on their own every frame (auto = false in the options to step one yourself with fsm.update). A machine with a model plays each state's anim on it. Every change of state runs the StateChanged hook ({machine, state, from, thing}), which is how node graphs follow a machine. Machines live as long as the script that made them.
- `void bind(ScriptVM& vm)`: Adds the fsm table (fsm.new, send, go, update ...) to `vm`.
- `void release(const std::string& source)`: Frees the machines, definitions and functions `source` made.
- `void update(float dt)`: Steps every auto machine (ScriptModule::update, once per frame), and twice a second looks whether a saved machine's file changed (the editor saved it): its machines then go on with the new one, in the same state.
- `std::function<void(uint64_t model, const fsm::State& state, const fsm::AnimLayerSpec* layer)> playAnimation`: How a state's anim reaches the model (ScriptModule wires ModelModule): model instance, the state (anim, loop, speed, fade), and the layer it plays on (G158): null in a machine with no layers (plain clips); else its Definition::layerState's AnimLayerSpec, or layer 0's for a state under none. In a layered machine a leaf with no anim on a layer above 0 is passed too (its layer fades out: Arms "Empty").
- `std::function<int(const std::string& name, std::string& error)> startBehaviour`: How a state's behaviour tree runs (G158, ScriptModule wires ScriptBehavior): start makes a tree of the bt.define'd name (0 with `error`), tick runs it once (false with `error` when a leaf failed), stop frees it.
- `std::function<bool(int tree, float dt, std::string& error)> tickBehaviour`: 
- `std::function<void(int tree)> stopBehaviour`: 
- `size_t machineCount() const`: How many machines there are.
- `fsm::StateMachine* machine(int id)`: A machine by id, or null.
- `struct MachineInfo`: Tools (the editor's State Machine panel): every machine scripts made, by id. `definition` is the fsm.define name ("" for an inline table).
- `std::vector<MachineInfo> machines() const`: A summary of every machine.
- `bool send(int id, const std::string& event, bool* taken = nullptr, std::string* error = nullptr)`: From outside Lua (the editor), as fsm.send / fsm.go from a script: the machine's Lua functions run and StateChanged fires. False (with why) when there is no such machine or state, or a Lua function failed; send's `taken` says whether a transition listened.
- `bool go(int id, const std::string& state, std::string* error = nullptr)`: jumps straight to `state`
