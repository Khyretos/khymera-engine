# khy/Wires.h

Scene wires (task 77, docs/WIRES.md): Hammer's outputs and inputs. A thing in the scene (a trigger zone, a button, a door a script made) has **outputs** it fires ("onEnter", "onPress") and **inputs** it answers to ("open", "enable"). A wire joins one thing's output to another's input, with an optional delay: "when `pad` fires `onEnter`, send `door` the input `open`, after 0.5 s". Wires are data (wires.json), drawn as lines in the editor, and mean the same as the Lua `wire.on(thing, output, function() wire.send(other, input) end)` that Wires::toLua writes.

- `struct Wire`: One wire: when `from` fires `output`, `input` is sent to `to` (after `delay`, once if `once`).
- `struct WireSet`: The wires of a scene, as saved in wires.json.
- `std::string toJson() const`: The set as wires.json text.
- `[[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr)`: Reads wires.json text; false (and `error`) when it is not valid.
- `[[nodiscard]] bool load(const std::string& file, std::string* error = nullptr)`: a missing file is no wires
- `[[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const`: written beside it, then moved over
- `std::string toLua() const`: The Lua these wires mean (wire.on / wire.send), for reading and for pasting into a script.
- `bool empty() const`: no wires
- `struct WireThing`: What a thing offers to wire up.
- `class WireBus`: Routes outputs to inputs along the wires, with delays. The owner of the things tells it what exists and what to do for an input; update() delivers what has waited long enough.
- `std::function<void(const std::string& thing, const std::string& output)> observer`: Told of every output a thing fires, before its wires run (the dependency view's token view, task 215).
- `std::function<bool(const std::string& to, const std::string& input, const std::string& arg, const std::string& from, const std::string& output)> unhandled`: Asked for inputs no thing handles: a script's "Wire" hook, say. Returns whether anything took it.
- `void setWires(WireSet wires)`: Uses these wires from now on.
- `const WireSet& wires() const`: The wires in use.
- `WireSet& edit()`: Wires the editor edits: the set changes and the bus uses it from the next fire.
- `void addThing(WireThing thing, std::map<std::string, Handler> handlers = {})`: Things and what they answer to. Registering a name again replaces it.
- `bool removeThing(const std::string& name)`: and its handlers; false: no such thing
- `void removeFrom(const std::string& source)`: the things a script made
- `const WireThing* thing(const std::string& name) const`: nullptr: no such thing
- `std::vector<std::string> thingNames() const`: every thing, by name
- `void setPosition(const std::string& name, const glm::vec3& at)`: moves a thing's wire end (a zone that moved)
- `int fire(const std::string& thing, const std::string& output, const std::string& arg = {})`: A thing fired an output: every wire from it is sent now or after its delay. How many wires it started.
- `bool send(const std::string& thing, const std::string& input, const std::string& arg = {}, const std::string& from = {}, const std::string& output = {})`: Sends an input to a thing right now (no wire involved). False when nothing took it.
- `void addOwned(const std::string& owner, const std::vector<Wire>& wires)`: Wires that belong to something else (a prefab copy): they work like the scene's but are not in the set the editor edits or saves, and go with `owner` (removeOwned). Returns how many were added.
- `void removeOwned(const std::string& owner)`: the owner's wires go
- `size_t ownedCount() const`: owned wires, of every owner
- `void update(float dt)`: Delivers what is due.
- `uint64_t sent(size_t index) const`: How many times wire `index` has sent its input (the editor shows it), and when it last did (game seconds).
- `double lastSent(size_t index) const`: -1: never
- `double now() const`: game seconds of update() so far
- `size_t pending() const`: wires still waiting out their delay
