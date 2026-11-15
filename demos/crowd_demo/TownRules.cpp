#include "TownRules.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include <array>
#include <fstream>
#include <sstream>

namespace kke_crowd {

namespace {

using nlohmann::json;

constexpr std::array<RoomKind, 8> kKinds{ { RoomKind::Hall, RoomKind::Living, RoomKind::Kitchen, RoomKind::Bedroom, RoomKind::Bath, RoomKind::Landing,
                                            RoomKind::Stair, RoomKind::Shop } };
const char* kindKey(RoomKind k) {
    switch (k) {
    case RoomKind::Hall: return "hall";
    case RoomKind::Living: return "living";
    case RoomKind::Kitchen: return "kitchen";
    case RoomKind::Bedroom: return "bedroom";
    case RoomKind::Bath: return "bath";
    case RoomKind::Landing: return "landing";
    case RoomKind::Stair: return "stair";
    case RoomKind::Shop: return "shop";
    default: return "?";
    }
}

FurnitureRule item(const char* model, glm::vec2 size, bool tall, float front, float minScale = 1.0f) { return { model, size, tall, front, minScale }; }

TownRules makeDefaults() {
    TownRules r;
    // Footprints measured on soucouyant with kke_model_info (2026-11-15, showcase/3d-gameplay/task156c/
    // sizes.md): the beds, couch, bookshelf, counters, oven, bath, toilet and basin; the others estimated.
    // POLYGON Town's (packs that share a name are named). Synty's beds and bath are about a fifth over
    // life size, so they may shrink to fit a small room.
    std::vector<RoomRule>& rooms = r.interiors.rooms;
    {
        RoomRule bed;
        bed.kind = RoomKind::Bedroom;
        bed.rug = true;
        bed.items = { item("POLYGON_Town/SM_Prop_Bed_Double_01", { 2.10f, 2.60f }, false, 0.6f, 0.8f), item("SM_Prop_BedsideTable_01", { 0.5f, 0.45f }, false, 0.0f),
                      item("SM_Prop_Wardrobe_01", { 1.1f, 0.8f }, true, 0.7f), item("SM_Prop_Dresser_01", { 1.0f, 0.5f }, false, 0.6f),
                      item("SM_Prop_PotPlant_01", { 0.5f, 0.5f }, false, 0.0f) };
        bed.smallItems = { item("POLYGON_Town/SM_Prop_Bed_Single_01", { 1.70f, 2.70f }, false, 0.5f, 0.8f), item("SM_Prop_BedsideTable_01", { 0.5f, 0.45f }, false, 0.0f),
                           item("SM_Prop_Dresser_01", { 1.0f, 0.5f }, false, 0.6f) };
        rooms.push_back(bed);
    }
    {
        RoomRule living;
        living.kind = RoomKind::Living;
        living.rug = true;
        living.items = { item("SM_Prop_Couch_01", { 1.82f, 1.12f }, false, 1.0f, 0.85f), item("SM_Prop_Bookshelf_01", { 1.16f, 0.38f }, true, 0.6f),
                         item("SM_Prop_LampStanding_01", { 0.4f, 0.4f }, false, 0.0f), item("SM_Prop_PotPlant_02", { 0.5f, 0.5f }, false, 0.0f),
                         item("SM_Prop_Drawers_01", { 0.9f, 0.45f }, false, 0.6f) };
        rooms.push_back(living);
    }
    {
        RoomRule kitchen;
        kitchen.kind = RoomKind::Kitchen;
        kitchen.items = { item("SM_Prop_Kitchen_CounterSink_01", { 1.0f, 1.03f }, false, 0.8f), item("POLYGON_Town/SM_Prop_Oven_01", { 1.0f, 1.12f }, false, 0.8f, 0.85f),
                          item("SM_Prop_Kitchen_Counter_01", { 1.0f, 1.03f }, false, 0.8f), item("SM_Prop_Kitchen_Fridge_01", { 0.9f, 0.9f }, true, 0.8f),
                          item("SM_Prop_Kitchen_Counter_02", { 1.0f, 1.03f }, false, 0.8f) };
        rooms.push_back(kitchen);
    }
    {
        RoomRule bath;
        bath.kind = RoomKind::Bath;
        bath.items = { item("POLYGON_Town/SM_Prop_Bath_01", { 2.50f, 1.30f }, false, 0.5f, 0.75f), item("POLYGON_Town/SM_Prop_Toilet_01", { 0.50f, 0.86f }, false, 0.5f),
                       item("POLYGON_Town/SM_Prop_BathroomSink_01", { 0.78f, 0.60f }, false, 0.5f) };
        rooms.push_back(bath);
    }
    for (const RoomKind k : { RoomKind::Hall, RoomKind::Landing }) {
        RoomRule hall;
        hall.kind = k;
        hall.items = { item("SM_Prop_PotPlant_03", { 0.5f, 0.5f }, false, 0.0f) };
        rooms.push_back(hall);
    }
    return r;
}

// Floats written as a person would (0.64, not 0.6399999856948853): six significant digits.
void tidyNumbers(json& j) {
    if (j.is_number_float()) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.6g", j.get<double>());
        j = std::strtod(text, nullptr);
    } else if (j.is_structured()) {
        for (json& x : j) tidyNumbers(x);
    }
}

json itemJson(const FurnitureRule& f) {
    return json{ { "model", f.model }, { "size", { f.size.x, f.size.y } }, { "tall", f.tall }, { "front", f.front }, { "min_scale", f.minScale } };
}

// Reads `j` into `out`, failing on a key it doesn't know (a typo must not pass silently).
struct Reader {
    std::string error;
    bool known(const json& j, std::initializer_list<const char*> keys, const std::string& where) {
        if (!j.is_object()) {
            error = where + ": not an object";
            return false;
        }
        for (auto it = j.begin(); it != j.end(); ++it) {
            bool ok = false;
            for (const char* k : keys) ok = ok || it.key() == k;
            if (!ok) {
                error = where + ": unknown key \"" + it.key() + "\"";
                return false;
            }
        }
        return true;
    }
    template <typename T> void get(const json& j, const char* key, T& v) {
        if (j.contains(key)) v = j.at(key).get<T>();
    }
    bool item(const json& j, FurnitureRule& f, const std::string& where) {
        if (!known(j, { "model", "size", "tall", "front", "min_scale" }, where)) return false;
        get(j, "model", f.model);
        if (j.contains("size")) {
            const json& s = j.at("size");
            if (!s.is_array() || s.size() != 2) {
                error = where + ": size is [width, depth]";
                return false;
            }
            f.size = { s[0].get<float>(), s[1].get<float>() };
        }
        get(j, "tall", f.tall);
        get(j, "front", f.front);
        get(j, "min_scale", f.minScale);
        return true;
    }
};

} // namespace

const RoomRule* InteriorRules::room(RoomKind kind) const {
    for (const RoomRule& r : rooms)
        if (r.kind == kind) return &r;
    return nullptr;
}

const TownRules& defaultTownRules() {
    static const TownRules rules = makeDefaults();
    return rules;
}

std::string townRulesJson(const TownRules& r) {
    json j;
    j["city"] = { { "density_radius", r.city.densityRadius }, { "courtyard_tree", r.city.courtyardTree }, { "lamp_budget", r.city.lampBudget } };
    j["shops"] = { { "corner_three_chance", r.shops.cornerThreeChance }, { "base_storeys", r.shops.baseStoreys },  { "density_storeys", r.shops.densityStoreys },
                   { "storey_jitter", r.shops.storeyJitter },            { "corner_extra", r.shops.cornerExtra },  { "min_storeys", r.shops.minStoreys },
                   { "max_storeys", r.shops.maxStoreys },                { "setback_from", r.shops.setbackFrom }, { "setback_min_depth", r.shops.setbackMinDepth } };
    j["apartments"] = { { "core_min_frontage", r.flats.coreMinFrontage }, { "core_min_storeys", r.flats.coreMinStoreys }, { "core_at_end_chance", r.flats.coreAtEndChance } };
    j["houses"] = { { "wide_chance", r.houses.wideChance },
                    { "two_storeys_narrow", r.houses.twoStoreysNarrow },
                    { "two_storeys_wide", r.houses.twoStoreysWide },
                    { "stair_behind_door", r.houses.stairBehindDoor } };
    json rooms = json::object();
    for (const RoomRule& room : r.interiors.rooms) {
        json items = json::array(), small = json::array();
        for (const FurnitureRule& f : room.items) items.push_back(itemJson(f));
        for (const FurnitureRule& f : room.smallItems) small.push_back(itemJson(f));
        json o{ { "items", items }, { "rug", room.rug } };
        if (!small.empty()) o["small_room_items"] = small;
        rooms[kindKey(room.kind)] = o;
    }
    j["interiors"] = { { "wall_gap", r.interiors.wallGap },    { "piece_gap", r.interiors.pieceGap },     { "door_along", r.interiors.doorAlong },
                       { "door_depth", r.interiors.doorDepth }, { "shrink_step", r.interiors.shrinkStep }, { "rooms", rooms } };
    tidyNumbers(j);
    return j.dump(2) + "\n";
}

bool townRulesFromJson(const std::string& text, TownRules& out, std::string* error) {
    Reader rd;
    TownRules r = defaultTownRules();
    try {
        const json j = json::parse(text);
        if (!rd.known(j, { "city", "shops", "apartments", "houses", "interiors" }, "rules")) throw std::runtime_error(rd.error);
        if (j.contains("city")) {
            const json& c = j["city"];
            if (!rd.known(c, { "density_radius", "courtyard_tree", "lamp_budget" }, "city")) throw std::runtime_error(rd.error);
            rd.get(c, "density_radius", r.city.densityRadius);
            rd.get(c, "courtyard_tree", r.city.courtyardTree);
            rd.get(c, "lamp_budget", r.city.lampBudget);
        }
        if (j.contains("shops")) {
            const json& c = j["shops"];
            if (!rd.known(c, { "corner_three_chance", "base_storeys", "density_storeys", "storey_jitter", "corner_extra", "min_storeys", "max_storeys", "setback_from", "setback_min_depth" }, "shops"))
                throw std::runtime_error(rd.error);
            rd.get(c, "corner_three_chance", r.shops.cornerThreeChance);
            rd.get(c, "base_storeys", r.shops.baseStoreys);
            rd.get(c, "density_storeys", r.shops.densityStoreys);
            rd.get(c, "storey_jitter", r.shops.storeyJitter);
            rd.get(c, "corner_extra", r.shops.cornerExtra);
            rd.get(c, "min_storeys", r.shops.minStoreys);
            rd.get(c, "max_storeys", r.shops.maxStoreys);
            rd.get(c, "setback_from", r.shops.setbackFrom);
            rd.get(c, "setback_min_depth", r.shops.setbackMinDepth);
        }
        if (j.contains("apartments")) {
            const json& c = j["apartments"];
            if (!rd.known(c, { "core_min_frontage", "core_min_storeys", "core_at_end_chance" }, "apartments")) throw std::runtime_error(rd.error);
            rd.get(c, "core_min_frontage", r.flats.coreMinFrontage);
            rd.get(c, "core_min_storeys", r.flats.coreMinStoreys);
            rd.get(c, "core_at_end_chance", r.flats.coreAtEndChance);
        }
        if (j.contains("houses")) {
            const json& c = j["houses"];
            if (!rd.known(c, { "wide_chance", "two_storeys_narrow", "two_storeys_wide", "stair_behind_door" }, "houses")) throw std::runtime_error(rd.error);
            rd.get(c, "wide_chance", r.houses.wideChance);
            rd.get(c, "two_storeys_narrow", r.houses.twoStoreysNarrow);
            rd.get(c, "two_storeys_wide", r.houses.twoStoreysWide);
            rd.get(c, "stair_behind_door", r.houses.stairBehindDoor);
        }
        if (j.contains("interiors")) {
            const json& c = j["interiors"];
            if (!rd.known(c, { "wall_gap", "piece_gap", "door_along", "door_depth", "shrink_step", "rooms" }, "interiors")) throw std::runtime_error(rd.error);
            rd.get(c, "wall_gap", r.interiors.wallGap);
            rd.get(c, "piece_gap", r.interiors.pieceGap);
            rd.get(c, "door_along", r.interiors.doorAlong);
            rd.get(c, "door_depth", r.interiors.doorDepth);
            rd.get(c, "shrink_step", r.interiors.shrinkStep);
            if (c.contains("rooms")) {
                r.interiors.rooms.clear();
                const json& rooms = c["rooms"];
                if (!rooms.is_object()) throw std::runtime_error("interiors.rooms: not an object");
                for (auto it = rooms.begin(); it != rooms.end(); ++it) {
                    RoomRule room;
                    bool found = false;
                    for (const RoomKind k : kKinds)
                        if (it.key() == kindKey(k)) {
                            room.kind = k;
                            found = true;
                        }
                    if (!found) throw std::runtime_error("interiors.rooms: unknown room kind \"" + it.key() + "\"");
                    const std::string where = "interiors.rooms." + it.key();
                    if (!rd.known(it.value(), { "items", "small_room_items", "rug" }, where)) throw std::runtime_error(rd.error);
                    rd.get(it.value(), "rug", room.rug);
                    for (const char* list : { "items", "small_room_items" }) {
                        if (!it.value().contains(list)) continue;
                        for (const json& f : it.value()[list]) {
                            FurnitureRule fr;
                            if (!rd.item(f, fr, where + "." + list)) throw std::runtime_error(rd.error);
                            (std::string(list) == "items" ? room.items : room.smallItems).push_back(fr);
                        }
                    }
                    r.interiors.rooms.push_back(room);
                }
            }
        }
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
    out = r;
    return true;
}

bool loadTownRules(const std::string& path, TownRules& out, std::string* error) {
    std::ifstream f(path);
    if (!f) {
        if (error) *error = path + ": can't be read";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return townRulesFromJson(ss.str(), out, error);
}

} // namespace kke_crowd
