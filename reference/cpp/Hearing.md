# khy/Hearing.h

Credit: see khy/ai/Perception.h.

- `enum class PortalState : unsigned char`: How a door or window lets sound through: open, closed, a window or sealed.
- `const char* toString(PortalState state)`: The state's name.
- `[[nodiscard]] bool parsePortalState(const std::string& name, PortalState& out)`: Finds a state from its name; false when unknown.
- `struct Zone`: A box of space, such as a room, that sound stays in.
- `struct Portal`: A link between two zones, such as a door, and where it is.
- `struct Listener`: Someone who may hear: an id and a place.
- `static float thresholdFor(float radius)`: The listening area: a 60 dB sound (a voice) is just heard this far away in the open.
- `struct Heard`: What a listener heard: how loud, how far over the threshold and where it seems to come from.
- `class World`: The world of zones and portals, and how loud a noise gets to each listener.
- `int addZone(Zone zone)`: Adds a zone; returns its number.
- `int addPortal(Portal portal)`: Adds a portal; returns its number.
- `void setState(int portal, PortalState state)`: Opens or closes a portal.
- `const std::vector<Zone>& zones() const`: The zones.
- `const std::vector<Portal>& portals() const`: The portals.
- `int zoneAt(const glm::vec3& pos) const`: The zone holding pos (the smallest box; -1 none).
- `void clear()`: 
- `std::vector<Heard> noise(const glm::vec3& pos, float loudness, const std::vector<Listener>& listeners, const std::function<float(const glm::vec3& from, const glm::vec3& to)>& through = {}) const`: Everyone who hears a noise of `loudness` dB at 1 m at `pos`, loudest first.
- `static World fromGrid(const std::vector<std::string>& rows, float cell, const std::function<bool(char glyph, PortalState& state)>& portalOf)`: Zones and portals from a glyph grid as khy/Gen.h writes it ('#' rock; cells centred on the origin, `cell` metres, rows along +z): one zone per open run between portal cells (each a box round its cells), one portal per cell `portalOf` returns true for (with its state).
- `glm::vec3 cellPos(int x, int y) const`: as Layout::cellPos
- `struct Alert`: How aware one listener is.
- `enum class State : unsigned char`: How alert someone is: calm, curious or alerted.
- `Alert::State update(Alert& alert, const Heard* heard, float dt)`: Adds what was heard (nullptr: nothing this step) and ages it by dt. Returns the state.
- `const char* toString(Alert::State state)`: "calm", "curious" or "alerted"
- `void bindLua(ScriptVM& vm, std::function<float(const glm::vec3& from, const glm::vec3& to)> through)`: hearing.* and door.* for Lua (docs/api/lua/hearing.yaml, door.yaml). `through` (may be empty) is the sound engine's straight transmission (AudioModule::soundPath), for the direct path.
