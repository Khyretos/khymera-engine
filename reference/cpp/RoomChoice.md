# khy/RoomChoice.h

Rooms that choose on first entry (task 216, docs/DEPENDENCY_GRAPHS.md "Rooms that choose"): the dependency graph (khy/DepGraph.h) of a dungeon may hold slots, placeholders that are not decided yet ("an obstacle here", "a reward here": the non-terminals of Dormans's mission grammar). The first time the player enters a slot's room the resolver picks what goes there from how they have been playing, and keeps only a choice after which the game can still be finished.

- `class PlayerStyle`: How the player has been playing: a load per kind of activity (0 none, 1 all the time, a running average over the last rooms) and their health.
- `void finishRoom(const std::vector<std::string>& tags)`: A room was finished: it was `tags` (for example "fight", "puzzle", "explore"). Every load decays by 30 per cent and each tag in `tags` adds 30 per cent.
- `void setHealth(float health)`: 0 (nearly dead) to 1 (full).
- `float health() const`: The health last set (1 when never).
- `void setLoad(const std::string& tag, float value)`: Sets a load directly (0 to 1), for a game that tracks its own numbers.
- `float load(const std::string& tag) const`: The load for a tag, 0 when never seen.
- `int rooms() const`: How many rooms were finished.
- `nlohmann::json toJson() const`: Health, rooms and every load, for a playtest log.
- `struct Option`: One thing a slot may become.
- `struct Choice`: What happened when a slot resolved.
- `class RoomResolver`: Holds a graph and its unresolved slots.
- `bool addSlot(const std::string& nodeId, const std::string& type, std::vector<Option> options)`: Marks a node as a slot with the options it may become. False when the node is missing or is a slot already. `type` is for people ("obstacle", "reward").
- `Choice enter(const std::string& room, const PlayerStyle& style)`: Resolves the slot of that room (a node's id or its `room` field) the first time; later calls return the same choice with fresh false. A room without a slot returns an empty Choice.
- `const Graph& graph() const`: The graph as it stands now (resolved slots are real nodes).
- `size_t open() const`: Slots still open.
- `nlohmann::json toJson() const`: Every choice so far, as JSON, to save with a playtest.
- `bool baselineOk() const`: True when the graph passed check() on construction.
