# khy/ProcessRun.h

Runs a GPMN diagram (docs/plans/gpmn.md section 5): the player's progress is tokens that move along the edges. Events wait for something to happen, steps do something and move on, gateways split and join, an Act runs its own small diagram, and a failure sends tokens down a Recover edge.

- `class ProcessHost`: What a step does in the game. The engine's own host (209e) calls the Lua bindings; tests give their own.
- `virtual bool step(const ProcessNode& node, std::string* error)`: Runs a Do, Generate, Camera, Rule or Table step. False (with `error`) when it failed: the token then takes the step's Recover path for "error".
- `struct ProcessEvent`: What happened in the run, in order (the live view and the `process.*` hooks read these).
- `enum class Kind : uint8_t`: What kind of thing happened.
- `class ProcessRun`: Plays a game process diagram (docs/plans/gpmn.md): tokens move from the Start along the edges as steps finish.
- `void setHost(ProcessHost* host)`: who carries out the steps (null: nobody, for tests)
- `[[nodiscard]] bool start()`: Puts the first token on the Start. False when the diagram has none, or it is running already.
- `void update(double dt)`: Time passes (timers).
- `void signal(const std::string& kind, const std::string& key, double amount = 1.0, double total = 0.0)`: Something happened in the game: `kind` is an event kind ("area", "collect", "defeat", "destroy", "message"), `key` what it is about (the zone, the item, the group, the set, the message name), `amount` how many. For "destroy" with a percent goal, `total` is the size of the set.
- `void fail(const std::string& on)`: The player failed ("die", "timeout" or "error"): tokens on steps that have a matching Recover edge take it; if none does, the game is lost.
- `void needsDone(const std::string& nodeId)`: A Needs group's goal was reached (the engine checked it against its dependency graph).
- `Facts& facts()`: Facts the Either, Any and Loop conditions read ("score >= 10"); the host sets them.
- `const Facts& facts() const`: the same, read-only
- `bool running() const`: started and not yet won or lost
- `const std::string& outcome() const`: "" while it runs, then "win" or "lose".
- `std::vector<std::string> tokens() const`: Where the tokens are, as node ids (the live view).
- `const std::vector<std::string>& path() const`: The nodes the tokens have been on, in the order they were first entered (the path travelled).
- `std::vector<ProcessEvent> takeEvents()`: What happened since the last call, in order; the list starts empty again.
- `nlohmann::json saveState() const`: The state as JSON, and back: tokens, counters, waits, facts, outcome.
- `[[nodiscard]] bool loadState(const nlohmann::json& state, std::string* error = nullptr)`: false (and why, in `error`) when it is not a saved state of this diagram
