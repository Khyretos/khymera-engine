#include "khy/Isolation.h"
#include "TownRules.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include <array>
#include <fstream>
#include <sstream>
#include <utility>

namespace khy_crowd {

namespace {

using nlohmann::json;

constexpr std::array<RoomKind, 11> kKinds{ { RoomKind::Hall, RoomKind::Living, RoomKind::Kitchen, RoomKind::Bedroom, RoomKind::Bath, RoomKind::Landing,
                                             RoomKind::Stair, RoomKind::Shop, RoomKind::Corridor, RoomKind::Elevator, RoomKind::Office } };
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
    case RoomKind::Corridor: return "corridor";
    case RoomKind::Elevator: return "elevator";
    case RoomKind::Office: return "office";
    default: return "?";
    }
}

FurnitureRule item(const char* model, glm::vec2 size, bool tall, float front, float minScale = 1.0f) { return { model, size, tall, front, minScale }; }
ClutterRule bit(const char* model, glm::vec2 size, ClutterSpot spot, float weight, int max) { return { model, size, spot, weight, max }; }

const char* spotKey(ClutterSpot s) { return s == ClutterSpot::Corner ? "corner" : s == ClutterSpot::Floor ? "floor" : "wall"; }
bool spotFrom(const std::string& k, ClutterSpot& s) {
    if (k == "wall") s = ClutterSpot::Wall;
    else if (k == "corner") s = ClutterSpot::Corner;
    else if (k == "floor") s = ClutterSpot::Floor;
    else return false;
    return true;
}

// Task 156d's dressing of each room kind. The small things' footprints are estimates (the demo logs a
// model whose own size is off by more than 12 cm: "furniture size:").
void dress(RoomRule& room) {
    const std::vector<std::string> art{ "SM_Prop_Art_01", "SM_Prop_Art_02", "SM_Prop_Art_03", "SM_Prop_Art_04", "SM_Prop_Art_05", "SM_Prop_Art_06" };
    switch (room.kind) {
    case RoomKind::Bedroom: room.order = 0; break;
    case RoomKind::Living: room.order = 1; break;
    case RoomKind::Bath: room.order = 2; break;
    case RoomKind::Kitchen: room.order = 3; break;
    case RoomKind::Office: room.order = 4; break;
    default: room.order = 6; break;
    }
    switch (room.kind) {
    case RoomKind::Bedroom:
        room.clutter = { bit("SM_Prop_LaundryBin_01", { 0.45f, 0.30f }, ClutterSpot::Wall, 1.0f, 1), bit("SM_Prop_PotPlant_04", { 0.30f, 0.33f }, ClutterSpot::Corner, 1.0f, 1),
                         bit("SM_Prop_CardboardBox_01", { 0.45f, 0.4f }, ClutterSpot::Wall, 0.4f, 1), bit("SM_Prop_Laundry_Pile_01", { 0.45f, 0.45f }, ClutterSpot::Floor, 0.2f, 1) };
        room.tops = { { "SM_Prop_BedsideTable_01", { "SM_Prop_Lamp_01", "SM_Prop_Lamp_02", "SM_Prop_Book_01" }, 1 },
                      { "SM_Prop_Dresser_01", { "SM_Prop_Candles_01", "SM_Prop_Jar_01", "SM_Prop_Book_Group_01", "SM_Prop_Clock_02" }, 2 } };
        room.art = art;
        room.artCount = 1;
        break;
    case RoomKind::Living:
        room.centre = item("SM_Prop_CoffeeTable_01", { 1.1f, 0.6f }, false, 0.0f);
        room.clutter = { bit("SM_Prop_PotPlant_05", { 0.45f, 0.45f }, ClutterSpot::Corner, 1.0f, 1), bit("SM_Prop_Plant_01", { 0.45f, 0.45f }, ClutterSpot::Corner, 0.7f, 1),
                         bit("SM_Prop_Stereo_Speaker_Tall_01", { 0.20f, 0.15f }, ClutterSpot::Wall, 0.5f, 2), bit("SM_Prop_Heater_01", { 0.45f, 0.3f }, ClutterSpot::Wall, 0.3f, 1) };
        room.tops = { { "SM_Prop_CoffeeTable_01", { "SM_Prop_FruitBowl_01", "SM_Prop_Book_Group_02", "SM_Prop_Television_Remote_01", "SM_Prop_Candles_02" }, 2 },
                      { "SM_Prop_Drawers_01", { "SM_Prop_Television_Flat_01", "SM_Prop_Stereo_01", "SM_Prop_DVDStack_01" }, 1 },
                      { "SM_Prop_Bookshelf_01", { "SM_Prop_PotPlant_Hanging_01", "SM_Prop_Globe_01" }, 1 } };
        room.art = art;
        room.artCount = 2;
        break;
    case RoomKind::Kitchen:
        room.clutter = { bit("SM_Prop_RubbishBin_Small_01", { 0.4f, 0.4f }, ClutterSpot::Wall, 1.0f, 1), bit("SM_Prop_Stool_01", { 0.4f, 0.4f }, ClutterSpot::Floor, 0.3f, 2) };
        room.tops = { { "SM_Prop_Kitchen_Counter_01", { "SM_Prop_Microwave_01", "SM_Prop_Toaster_01", "SM_Prop_CuttingBoard_01" }, 2 },
                      { "SM_Prop_Kitchen_Counter_02", { "SM_Prop_CoffeeMachine_01", "SM_Prop_BreadBin_01", "SM_Prop_Jar_02", "SM_Prop_FruitBowl_01" }, 2 },
                      { "POLYGON_Town/SM_Prop_Oven_01", { "SM_Prop_CookingPot_01", "SM_Prop_Pan_01" }, 1 } };
        room.art = { "SM_Prop_Clock_01" };
        room.artCount = 1;
        break;
    case RoomKind::Bath:
        room.clutter = { bit("SM_Prop_TowelRack_01", { 0.5f, 0.3f }, ClutterSpot::Wall, 1.0f, 1), bit("SM_Prop_LaundryBin_02", { 0.45f, 0.45f }, ClutterSpot::Wall, 0.6f, 1) };
        room.art = { "SM_Prop_Mirror_01" };
        room.artCount = 1;
        break;
    case RoomKind::Hall:
    case RoomKind::Landing:
    case RoomKind::Corridor:
        room.clutter = { bit("SM_Prop_Plant_02", { 0.45f, 0.45f }, ClutterSpot::Corner, 1.0f, 1), bit("SM_Prop_PetBowl_01", { 0.35f, 0.35f }, ClutterSpot::Wall, 0.3f, 1) };
        room.art = art;
        room.artCount = 1;
        break;
    default: break;
    }
}

TownRules makeDefaults() {
    TownRules r;
    // Footprints measured on soucouyant with khy_model_info (2026-11-15, showcase/3d-gameplay/task156c/
    // sizes.md): the beds, couch, bookshelf, counters, oven, bath, toilet and basin; the others estimated.
    // POLYGON Town's (packs that share a name are named). Synty's beds and bath are about a fifth over
    // life size, so they may shrink to fit a small room.
    // Task 156i, the districts: the shopping streets low and even (two or three storeys, wide shop fronts),
    // the office district tall (four to seven, a lift in every building).
    r.shopping.baseStoreys = 2.5f;
    r.shopping.densityStoreys = 1.5f;
    r.shopping.storeyJitter = 0.6f;
    r.shopping.cornerExtra = 0;
    r.shopping.minStoreys = 2;
    r.shopping.maxStoreys = 4;
    r.offices.baseStoreys = 4.5f;
    r.offices.densityStoreys = 1.5f;
    r.offices.storeyJitter = 1.0f;
    r.offices.minStoreys = 4;
    r.offices.maxStoreys = 7;
    r.offices.setbackFrom = 6;
    r.offices.flatsOnTop = 2; // task 156j: flats on the top two storeys of the towers of 5+
    r.offices.flatsOnTopFrom = 5;
    std::vector<RoomRule>& rooms = r.interiors.rooms;
    {
        RoomRule bed;
        bed.kind = RoomKind::Bedroom;
        bed.rug = true;
        bed.items = { item("POLYGON_Town/SM_Prop_Bed_Double_01", { 1.68f, 2.08f }, false, 0.6f, 0.9f), item("SM_Prop_BedsideTable_01", { 0.5f, 0.45f }, false, 0.0f),
                      item("SM_Prop_Wardrobe_01", { 1.24f, 0.57f }, true, 0.7f), item("SM_Prop_Dresser_01", { 0.87f, 0.58f }, false, 0.6f),
                      item("SM_Prop_PotPlant_01", { 0.5f, 0.5f }, false, 0.0f) };
        bed.smallItems = { item("POLYGON_Town/SM_Prop_Bed_Single_01", { 1.33f, 2.11f }, false, 0.5f, 0.9f), item("SM_Prop_BedsideTable_01", { 0.5f, 0.45f }, false, 0.0f),
                           item("SM_Prop_Dresser_01", { 0.87f, 0.58f }, false, 0.6f) };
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
    {
        // Task 156i: a corridor (FloorPlan.h carveCorridors) keeps its floor free: a plant, a picture.
        RoomRule corridor;
        corridor.kind = RoomKind::Corridor;
        corridor.items = { item("SM_Prop_PotPlant_03", { 0.5f, 0.5f }, false, 0.0f) };
        rooms.push_back(corridor);
        // An office (POLYGON Office's things; footprints estimated until soucouyant's "furniture size:" lines).
        RoomRule office;
        office.kind = RoomKind::Office;
        office.items = { item("POLYGON_Office/SM_Prop_Desk_01", { 1.40f, 0.70f }, false, 0.9f, 0.85f), item("POLYGON_Office/SM_Prop_Desk_02", { 1.40f, 0.70f }, false, 0.9f, 0.85f),
                         item("POLYGON_Office/SM_Prop_Cabinets_01", { 0.90f, 0.50f }, true, 0.6f), item("POLYGON_Office/SM_Prop_Plant_01", { 0.50f, 0.50f }, false, 0.0f),
                         item("POLYGON_Office/SM_Prop_WaterCooler_01", { 0.40f, 0.40f }, false, 0.5f) };
        office.smallItems = { item("POLYGON_Office/SM_Prop_Desk_01", { 1.40f, 0.70f }, false, 0.9f, 0.85f), item("POLYGON_Office/SM_Prop_Plant_01", { 0.50f, 0.50f }, false, 0.0f) };
        office.tops = { { "POLYGON_Office/SM_Prop_Desk_01", { "POLYGON_Office/SM_Prop_Computer_Monitor_01", "POLYGON_Office/SM_Prop_Desklamp_01" }, 2 },
                        { "POLYGON_Office/SM_Prop_Desk_02", { "POLYGON_Office/SM_Prop_Computer_Monitor_02", "POLYGON_Office/SM_Prop_Computer_Keyboard_01" }, 2 } };
        office.art = { "POLYGON_Office/SM_Prop_Whiteboard_01" };
        office.artCount = 1;
        rooms.push_back(office);
    }
    for (RoomRule& room : rooms) dress(room);
    // Task 156g, from soucouyant's "furniture size:" lines (PC batch 14, 2026-11-15; own size w x d, m).
    // Six of the fourteen were another pack's model of the same name (the rugs and the stool from
    // POLYGON Dungeon, the drawers from Heist, the counter from Shops, the pot plant from City): the
    // houses' and flats' things now come from POLYGON Town first (InteriorRules::pack). Of POLYGON Town's
    // own, the wardrobe, dresser, speaker and small pot plant carry their measured size above; those
    // bigger than the real thing are scaled to their footprint here.
    r.interiors.models = {
        { "SM_Prop_BathroomRug_01", 0.0f, 1.0f, true }, // 1.66 x 0.93, stretched to its 1.00 x 0.60 bath mat
        { "SM_Prop_Heater_01", 0.0f, 0.72f },      // 0.63 x 0.39 -> 0.45 x 0.28 (clutter fits a 0.5 m cell)
        { "SM_Prop_LaundryBin_01", 0.0f, 0.45f },  // 1.01 x 0.66 -> 0.45 x 0.30, a laundry basket
        { "SM_Prop_PetBowl_01", 0.0f, 0.66f },     // 0.46 x 0.53 -> 0.30 x 0.35
        // Task 156m: POLYGON Town's beds are Synty-chunky (khy_model_info: the single 1.70 x 2.70 m, the double 2.10 x 2.60):
        // at a real length (about 2.1 m) a single bed fits a one-cell bedroom (2.24 m inside) with a side free to get in.
        { "POLYGON_Town/SM_Prop_Bed_Single_01", 0.0f, 0.78f }, // -> 1.33 x 2.11
        { "POLYGON_Town/SM_Prop_Bed_Double_01", 0.0f, 0.8f },  // -> 1.68 x 2.08
        // Task 156k: POLYGON Town's big leafy plant, a living room's corner clutter (0.45 x 0.45 rule, a 0.5 m
        // cell): 0.72 x 0.71, 1.43 high (khy_model_info, PC run 2026-11-15 21:20) -> 0.45 x 0.44, 0.89 high.
        { "SM_Prop_Plant_02", 0.0f, 0.62f },
        // Task 156j: the rugs stretched to their 1.8 x 1.2 m spot in front of the couch or the bed (FloorPlan.cpp),
        // the bath mat to its 1.0 x 0.6: by one even scale POLYGON Town's own rugs (2.13 x 1.76, 2.36 x 1.54 m,
        // PC batch 17) were either too big or, fitted by their longer side, left the spot short (Rug_01 at
        // 1.45 x 1.20, PC batch 22). A rug is flat, so its pattern takes the stretch.
        { "SM_Prop_Rug_01", 0.0f, 1.0f, true },
        { "SM_Prop_Rug_02", 0.0f, 1.0f, true },
        // Its drawers fit their footprint only turned: the front is along the file's x. Turned a quarter
        // so it faces into the room (if the PC's still shows its back, the sign is -90).
        { "SM_Prop_Drawers_01", 90.0f, 1.0f },
        // Task 156j: POLYGON Office's cabinets fit their footprint only turned too (PC batch 22): the same
        // quarter turn, their length along the wall.
        { "POLYGON_Office/SM_Prop_Cabinets_01", 90.0f, 1.0f },
    };
    r.gardens.items = { bit("SM_Prop_Flowers_01", { 0.6f, 0.6f }, ClutterSpot::Wall, 1.0f, 2), bit("SM_Prop_Flowers_02", { 0.6f, 0.6f }, ClutterSpot::Wall, 1.0f, 2),
                        bit("SM_Prop_BirdBath_01", { 0.6f, 0.6f }, ClutterSpot::Floor, 0.5f, 1), bit("SM_Prop_Barbeque_01", { 0.8f, 0.6f }, ClutterSpot::Wall, 0.5f, 1),
                        bit("SM_Prop_Deckchair_01", { 0.7f, 0.9f }, ClutterSpot::Floor, 0.5f, 2), bit("SM_Prop_Flamingo_01", { 0.4f, 0.4f }, ClutterSpot::Floor, 0.2f, 1),
                        bit("SM_Prop_HoseReel_01", { 0.5f, 0.4f }, ClutterSpot::Wall, 0.4f, 1), bit("SM_Prop_Wheelbarrow_01", { 0.7f, 0.9f }, ClutterSpot::Corner, 0.3f, 1) };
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

json shopsJson(const ShopRules& s) {
    return json{ { "corner_three_chance", s.cornerThreeChance }, { "base_storeys", s.baseStoreys },  { "density_storeys", s.densityStoreys },
                 { "storey_jitter", s.storeyJitter },            { "corner_extra", s.cornerExtra },  { "min_storeys", s.minStoreys },
                 { "max_storeys", s.maxStoreys },                { "setback_from", s.setbackFrom }, { "setback_min_depth", s.setbackMinDepth },
                 { "flats_on_top", s.flatsOnTop },               { "flats_on_top_from", s.flatsOnTopFrom } };
}

json itemJson(const FurnitureRule& f) {
    return json{ { "model", f.model }, { "size", { f.size.x, f.size.y } }, { "tall", f.tall }, { "front", f.front }, { "min_scale", f.minScale } };
}
json bitJson(const ClutterRule& c) {
    return json{ { "model", c.model }, { "size", { c.size.x, c.size.y } }, { "spot", spotKey(c.spot) }, { "weight", c.weight }, { "max", c.max } };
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
    bool size(const json& j, glm::vec2& out, const std::string& where) {
        if (!j.contains("size")) return true;
        const json& s = j.at("size");
        if (!s.is_array() || s.size() != 2) {
            error = where + ": size is [width, depth]";
            return false;
        }
        out = { s[0].get<float>(), s[1].get<float>() };
        return true;
    }
    bool bit(const json& j, ClutterRule& c, const std::string& where) {
        if (!known(j, { "model", "size", "spot", "weight", "max" }, where)) return false;
        get(j, "model", c.model);
        if (!size(j, c.size, where)) return false;
        if (j.contains("spot") && !spotFrom(j.at("spot").get<std::string>(), c.spot)) {
            error = where + ": spot is \"wall\", \"corner\" or \"floor\"";
            return false;
        }
        get(j, "weight", c.weight);
        get(j, "max", c.max);
        return true;
    }
    bool bits(const json& j, std::vector<ClutterRule>& out, const std::string& where) {
        out.clear();
        for (const json& b : j) {
            ClutterRule c;
            if (!bit(b, c, where)) return false;
            out.push_back(c);
        }
        return true;
    }
};

} // namespace

const RoomRule* InteriorRules::ruleFor(RoomKind kind) const {
    for (const RoomRule& r : rooms)
        if (r.kind == kind) return &r;
    return nullptr;
}

const ModelFit* InteriorRules::fitFor(const std::string& model) const {
    for (const ModelFit& f : models)
        if (f.model == model) return &f;
    return nullptr;
}

int InteriorRules::fitMeasured(const std::function<bool(const std::string& model, glm::vec3& size)>& ownSize, float tolerance, std::vector<std::string>* notes) {
    int changed = 0;
    auto fit = [&](FurnitureRule& item) {
        if (item.model.empty()) return;
        const ModelFit* f = fitFor(item.model);
        if (f && f->stretch) return; // made to fit its footprint when placed
        glm::vec3 size(0.0f);
        if (!ownSize(item.model, size) || !(size.x > 0.0f) || !(size.z > 0.0f)) return;
        const bool across = f && std::fabs(std::remainder(f->turn, 180.0f)) > 45.0f;
        const glm::vec2 own = (across ? glm::vec2(size.z, size.x) : glm::vec2(size.x, size.z)) * (f ? f->scale : 1.0f);
        if (std::max(std::fabs(own.x - item.size.x), std::fabs(own.y - item.size.y)) <= tolerance) return;
        if (notes) {
            char text[160];
            std::snprintf(text, sizeof(text), "%s: %.2f x %.2f m (its rule said %.2f x %.2f)", item.model.c_str(), static_cast<double>(own.x), static_cast<double>(own.y),
                          static_cast<double>(item.size.x), static_cast<double>(item.size.y));
            notes->push_back(text);
        }
        item.size = own;
        ++changed;
    };
    for (RoomRule& room : rooms) {
        for (FurnitureRule& item : room.items) fit(item);
        for (FurnitureRule& item : room.smallItems) fit(item);
        fit(room.centre);
    }
    return changed;
}

const TownRules& defaultTownRules() {
    static const TownRules rules = makeDefaults();
    return rules;
}

std::string townRulesJson(const TownRules& r) {
    json j;
    j["city"] = { { "density_radius", r.city.densityRadius }, { "courtyard_tree", r.city.courtyardTree }, { "lamp_budget", r.city.lampBudget }, { "districts", r.city.districts } };
    j["shops"] = shopsJson(r.shops);
    // Task 156i: the shopping and office districts' buildings (TownLayout.cpp).
    j["shopping_district"] = shopsJson(r.shopping);
    j["office_district"] = shopsJson(r.offices);
    j["apartments"] = { { "core_min_frontage", r.flats.coreMinFrontage }, { "core_min_storeys", r.flats.coreMinStoreys }, { "core_at_end_chance", r.flats.coreAtEndChance },
                        { "core_on_corners", r.flats.coreOnCorners },        { "elevators", r.flats.elevators },
                        { "elevator_from_storeys", r.flats.elevatorFromStoreys } };
    {
        json types = json::array();
        for (const FlatType& t : r.flats.types) {
            json rooms = json::array();
            for (const RoomWant& w : t.rooms) rooms.push_back({ { "kind", kindKey(w.kind) }, { "cells", w.target } });
            types.push_back({ { "name", t.name }, { "min_cells", t.minCells }, { "max_cells", t.maxCells }, { "rooms", rooms } });
        }
        j["apartments"]["flat_types"] = types;
    }
    j["houses"] = { { "wide_chance", r.houses.wideChance },
                    { "two_storeys_narrow", r.houses.twoStoreysNarrow },
                    { "two_storeys_wide", r.houses.twoStoreysWide },
                    { "stair_behind_door", r.houses.stairBehindDoor } };
    json rooms = json::object();
    for (const RoomRule& room : r.interiors.rooms) {
        json items = json::array(), small = json::array();
        for (const FurnitureRule& f : room.items) items.push_back(itemJson(f));
        for (const FurnitureRule& f : room.smallItems) small.push_back(itemJson(f));
        json o{ { "items", items }, { "rug", room.rug }, { "order", room.order } };
        if (!small.empty()) o["small_room_items"] = small;
        if (!room.centre.model.empty()) o["centre"] = itemJson(room.centre);
        json clutter = json::array(), tops = json::array();
        for (const ClutterRule& c : room.clutter) clutter.push_back(bitJson(c));
        for (const TopRule& t : room.tops) tops.push_back({ { "on", t.on }, { "items", t.items }, { "count", t.count } });
        o["clutter"] = clutter;
        o["empty_weight"] = room.emptyWeight;
        o["tops"] = tops;
        o["wall_art"] = { { "models", room.art }, { "count", room.artCount } };
        rooms[kindKey(room.kind)] = o;
    }
    json models = json::array();
    for (const ModelFit& f : r.interiors.models) {
        json m = { { "model", f.model }, { "turn", f.turn }, { "scale", f.scale } };
        if (f.stretch) m["stretch"] = true;
        models.push_back(m);
    }
    j["interiors"] = { { "wall_gap", r.interiors.wallGap },    { "piece_gap", r.interiors.pieceGap },     { "door_along", r.interiors.doorAlong },
                       { "door_depth", r.interiors.doorDepth }, { "shrink_step", r.interiors.shrinkStep }, { "rooms", rooms },
                       { "pack", r.interiors.pack },            { "models", models },
                       { "reach", r.interiors.reach == InteriorRules::Reach::None ? "none" : r.interiors.reach == InteriorRules::Reach::Rooms ? "rooms" : "every_spot" } };
    json garden = json::array();
    for (const ClutterRule& c : r.gardens.items) garden.push_back(bitJson(c));
    j["gardens"] = { { "items", garden }, { "empty_weight", r.gardens.emptyWeight }, { "max_items", r.gardens.maxItems } };
    tidyNumbers(j);
    return j.dump(2) + "\n";
}

bool townRulesFromJson(const std::string& text, TownRules& out, std::string* error) {
    Reader rd;
    TownRules r = defaultTownRules();
    try {
        const json j = json::parse(text);
        if (!rd.known(j, { "city", "shops", "shopping_district", "office_district", "apartments", "houses", "interiors", "gardens" }, "rules")) throw std::runtime_error(rd.error);
        if (j.contains("gardens")) {
            const json& c = j["gardens"];
            if (!rd.known(c, { "items", "empty_weight", "max_items" }, "gardens")) throw std::runtime_error(rd.error);
            if (c.contains("items") && !rd.bits(c["items"], r.gardens.items, "gardens.items")) throw std::runtime_error(rd.error);
            rd.get(c, "empty_weight", r.gardens.emptyWeight);
            rd.get(c, "max_items", r.gardens.maxItems);
        }
        if (j.contains("city")) {
            const json& c = j["city"];
            if (!rd.known(c, { "density_radius", "courtyard_tree", "lamp_budget", "districts" }, "city")) throw std::runtime_error(rd.error);
            rd.get(c, "districts", r.city.districts);
            rd.get(c, "density_radius", r.city.densityRadius);
            rd.get(c, "courtyard_tree", r.city.courtyardTree);
            rd.get(c, "lamp_budget", r.city.lampBudget);
        }
        for (const auto& [key, rules] : { std::pair<const char*, ShopRules*>{ "shops", &r.shops }, { "shopping_district", &r.shopping }, { "office_district", &r.offices } }) {
            if (!j.contains(key)) continue;
            const json& c = j[key];
            if (!rd.known(c, { "corner_three_chance", "base_storeys", "density_storeys", "storey_jitter", "corner_extra", "min_storeys", "max_storeys", "setback_from", "setback_min_depth", "flats_on_top", "flats_on_top_from" }, key))
                throw std::runtime_error(rd.error);
            rd.get(c, "corner_three_chance", rules->cornerThreeChance);
            rd.get(c, "base_storeys", rules->baseStoreys);
            rd.get(c, "density_storeys", rules->densityStoreys);
            rd.get(c, "storey_jitter", rules->storeyJitter);
            rd.get(c, "corner_extra", rules->cornerExtra);
            rd.get(c, "min_storeys", rules->minStoreys);
            rd.get(c, "max_storeys", rules->maxStoreys);
            rd.get(c, "setback_from", rules->setbackFrom);
            rd.get(c, "setback_min_depth", rules->setbackMinDepth);
            rd.get(c, "flats_on_top", rules->flatsOnTop);
            rd.get(c, "flats_on_top_from", rules->flatsOnTopFrom);
        }
        if (j.contains("apartments")) {
            const json& c = j["apartments"];
            if (!rd.known(c, { "core_min_frontage", "core_min_storeys", "core_at_end_chance", "core_on_corners", "elevators", "elevator_from_storeys", "flat_types" }, "apartments"))
                throw std::runtime_error(rd.error);
            if (c.contains("flat_types")) {
                r.flats.types.clear();
                for (const json& t : c["flat_types"]) {
                    if (!rd.known(t, { "name", "min_cells", "max_cells", "rooms" }, "apartments.flat_types")) throw std::runtime_error(rd.error);
                    FlatType ft;
                    rd.get(t, "name", ft.name);
                    rd.get(t, "min_cells", ft.minCells);
                    rd.get(t, "max_cells", ft.maxCells);
                    if (t.contains("rooms"))
                        for (const json& w : t["rooms"]) {
                            if (!rd.known(w, { "kind", "cells" }, "apartments.flat_types." + ft.name)) throw std::runtime_error(rd.error);
                            std::string kind;
                            RoomWant want{ RoomKind::Living, 0 };
                            rd.get(w, "kind", kind);
                            rd.get(w, "cells", want.target);
                            bool found = false;
                            for (const RoomKind k : kKinds)
                                if (kind == kindKey(k)) {
                                    want.kind = k;
                                    found = true;
                                }
                            if (!found) throw std::runtime_error("apartments.flat_types." + ft.name + ": unknown room kind \"" + kind + "\"");
                            ft.rooms.push_back(want);
                        }
                    r.flats.types.push_back(ft);
                }
            }
            rd.get(c, "core_min_frontage", r.flats.coreMinFrontage);
            rd.get(c, "core_min_storeys", r.flats.coreMinStoreys);
            rd.get(c, "core_at_end_chance", r.flats.coreAtEndChance);
            rd.get(c, "core_on_corners", r.flats.coreOnCorners);
            rd.get(c, "elevators", r.flats.elevators);
            rd.get(c, "elevator_from_storeys", r.flats.elevatorFromStoreys);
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
            if (!rd.known(c, { "wall_gap", "piece_gap", "door_along", "door_depth", "shrink_step", "rooms", "pack", "models", "reach" }, "interiors")) throw std::runtime_error(rd.error);
            if (c.contains("reach")) {
                std::string reach;
                rd.get(c, "reach", reach);
                if (reach == "every_spot") r.interiors.reach = InteriorRules::Reach::EverySpot;
                else if (reach == "rooms") r.interiors.reach = InteriorRules::Reach::Rooms;
                else if (reach == "none") r.interiors.reach = InteriorRules::Reach::None;
                else throw std::runtime_error("interiors.reach: \"" + reach + "\" is not every_spot, rooms or none");
            }
            rd.get(c, "pack", r.interiors.pack);
            if (c.contains("models")) {
                r.interiors.models.clear();
                for (const json& m : c["models"]) {
                    if (!rd.known(m, { "model", "turn", "scale", "stretch" }, "interiors.models")) throw std::runtime_error(rd.error);
                    ModelFit f;
                    rd.get(m, "model", f.model);
                    rd.get(m, "turn", f.turn);
                    rd.get(m, "scale", f.scale);
                    rd.get(m, "stretch", f.stretch);
                    if (f.model.empty() || !(f.scale > 0.0f)) throw std::runtime_error("interiors.models: each needs a model and a scale above 0");
                    r.interiors.models.push_back(f);
                }
            }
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
                    const json& v = it.value();
                    if (!rd.known(v, { "items", "small_room_items", "rug", "centre", "clutter", "empty_weight", "tops", "wall_art", "order" }, where)) throw std::runtime_error(rd.error);
                    rd.get(v, "rug", room.rug);
                    rd.get(v, "order", room.order);
                    if (v.contains("centre") && !rd.item(v["centre"], room.centre, where + ".centre")) throw std::runtime_error(rd.error);
                    if (v.contains("clutter") && !rd.bits(v["clutter"], room.clutter, where + ".clutter")) throw std::runtime_error(rd.error);
                    rd.get(v, "empty_weight", room.emptyWeight);
                    if (v.contains("tops")) {
                        for (const json& t : v["tops"]) {
                            if (!rd.known(t, { "on", "items", "count" }, where + ".tops")) throw std::runtime_error(rd.error);
                            TopRule tr;
                            rd.get(t, "on", tr.on);
                            rd.get(t, "items", tr.items);
                            rd.get(t, "count", tr.count);
                            room.tops.push_back(tr);
                        }
                    }
                    if (v.contains("wall_art")) {
                        const json& a = v["wall_art"];
                        if (!rd.known(a, { "models", "count" }, where + ".wall_art")) throw std::runtime_error(rd.error);
                        rd.get(a, "models", room.art);
                        rd.get(a, "count", room.artCount);
                    }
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
    out = std::move(r);
    return true;
}

bool loadTownRules(const std::string& path, TownRules& out, std::string* error) {
    khy::isolation::ifstream f(path);
    if (!f) {
        if (error) *error = path + ": can't be read";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return townRulesFromJson(ss.str(), out, error);
}

} // namespace khy_crowd
