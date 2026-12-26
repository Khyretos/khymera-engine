# khy/Process.h

Game Process Model Notation (task 209, docs/plans/gpmn.md): a small, checked diagram of how a game goes from start to finish. A token (the player's progress) moves along edges; events wait for something to happen, steps do something, gateways split and join paths, a Recover edge says where to go when a step fails.

- `enum class ProcessKind : uint8_t`: What a node is. The names in files are lower case (kindName).
- `const char* kindName(ProcessKind k)`: The kind's name as the file writes it ("start", "timer", "either", ...).
- `bool kindFromName(const std::string& name, ProcessKind& out)`: The kind a name in the file stands for; false for a name that is none.
- `bool isEnd(ProcessKind k)`: Win, Lose
- `bool isEvent(ProcessKind k)`: waits for something to happen (Start excluded: it only begins)
- `bool isGateway(ProcessKind k)`: Either, All, Any, First
- `std::vector<std::string> requiredSettings(ProcessKind k)`: The settings a node of this kind must have ("seconds", "what", ...).
- `struct ProcessNode`: One box of the diagram: its id, its kind and its settings.
- `struct ProcessEdge`: A way from one node to another. A Recover edge is the other way out of a step when it fails.
- `enum class ProcessSeverity : uint8_t`: How bad a problem is.
- `struct ProcessProblem`: One thing the validator found: a stable code, where, and what to do.
- `struct Process`: A whole diagram (docs/plans/gpmn.md): its nodes, the ways between them and where each is drawn.
- `const ProcessNode* find(const std::string& id) const`: the node with that id, or null
- `[[nodiscard]] static bool fromJson(const nlohmann::json& j, Process& out, std::string* error = nullptr)`: Reads the JSON of docs/plans/gpmn.md section 6. False with `error` for something that is not a diagram.
- `nlohmann::json toJson() const`: 
- `std::vector<ProcessProblem> validate(size_t maxStates = 100000) const`: The checks of docs/plans/gpmn.md section 4. Empty when the diagram is good. `maxStates` bounds the state search; a diagram too big to search is an error, never a pass.
- `bool ok(size_t maxStates = 100000) const`: True when validate() has no error.
