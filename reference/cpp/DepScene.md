# khy/DepScene.h

Game to graph (task 215, docs/DEPENDENCY_GRAPHS.md): the dependency graph of a scene that was made by hand. A designer who placed a key, a door, a button and a trigger zone and wired them has made a puzzle; this reads what they placed and wired, builds the graph khy::dep checks (khy/DepGraph.h), and so tells them whether the level can be finished and what to fix. Then, while the game runs, which steps are done, which can be done now and which wait for something (the token view), and the order a player really took, saved and replayed.

- `struct SceneThing`: A thing in the scene as far as the graph cares: its name and its tags (an interactable's, a zone's "zone", a part's).
- `struct SceneFacts`: What a scene gives: its things and its wires.
- `struct Extracted`: The graph read from a scene, and what could not be read (a plain-words note per thing left out or guessed).
- `Extracted fromScene(const SceneFacts& facts)`: Reads the graph out of a scene's things and wires.
- `enum class Token : uint8_t`: Where a step stands: done, can be done now, or waits for something.
- `const char* toString(Token token)`: The token state's name.
- `std::vector<Token> tokenView(const Graph& graph, const std::set<std::string>& done)`: Per node: done (in `done`), available (not done, everything it needs is), or blocked.
- `std::vector<int> missingNeeds(const Graph& graph, const std::set<std::string>& done, int node)`: The needs of a node that are not met yet (node indices), for "waiting for the red key".
- `struct PlayOrder`: The order a player did the steps in (node ids), saved with the level.
- `nlohmann::json toJson() const`: {"name": ..., "steps": [...]}, the shape saved next to the level.
- `[[nodiscard]] bool fromJson(const nlohmann::json& data, std::string* error = nullptr)`: Reads what toJson wrote; false (with the reason in *error) when the shape is wrong.
- `std::string replay(const Graph& graph, const PlayOrder& order)`: Plays the order through the graph. "" when every step could be done at its turn and the last one is the goal; else the first step that could not, in plain words.
