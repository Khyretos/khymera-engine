#pragma once

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace khy {

// A game's vehicles as data (G942, 19 Dec 2026, moved out of Chaos Buddies): <game>/data/vehicles.json, a list of
// entries, one per kind of vehicle. The engine reads four fields of an entry and leaves the rest to the game (a price,
// a load, a catalogue line):
//
//   [
//     { "kind": "pickup_truck", "label": "Pickup truck",
//       "model": "POLYGON_Construction/SK_Veh_Pickup_01", "standin": "models/pickup_standin.obj",
//       "vehicle": { "mass": 1800, "torque": 950, "bed": 2.2, "arcadeGrip": 12 },
//       "cost": 3 }
//   ]
//
// kind: its name (scripts spawn it by that, vehicle.spawnKind); label: what players read (else the kind); model: the
// model it is made from; standin: the model used when the model's pack isn't installed; vehicle: vehicle.spawn's
// options (docs/api/lua/vehicle.yaml). The editor's Game data panel edits the file; ScriptModule reads it again when
// it changes on disk. Pure data: spawning is ScriptModule's (vehicle.spawnKind).

// One kind of vehicle as read.
struct VehicleKind {
    std::string kind;    // its name
    std::string label;   // what players read ("" in the file: the kind)
    std::string model;   // the model it is made from ("": none, only a stand-in)
    std::string standin; // the model when `model` can't be loaded ("": none)
    nlohmann::json options = nlohmann::json::object(); // vehicle.spawn's options ("//" notes left out)
    nlohmann::json entry = nlohmann::json::object();   // the whole entry as written, the game's own fields too
};

// The kinds as read.
class VehicleKinds {
public:
    // Reads a data/vehicles.json document (a list). False (with why) leaves what was read before as it was. Options
    // vehicle.spawn doesn't know go into `warnings` (a typo), and the entry is still read.
    bool load(const nlohmann::json& doc, std::string* why = nullptr, std::vector<std::string>* warnings = nullptr);
    // Nothing read.
    void clear() { m_kinds.clear(); }
    // A kind by name, or null.
    const VehicleKind* find(const std::string& kind) const;
    // Every kind, in the file's order.
    const std::vector<VehicleKind>& all() const { return m_kinds; }
    // Whether vehicle.spawn reads an option of this name (yaw, mass, bed, ...).
    static bool spawnOption(const std::string& name);

private:
    std::vector<VehicleKind> m_kinds;
};

} // namespace khy
