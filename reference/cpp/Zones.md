# khy/Zones.h

Trigger areas (task 98, docs/ZONES.md): a box, sphere or capsule in the world that tells when something goes in, stays in and comes out, with no per-frame test in a script. Pure geometry and bookkeeping: whoever owns the things (the script runtime: the player, the physics bodies, the crowd's agents) hands the set where they are each frame, so no physics library is behind it and the host of an online game decides the same way for everyone.

- `struct ZoneDesc`: One trigger area: its shape, name, place and size, and which kinds of things it counts.
- `enum class Shape : uint8_t`: The zone's shape.
- `const char* zoneShapeName(ZoneDesc::Shape s)`: "box", "sphere" or "capsule".
- `bool zoneShapeFromName(const std::string& name, ZoneDesc::Shape& out)`: The shape a name means; false for an unknown name.
- `bool zoneContains(const ZoneDesc& z, const glm::vec3& p)`: Is `p` in the zone? On the surface counts as in.
- `bool zoneSweeps(const ZoneDesc& z, const glm::vec3& a, const glm::vec3& b)`: Does the straight step a -> b touch the zone at any point?
- `bool zoneAccepts(const ZoneDesc& z, const std::string& kind)`: Does the zone's `who` filter let this kind in?
- `glm::vec3 zoneHalfExtents(const ZoneDesc& z)`: The zone's corners and the like are not needed by games; the editor draws from these: an axis-aligned box that holds it before the yaw (box: size/2)
- `float zoneReach(const ZoneDesc& z)`: radius of a sphere around its centre that holds all of it
- `struct ZoneSubject`: What a thing in the world is: its kind ("player", "body", "agent", "model"), its id in that kind, and where it is.
- `struct ZoneEvent`: What happened in one frame: a thing (kind, id) came into a zone, stayed or left.
- `enum class Type : uint8_t`: Came in, stayed or left.
- `class ZoneSet`: The trigger areas of a scene and what is inside each, updated once a frame.
- `int add(ZoneDesc desc)`: Adds a zone: its id (from 1), or 0 when kMaxZones are in use.
- `bool remove(int zone)`: Takes a zone away. Things inside it just stop being inside: no Leave.
- `void clear()`: 
- `bool set(int zone, ZoneDesc desc)`: Changes a zone's shape and place. Anything inside that is outside the new one gets a Leave at the next update.
- `const ZoneDesc* get(int zone) const`: nullptr when there is no such zone
- `std::vector<int> ids() const`: oldest first
- `size_t size() const`: 
- `int find(const std::string& name) const`: the first zone with that name, or 0
- `std::vector<ZoneEvent> update(std::span<const ZoneSubject> subjects)`: One frame: where the things are now. Returns what happened, zones oldest first, then Enter before Stay. A thing that was inside a zone and is not in `subjects` is gone: it gets a Leave (pass the sleeping ones you still have: insideKeys() lists everything inside something).
- `size_t insideCount(int zone) const`: How many things are inside the zone.
- `std::vector<std::pair<std::string, uint32_t>> inside(int zone) const`: The things inside the zone (kind, id).
- `bool isInside(int zone, const std::string& kind, uint32_t id) const`: Is this thing inside the zone?
- `std::vector<std::pair<std::string, uint32_t>> insideKeys() const`: Everything that is inside at least one zone (kind, id): keep passing these while they exist.
- `struct ZoneEdits`: What the editor changes about zones, saved as zones.json in the game's folder (docs/ZONES.md): `added` are zones the editor made (they exist with no script), `changed` are new places and sizes for zones a script makes, found by name.
- `std::string toJson() const`: The edits as zones.json text.
- `[[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr)`: Reads zones.json text; false (and `error`) when it is not valid.
- `[[nodiscard]] bool load(const std::string& file, std::string* error = nullptr)`: a missing file is no edits
- `[[nodiscard]] bool save(const std::string& file, std::string* error = nullptr) const`: 
- `bool apply(ZoneDesc& desc) const`: `desc` as the edits say it should be (by name); false when none apply.
- `bool empty() const`: no zone added or changed
