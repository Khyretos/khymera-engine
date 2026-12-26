# khy/ScriptZones.h

ScriptZones: the zone.* Lua API over khy::ZoneSet (docs/ZONES.md): trigger areas with onEnter / onLeave / inside callbacks and the ZoneEnter / ZoneLeave hooks. The script runtime hands it where the player, the physics bodies and the crowd's agents are each frame (update); what happened is told to the scripts right then.

- `class ScriptZones`: The zone.* Lua functions and the trigger areas the scripts and the editor made (docs/ZONES.md).
- `void bind(ScriptVM& vm)`: Adds the zone.* functions to a script.
- `void setEdits(ZoneEdits edits)`: The project's zone edits (zones.json): zones the editor made are added now, and a script's zone by that name takes its place and size from them.
- `const ZoneEdits& edits() const`: the editor's zones and changes, as zones.json keeps them
- `void tracked(ScriptVM& vm, std::vector<ZoneSubject>& out)`: Things a script reports itself (zone.track): their positions are asked for, by a Lua function, each frame.
- `size_t trackedCount() const`: how many things zone.track follows
- `void update(float dt, ScriptVM& vm, std::span<const ZoneSubject> subjects)`: One frame: where the things are. Tells the scripts what happened.
- `std::function<void(int zone, const std::string& name, ZoneEvent::Type type, const std::string& kind, uint32_t id)> onEvent`: Told about every Enter and Leave after the scripts were (the wires listen here).
- `void release(const std::string& source)`: Takes away the zones `source` made.
- `ZoneSet& set()`: The zones themselves.
- `const ZoneSet& set() const`: The zones themselves, read only.
- `std::string sourceOf(int id) const`: The script that made zone `id` ("" for one the editor made).
- `int addEditorZone(ZoneDesc desc)`: The editor's: a zone made by the editor (it will be saved), and a change to any zone.
- `bool changeZone(int id, const ZoneDesc& desc)`: Changes zone `id` (kept in the edits: the editor's own by order, a named one in `changed`); false when there is none.
- `bool removeZone(int id)`: Removes zone `id` and its callbacks (an editor zone leaves the edits too); false when there is none.
- `struct State`: What the editor can change: its own zones and changes, and where the scripts' zones are. The editor's undo step keeps one from before and one from after (R53).
- `State state() const`: as it is now
- `void put(const State& to, const State& from)`: Makes `to` true again, given that `from` is how it is: only what differs between the two is touched, so a zone a script moved since stays where it is.
- `int addOwnedZone(ZoneDesc desc, const std::string& source)`: A zone made for something else (a thing's zone part): never saved in zones.json, goes when removeOwnedZone says.
- `bool removeOwnedZone(int id)`: removes an addOwnedZone zone; false when there is none
- `uint64_t entered(int id) const`: What a zone has done: how many times something entered it.
