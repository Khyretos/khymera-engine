#include "khy/Inventory.h"

#include "khy/DataFile.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <mutex>
#include <system_error>

namespace khy {

namespace {
// How data files and saves name the equipment slots (EquipSlot order).
constexpr const char* kSlotKeys[kEquipSlots] = { "LeftHand", "RightHand", "Back", "HipLeft", "HipRight", "Head" };
int slotFromKey(const std::string& key) {
    for (size_t k = 0; k < kEquipSlots; ++k)
        if (key == kSlotKeys[k]) return static_cast<int>(k);
    return -1;
}
} // namespace

// ---------------------------------------------------------------- catalog

bool ItemCatalog::add(ItemDef def) {
    if (def.id.empty() || find(def.id)) return false;
    def.width = std::max(1, def.width);
    def.height = std::max(1, def.height);
    def.maxStack = std::max(1, def.maxStack);
    def.weight = std::max(0.0f, def.weight);
    m_items.push_back(std::move(def));
    return true;
}

const ItemDef* ItemCatalog::find(const std::string& id) const {
    for (const ItemDef& d : m_items)
        if (d.id == id) return &d;
    return nullptr;
}

glm::mat4 ItemHold::frame() const {
    const glm::vec3 y = glm::length(forward) > 1e-4f ? glm::normalize(forward) : glm::vec3(0, 1, 0);
    glm::vec3 z = palm - y * glm::dot(palm, y); // square to forward
    if (glm::length(z) < 1e-4f) { z = std::abs(y.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0); z -= y * glm::dot(z, y); }
    z = glm::normalize(z);
    const glm::vec3 x = glm::cross(y, z);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(y, 0.0f);
    m[2] = glm::vec4(z, 0.0f);
    m[3] = glm::vec4(point, 1.0f);
    if (turn != glm::vec3(0.0f)) m = m * glm::mat4_cast(glm::quat(glm::radians(turn)));
    return m;
}

namespace {
struct ItemsOverrides {
    std::mutex mutex;
    std::map<std::string, std::string> text;
    uint64_t serial = 0;
};
ItemsOverrides& itemsOverrides() {
    static ItemsOverrides o;
    return o;
}
std::string overrideKey(const std::string& file) {
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::weakly_canonical(file, ec);
    return ec ? file : p.string();
}
} // namespace

void setItemsOverride(const std::string& file, const std::string& text) {
    ItemsOverrides& o = itemsOverrides();
    std::lock_guard<std::mutex> lock(o.mutex);
    o.text[overrideKey(file)] = text;
    ++o.serial;
}

void clearItemsOverride(const std::string& file) {
    ItemsOverrides& o = itemsOverrides();
    std::lock_guard<std::mutex> lock(o.mutex);
    if (o.text.erase(overrideKey(file))) ++o.serial;
}

bool itemsOverride(const std::string& file, std::string& text) {
    ItemsOverrides& o = itemsOverrides();
    std::lock_guard<std::mutex> lock(o.mutex);
    const auto it = o.text.find(overrideKey(file));
    if (it == o.text.end()) return false;
    text = it->second;
    return true;
}

uint64_t itemsOverrideSerial() {
    ItemsOverrides& o = itemsOverrides();
    std::lock_guard<std::mutex> lock(o.mutex);
    return o.serial;
}

glm::mat4 ItemPlace::matrix() const {
    if (!set) return glm::mat4(1.0f);
    return glm::translate(glm::mat4(1.0f), move) * glm::mat4_cast(glm::quat(glm::radians(turn)));
}

namespace {
// A turn as the editor writes it (degrees, glm::quat's pitch-yaw-roll), from a matrix that may hold scale.
glm::vec3 turnOf(const glm::mat3& m) {
    glm::mat3 r(glm::normalize(m[0]), glm::normalize(m[1]), glm::normalize(m[2]));
    glm::vec3 deg = glm::degrees(glm::eulerAngles(glm::quat_cast(r)));
    for (int k = 0; k < 3; ++k)
        if (std::abs(deg[k]) < 1e-3f) deg[k] = 0.0f;
    return deg;
}
} // namespace

ItemPlace placeForWorld(const glm::mat4& parent, const glm::mat4& own, const glm::mat4& itemWorld) {
    const glm::mat4 a = glm::inverse(parent) * itemWorld * glm::inverse(own);
    ItemPlace p;
    p.set = true;
    p.move = glm::vec3(a[3]);
    p.turn = turnOf(glm::mat3(a));
    return p;
}

void holdForWorld(ItemHold& hold, const glm::mat4& parent, const glm::mat4& itemWorld) {
    const glm::mat4 f = glm::inverse(glm::inverse(parent) * itemWorld); // the grip frame in item space
    ItemHold base = hold;
    base.turn = glm::vec3(0.0f);
    base.point = glm::vec3(0.0f);
    const glm::mat3 basis(base.frame());
    hold.point = glm::vec3(f[3]);
    hold.turn = turnOf(glm::transpose(basis) * glm::mat3(f));
    hold.set = true;
}

glm::mat4 ItemDef::wornFrame(EquipSlot slot, const glm::mat4& gameWorn) const {
    const size_t s = static_cast<size_t>(slot);
    return s < worn.size() ? worn[s].matrix() * gameWorn : gameWorn;
}

bool holdAxisFromName(const std::string& name, glm::vec3& out) {
    if (name.empty() || name.size() > 2) return false;
    float sign = 1.0f;
    size_t i = 0;
    if (name[0] == '+' || name[0] == '-') {
        sign = name[0] == '-' ? -1.0f : 1.0f;
        i = 1;
    }
    if (i + 1 != name.size()) return false;
    const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    out = glm::vec3(0.0f);
    if (c == 'x') out.x = sign;
    else if (c == 'y') out.y = sign;
    else if (c == 'z') out.z = sign;
    else return false;
    return true;
}

std::string holdAxisName(const glm::vec3& v) {
    const glm::vec3 a = glm::abs(v);
    const float m = std::max({ a.x, a.y, a.z });
    if (m < 0.99f || glm::length(v) > 1.01f) return "";
    if (a.x == m) return v.x > 0 ? "+X" : "-X";
    if (a.y == m) return v.y > 0 ? "+Y" : "-Y";
    return v.z > 0 ? "+Z" : "-Z";
}

bool ItemCatalog::load(const nlohmann::json& data, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!data.is_object() || !data.contains("items") || !data["items"].is_array()) return fail("no \"items\" list");
    for (const nlohmann::json& j : data["items"]) {
        if (!j.is_object()) return fail("an item that isn't an object");
        ItemDef d;
        d.id = j.value("id", "");
        if (d.id.empty()) return fail("an item without an id");
        d.name = j.value("name", d.id);
        d.description = j.value("description", "");
        d.category = j.value("category", "");
        d.icon = j.value("icon", "");
        try { // numbers in any spelling (YAML keeps "0.900000" as text); a bad one is an error naming it (task 160)
            d.weight = datafile::number<float>(j, "weight", 0.0f);
            d.maxStack = datafile::number<int>(j, "stack", 1);
        } catch (const datafile::BadValue& bad) {
            return fail(datafile::describe(bad, data));
        }
        if (j.contains("size")) {
            const nlohmann::json& s = j["size"];
            // A cell count in any spelling ("2", 2.0); anything else is refused.
            auto cells = [&](size_t i, int& out) {
                const double v = s.is_array() && s.size() == 2 ? datafile::numberOf(s[i]).value_or(-1.0) : -1.0;
                if (!(v >= 0.0 && v <= 1e6 && v == std::floor(v))) return false;
                out = static_cast<int>(v);
                return true;
            };
            if (!cells(0, d.width) || !cells(1, d.height)) return fail(d.id + ": \"size\" must be [width, height] in cells");
        }
        if (j.contains("color")) {
            const nlohmann::json& c = j["color"];
            if (!c.is_array() || c.size() != 3 || !datafile::isNumber(c[0]) || !datafile::isNumber(c[1]) || !datafile::isNumber(c[2]))
                return fail(d.id + ": \"color\" must be [r, g, b]");
            d.color = glm::vec3(datafile::as<float>(c[0]), datafile::as<float>(c[1]), datafile::as<float>(c[2]));
        }
        if (j.contains("equip")) {
            if (!j["equip"].is_array()) return fail(d.id + ": \"equip\" must be a list of slots");
            for (const nlohmann::json& slot : j["equip"]) {
                const std::string name = slot.is_string() ? slot.get<std::string>() : "";
                const int k = slotFromKey(name);
                if (k < 0) return fail(d.id + ": no equipment slot called \"" + name + "\" (LeftHand, RightHand, Back, HipLeft, HipRight, Head)");
                d.equipSlots |= slotBit(static_cast<EquipSlot>(k));
            }
        }
        if (j.contains("hold")) {
            const nlohmann::json& h = j["hold"];
            if (!h.is_object()) return fail(d.id + ": \"hold\" must be { \"point\", \"forward\", \"palm\", \"radius\", \"length\" }");
            auto vec = [&](const char* key, glm::vec3& out) {
                if (!h.contains(key)) return true;
                const nlohmann::json& v = h[key];
                if (v.is_string()) return holdAxisFromName(v.get<std::string>(), out);
                if (!v.is_array() || v.size() != 3) return false;
                for (size_t k = 0; k < 3; ++k) {
                    if (!datafile::isNumber(v[k])) return false;
                    out[static_cast<int>(k)] = datafile::as<float>(v[k]);
                }
                return true;
            };
            if (!vec("point", d.hold.point)) return fail(d.id + ": hold \"point\" must be [x, y, z] metres");
            if (!vec("forward", d.hold.forward)) return fail(d.id + ": hold \"forward\" must be an axis (\"+Y\", \"-X\" ...) or [x, y, z]");
            if (!vec("palm", d.hold.palm)) return fail(d.id + ": hold \"palm\" must be an axis (\"+Z\" ...) or [x, y, z]");
            if (h.contains("turn") && (h["turn"].is_string() || !vec("turn", d.hold.turn)))
                return fail(d.id + ": hold \"turn\" must be [x, y, z] degrees");
            if (h.contains("kind")) {
                if (!h["kind"].is_string() || !gripKindFromName(h["kind"].get<std::string>(), &d.hold.kind))
                    return fail(d.id + ": hold \"kind\" must be \"power\", \"pinch\" or \"trigger\"");
                d.hold.hasKind = true;
            }
            if (h.contains("boxes")) {
                if (!h["boxes"].is_array()) return fail(d.id + ": hold \"boxes\" must be a list of { \"centre\": [x, y, z], \"half\": [x, y, z] }");
                for (const nlohmann::json& b : h["boxes"]) {
                    ItemGrip::Box box;
                    bool good = b.is_object();
                    for (const char* key : { "centre", "half" }) {
                        if (!good) break;
                        glm::vec3& out = key[0] == 'c' ? box.centre : box.half;
                        good = b.contains(key) && b[key].is_array() && b[key].size() == 3;
                        for (size_t k = 0; good && k < 3; ++k) {
                            good = datafile::isNumber(b[key][k]);
                            if (good) out[static_cast<int>(k)] = datafile::as<float>(b[key][k]);
                        }
                    }
                    if (!good || box.half.x <= 0.0f || box.half.y <= 0.0f || box.half.z <= 0.0f)
                        return fail(d.id + ": each hold box needs \"centre\": [x, y, z] and \"half\": [x, y, z] (metres, half-sizes above 0)");
                    d.hold.boxes.push_back(box);
                }
            }
            try {
                d.hold.radius = datafile::number<float>(h, "radius", d.hold.radius);
                d.hold.length = datafile::number<float>(h, "length", d.hold.length);
                d.hold.hasRadius = h.contains("radius");
                d.hold.hasLength = h.contains("length");
            } catch (const datafile::BadValue& bad) {
                return fail(datafile::describe(bad, data));
            }
            d.hold.set = true;
        }
        if (j.contains("worn")) {
            const nlohmann::json& w = j["worn"];
            if (!w.is_object()) return fail(d.id + ": \"worn\" must be { \"Back\": { \"move\": [x, y, z], \"turn\": [x, y, z] }, ... }");
            for (auto it = w.begin(); it != w.end(); ++it) {
                const int k = slotFromKey(it.key());
                if (k < 0) return fail(d.id + ": worn: no equipment slot called \"" + it.key() + "\"");
                ItemPlace& place = d.worn[static_cast<size_t>(k)];
                auto three = [&](const char* key, glm::vec3& out) {
                    if (!it.value().is_object() || !it.value().contains(key)) return true;
                    const nlohmann::json& v = it.value()[key];
                    if (!v.is_array() || v.size() != 3) return false;
                    for (size_t n = 0; n < 3; ++n) {
                        if (!datafile::isNumber(v[n])) return false;
                        out[static_cast<int>(n)] = datafile::as<float>(v[n]);
                    }
                    return true;
                };
                if (!it.value().is_object() || !three("move", place.move) || !three("turn", place.turn))
                    return fail(d.id + ": worn \"" + it.key() + "\" must be { \"move\": [x, y, z] metres, \"turn\": [x, y, z] degrees }");
                place.set = true;
            }
        }
        const std::string id = d.id;
        if (!add(std::move(d))) return fail("the id \"" + id + "\" is there twice");
    }
    return true;
}

namespace {
nlohmann::ordered_json rounded(const glm::vec3& v) {
    auto r = [](float x) { const double d = std::round(static_cast<double>(x) * 10000.0) / 10000.0; return d == 0.0 ? 0.0 : d; };
    return nlohmann::ordered_json::array({ r(v.x), r(v.y), r(v.z) });
}
} // namespace

bool writeItemPlacement(std::string& text, const ItemDef& def, std::string* error) {
    nlohmann::ordered_json data = nlohmann::ordered_json::parse(text, nullptr, false, true);
    if (data.is_discarded() || !data.is_object() || !data.contains("items") || !data["items"].is_array()) {
        if (error) *error = "not an items file ({ \"items\": [...] })";
        return false;
    }
    nlohmann::ordered_json* item = nullptr;
    for (nlohmann::ordered_json& j : data["items"])
        if (j.is_object() && j.value("id", "") == def.id) item = &j;
    if (!item) {
        if (error) *error = "no item \"" + def.id + "\" in the file";
        return false;
    }
    // The hand: point, turn and the fingers' handle (radius, length, kind) change here; forward, palm and boxes stay as written.
    const ItemHold& hd = def.hold;
    if (hd.point != glm::vec3(0.0f) || hd.turn != glm::vec3(0.0f) || hd.hasRadius || hd.hasLength || hd.hasKind || item->contains("hold")) {
        nlohmann::ordered_json& h = (*item)["hold"];
        if (!h.is_object()) h = nlohmann::ordered_json::object();
        if (hd.point != glm::vec3(0.0f) || h.contains("point")) h["point"] = rounded(hd.point);
        if (hd.turn != glm::vec3(0.0f)) h["turn"] = rounded(hd.turn);
        else h.erase("turn");
        auto mm = [](float v) { return std::round(static_cast<double>(v) * 10000.0) / 10000.0; };
        if (hd.hasRadius) h["radius"] = mm(hd.radius);
        else h.erase("radius");
        if (hd.hasLength) h["length"] = mm(hd.length);
        else h.erase("length");
        if (hd.hasKind) h["kind"] = gripKindName(hd.kind);
        else h.erase("kind");
    }
    nlohmann::ordered_json worn = nlohmann::ordered_json::object();
    for (size_t s = 0; s < def.worn.size(); ++s) {
        const ItemPlace& p = def.worn[s];
        if (!p.set) continue;
        const nlohmann::ordered_json move = rounded(p.move), turn = rounded(p.turn);
        const nlohmann::ordered_json none = rounded(glm::vec3(0.0f));
        if (move == none && turn == none) continue; // back where the game puts it (a gizmo's undo lands within a hair of it)
        worn[kSlotKeys[s]] = { { "move", move }, { "turn", turn } };
    }
    if (worn.empty()) item->erase("worn");
    else (*item)["worn"] = worn;
    // Written as the file is laid out by hand: one key of an item a line, its values on that line.
    std::string out = "{\n";
    bool firstTop = true;
    for (auto it = data.begin(); it != data.end(); ++it) {
        out += firstTop ? "" : ",\n";
        firstTop = false;
        out += "  " + nlohmann::ordered_json(it.key()).dump() + ": ";
        if (it.key() != "items") {
            out += it.value().dump();
            continue;
        }
        out += "[\n";
        for (size_t i = 0; i < it.value().size(); ++i) {
            const nlohmann::ordered_json& j = it.value()[i];
            if (!j.is_object()) {
                out += "    " + j.dump();
            } else {
                out += "    {\n";
                size_t k = 0;
                for (auto f = j.begin(); f != j.end(); ++f, ++k) {
                    std::string v = f.value().dump();
                    // { "a": 1 } and [1, 2] with a space after each comma and colon, as written by hand
                    std::string spaced;
                    bool inString = false;
                    for (size_t c = 0; c < v.size(); ++c) {
                        const char ch = v[c];
                        spaced += ch;
                        if (ch == '"' && (c == 0 || v[c - 1] != '\\')) inString = !inString;
                        if (!inString && (ch == ',' || ch == ':')) spaced += ' ';
                        if (!inString && ch == '{' && v.size() > 2) spaced += ' ';
                        if (!inString && c + 1 < v.size() && v[c + 1] == '}' && ch != '{') spaced += ' ';
                    }
                    out += "      " + nlohmann::ordered_json(f.key()).dump() + ": " + spaced + (k + 1 < j.size() ? ",\n" : "\n");
                }
                out += "    }";
            }
            out += i + 1 < it.value().size() ? ",\n" : "\n";
        }
        out += "  ]";
    }
    out += "\n}\n";
    text = std::move(out);
    return true;
}

// ---------------------------------------------------------------- inventory

Inventory::Inventory(int columns, int rows, float maxWeight) : m_cols(std::max(1, columns)), m_rows(std::max(1, rows)), m_maxWeight(maxWeight) {}

InventoryItem* Inventory::findMutable(uint32_t uid) {
    for (InventoryItem& it : m_items)
        if (it.uid == uid) return &it;
    return nullptr;
}

const InventoryItem* Inventory::find(uint32_t uid) const {
    for (const InventoryItem& it : m_items)
        if (it.uid == uid) return &it;
    return nullptr;
}

const InventoryItem* Inventory::at(int x, int y) const {
    for (const InventoryItem& it : m_items)
        if (it.slot < 0 && x >= it.x && x < it.x + it.w && y >= it.y && y < it.y + it.h) return &it;
    return nullptr;
}

const InventoryItem* Inventory::equipped(EquipSlot slot) const {
    for (const InventoryItem& it : m_items)
        if (it.slot == static_cast<int>(slot)) return &it;
    return nullptr;
}

bool Inventory::fits(const ItemDef& def, int x, int y, bool rotated, uint32_t ignore) const {
    const int w = rotated ? def.height : def.width, h = rotated ? def.width : def.height;
    if (x < 0 || y < 0 || x + w > m_cols || y + h > m_rows) return false;
    for (const InventoryItem& it : m_items) {
        if (it.uid == ignore || it.slot >= 0) continue;
        if (x < it.x + it.w && it.x < x + w && y < it.y + it.h && it.y < y + h) return false;
    }
    return true;
}

bool Inventory::firstFree(const ItemDef& def, int& x, int& y, bool& rotated, uint32_t ignore) const {
    // Unturned anywhere first (a reader expects things the way they are
    // drawn), then turned.
    for (int turn = 0; turn < 2; ++turn) {
        if (turn == 1 && def.width == def.height) break;
        for (int yy = 0; yy < m_rows; ++yy)
            for (int xx = 0; xx < m_cols; ++xx)
                if (fits(def, xx, yy, turn == 1, ignore)) {
                    x = xx;
                    y = yy;
                    rotated = turn == 1;
                    return true;
                }
    }
    return false;
}

int Inventory::add(const ItemCatalog& catalog, const std::string& id, int count) {
    const ItemDef* def = catalog.find(id);
    if (!def || count <= 0) return std::max(0, count);
    // Onto stacks with room (in the grid; an equipped stack too, the
    // way a quiver takes arrows).
    for (InventoryItem& it : m_items) {
        if (count == 0) break;
        if (it.id != id || it.count >= def->maxStack) continue;
        const int take = std::min(count, def->maxStack - it.count);
        it.count += take;
        count -= take;
    }
    while (count > 0) {
        InventoryItem it;
        bool rotated = false;
        if (!firstFree(*def, it.x, it.y, rotated)) break;
        it.uid = m_nextUid++;
        it.id = id;
        it.rotated = rotated;
        it.w = rotated ? def->height : def->width;
        it.h = rotated ? def->width : def->height;
        it.count = std::min(count, def->maxStack);
        count -= it.count;
        m_items.push_back(std::move(it));
    }
    return count;
}

bool Inventory::move(const ItemCatalog& catalog, uint32_t uid, int x, int y, bool rotated) {
    InventoryItem* it = findMutable(uid);
    const ItemDef* def = it ? catalog.find(it->id) : nullptr;
    if (!def) return false;
    // Onto a stack of the same kind: merge what fits.
    if (const InventoryItem* there = at(x, y); there && there->uid != uid && there->id == it->id && def->maxStack > 1) {
        InventoryItem* stack = findMutable(there->uid);
        const int take = std::min(it->count, def->maxStack - stack->count);
        if (take <= 0) return false;
        stack->count += take;
        it->count -= take;
        if (it->count == 0) m_items.erase(m_items.begin() + (it - m_items.data()));
        return true;
    }
    if (!fits(*def, x, y, rotated, uid)) return false;
    it->x = x;
    it->y = y;
    it->rotated = rotated;
    it->w = rotated ? def->height : def->width;
    it->h = rotated ? def->width : def->height;
    it->slot = -1;
    return true;
}

int Inventory::remove(uint32_t uid, int count) {
    InventoryItem* it = findMutable(uid);
    if (!it) return 0;
    if (count < 0 || count >= it->count) {
        const int all = it->count;
        m_items.erase(m_items.begin() + (it - m_items.data()));
        return all;
    }
    it->count -= count;
    return count;
}

int Inventory::removeById(const std::string& id, int count) {
    int taken = 0;
    // Smallest stacks first, so the big ones stay whole.
    while (taken < count) {
        InventoryItem* smallest = nullptr;
        for (InventoryItem& it : m_items)
            if (it.id == id && (!smallest || it.count < smallest->count)) smallest = &it;
        if (!smallest) break;
        taken += remove(smallest->uid, count - taken);
    }
    return taken;
}

void Inventory::clear() { m_items.clear(); }

bool Inventory::equip(const ItemCatalog& catalog, uint32_t uid, EquipSlot slot) {
    InventoryItem* it = findMutable(uid);
    const ItemDef* def = it ? catalog.find(it->id) : nullptr;
    if (!def || !(def->equipSlots & slotBit(slot))) return false;
    if (it->slot == static_cast<int>(slot)) return true;
    // What's in the slot goes where this one was (or anywhere free).
    if (const InventoryItem* old = equipped(slot)) {
        const ItemDef* oldDef = catalog.find(old->id);
        const uint32_t oldUid = old->uid;
        int x = 0, y = 0;
        bool rotated = false;
        // Free the cells this one takes for the swap.
        const int keepSlot = it->slot;
        it->slot = 0x7fff; // out of the grid for the search
        const bool room = oldDef && firstFree(*oldDef, x, y, rotated);
        it->slot = keepSlot;
        if (!room) return false;
        InventoryItem* o = findMutable(oldUid);
        o->slot = -1;
        o->x = x;
        o->y = y;
        o->rotated = rotated;
        o->w = rotated ? oldDef->height : oldDef->width;
        o->h = rotated ? oldDef->width : oldDef->height;
        it = findMutable(uid);
    }
    it->slot = static_cast<int>(slot);
    it->x = it->y = -1;
    return true;
}

bool Inventory::unequip(const ItemCatalog& catalog, EquipSlot slot) {
    const InventoryItem* in = equipped(slot);
    const ItemDef* def = in ? catalog.find(in->id) : nullptr;
    if (!def) return false;
    InventoryItem* it = findMutable(in->uid);
    int x = 0, y = 0;
    bool rotated = false;
    if (!firstFree(*def, x, y, rotated)) return false;
    it->slot = -1;
    it->x = x;
    it->y = y;
    it->rotated = rotated;
    it->w = rotated ? def->height : def->width;
    it->h = rotated ? def->width : def->height;
    return true;
}

int Inventory::count(const std::string& id) const {
    int n = 0;
    for (const InventoryItem& it : m_items)
        if (it.id == id) n += it.count;
    return n;
}

float Inventory::weight(const ItemCatalog& catalog) const {
    float kg = 0.0f;
    for (const InventoryItem& it : m_items)
        if (const ItemDef* d = catalog.find(it.id)) kg += d->weight * static_cast<float>(it.count);
    return kg;
}

bool Inventory::sort(const ItemCatalog& catalog) {
    std::vector<InventoryItem> before = m_items;
    std::vector<size_t> order;
    for (size_t k = 0; k < m_items.size(); ++k)
        if (m_items[k].slot < 0) order.push_back(k);
    // Biggest first, then by category and name, so like sits with like.
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const ItemDef* da = catalog.find(m_items[a].id);
        const ItemDef* db = catalog.find(m_items[b].id);
        const int sa = da ? da->width * da->height : 1, sb = db ? db->width * db->height : 1;
        if (sa != sb) return sa > sb;
        if (da && db && da->category != db->category) return da->category < db->category;
        return m_items[a].id < m_items[b].id;
    });
    // Everything out of the grid, then back in that order.
    for (size_t k : order) m_items[k].slot = 0x7fff;
    for (size_t k : order) {
        InventoryItem& it = m_items[k];
        const ItemDef* def = catalog.find(it.id);
        bool rotated = false;
        it.slot = -1;
        if (!def || !firstFree(*def, it.x, it.y, rotated, it.uid)) {
            m_items = std::move(before);
            return false;
        }
        it.rotated = rotated;
        it.w = rotated ? def->height : def->width;
        it.h = rotated ? def->width : def->height;
    }
    return true;
}

nlohmann::json Inventory::save() const {
    nlohmann::json items = nlohmann::json::array();
    for (const InventoryItem& it : m_items) {
        nlohmann::json j{ { "id", it.id }, { "count", it.count } };
        if (it.slot >= 0) j["slot"] = kSlotKeys[it.slot];
        else {
            j["x"] = it.x;
            j["y"] = it.y;
            if (it.rotated) j["rotated"] = true;
        }
        items.push_back(std::move(j));
    }
    return { { "columns", m_cols }, { "rows", m_rows }, { "items", std::move(items) } };
}

int Inventory::load(const ItemCatalog& catalog, const nlohmann::json& data) {
    m_items.clear();
    int dropped = 0;
    if (!data.is_object() || !data.contains("items") || !data["items"].is_array()) return 0;
    for (const nlohmann::json& j : data["items"]) {
        try {
            const std::string id = j.is_object() ? j.value("id", "") : "";
            const ItemDef* def = catalog.find(id);
            if (!def) {
                ++dropped;
                continue;
            }
            InventoryItem it;
            it.uid = m_nextUid++;
            it.id = id;
            it.count = std::clamp(j.value("count", 1), 1, def->maxStack);
            if (j.contains("slot") && j["slot"].is_string()) {
                const int slot = slotFromKey(j["slot"].get<std::string>());
                if (slot < 0 || !(def->equipSlots & (1u << static_cast<uint32_t>(slot))) || equipped(static_cast<EquipSlot>(slot))) {
                    ++dropped;
                    continue;
                }
                it.slot = slot;
                it.x = it.y = -1;
                m_items.push_back(std::move(it));
                continue;
            }
            it.rotated = j.value("rotated", false);
            it.x = j.value("x", 0);
            it.y = j.value("y", 0);
            if (!fits(*def, it.x, it.y, it.rotated)) {
                ++dropped;
                continue;
            }
            it.w = it.rotated ? def->height : def->width;
            it.h = it.rotated ? def->width : def->height;
            m_items.push_back(std::move(it));
        } catch (const nlohmann::json::exception&) { // a field of the wrong kind: this item only
            ++dropped;
        }
    }
    return dropped;
}

float loadSpeedFactor(float weight, float maxWeight) {
    if (maxWeight <= 0.0f) return 1.0f;
    const float share = weight / maxWeight;
    if (share <= 0.5f) return 1.0f;
    if (share <= 1.0f) return 1.0f - (share - 0.5f) * 0.8f; // 1 at half, 0.6 at the limit
    return 0.35f;
}

} // namespace khy
