#include "khy/VehicleKinds.h"
#include "khy/JsonRead.h"

#include <algorithm>
#include <iterator>

namespace khy {

namespace {

bool kindNote(const std::string& key) { return key.rfind("//", 0) == 0; }

// The text field `key` of `e`: "" when it isn't there; false when it is there but not text.
bool kindText(const nlohmann::json& e, const char* key, std::string& out) {
    const auto it = e.find(key);
    if (it == e.end() || it->is_null()) return true;
    if (!it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

} // namespace

bool VehicleKinds::spawnOption(const std::string& name) {
    // What vehicle.spawn reads from its options table (engine/src/modules/ScriptVehicles.cpp).
    static const char* const kOptions[] = { "yaw",      "mass",     "torque",   "rpm",       "steer",        "grip",    "shift",   "gear",
                                            "arcadeGrip", "lean",   "arcade",   "fallOnlyOver", "leanRate",  "seat",    "bed",     "bedFloor",
                                            "bedWall",  "bedWidth", "bedColor", "bedRim",    "bedSkirt",     "ramp",    "tray",    "scale",
                                            "trailer",  "hide",     "alpha",    "glass",     "tracks",       "seeThrough", "mayFall" };
    return std::find(std::begin(kOptions), std::end(kOptions), name) != std::end(kOptions);
}

bool VehicleKinds::load(const nlohmann::json& doc, std::string* why, std::vector<std::string>* warnings) try {
    auto fail = [&](const std::string& reason) {
        if (why) *why = reason;
        return false;
    };
    if (!doc.is_array()) return fail("vehicles.json must be a list of vehicles");
    std::vector<VehicleKind> kinds;
    for (size_t i = 0; i < doc.size(); ++i) {
        const nlohmann::json& e = doc[i];
        const std::string where = "vehicle " + std::to_string(i + 1);
        if (!e.is_object()) return fail(where + " must be a table");
        VehicleKind k;
        if (!kindText(e, "kind", k.kind)) return fail(where + ": \"kind\" must be text");
        if (k.kind.empty() && !kindText(e, "id", k.kind)) return fail(where + ": \"id\" must be text");
        if (k.kind.empty()) return fail(where + " has no \"kind\" (its name)");
        if (std::any_of(kinds.begin(), kinds.end(), [&](const VehicleKind& o) { return o.kind == k.kind; }))
            return fail(where + ": a second \"" + k.kind + "\"");
        if (!kindText(e, "label", k.label)) return fail(k.kind + ": \"label\" must be text");
        if (!kindText(e, "model", k.model)) return fail(k.kind + ": \"model\" must be text");
        if (!kindText(e, "standin", k.standin)) return fail(k.kind + ": \"standin\" must be text");
        if (const auto o = e.find("vehicle"); o != e.end() && !o->is_null()) {
            if (!o->is_object()) return fail(k.kind + ": \"vehicle\" must be a table of vehicle.spawn options");
            for (const auto& [name, value] : o->items()) {
                if (kindNote(name)) continue;
                if (!spawnOption(name) && warnings) warnings->push_back(k.kind + ": vehicle." + name + " is not a vehicle.spawn option");
                k.options[name] = value;
            }
        }
        k.entry = e;
        kinds.push_back(std::move(k));
    }
    m_kinds = std::move(kinds);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

const VehicleKind* VehicleKinds::find(const std::string& kind) const {
    const auto it = std::find_if(m_kinds.begin(), m_kinds.end(), [&](const VehicleKind& k) { return k.kind == kind; });
    return it != m_kinds.end() ? &*it : nullptr;
}

} // namespace khy
