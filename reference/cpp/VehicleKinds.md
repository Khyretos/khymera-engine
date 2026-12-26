# khy/VehicleKinds.h

A game's vehicles as data (G942, 19 Dec 2026, moved out of Chaos Buddies): <game>/data/vehicles.json, a list of entries, one per kind of vehicle. The engine reads four fields of an entry and leaves the rest to the game (a price, a load, a catalogue line):

- `struct VehicleKind`: One kind of vehicle as read.
- `class VehicleKinds`: The kinds as read.
- `bool load(const nlohmann::json& doc, std::string* why = nullptr, std::vector<std::string>* warnings = nullptr)`: Reads a data/vehicles.json document (a list). False (with why) leaves what was read before as it was. Options vehicle.spawn doesn't know go into `warnings` (a typo), and the entry is still read.
- `void clear()`: Nothing read.
- `const VehicleKind* find(const std::string& kind) const`: A kind by name, or null.
- `const std::vector<VehicleKind>& all() const`: Every kind, in the file's order.
- `static bool spawnOption(const std::string& name)`: Whether vehicle.spawn reads an option of this name (yaw, mass, bed, ...).
