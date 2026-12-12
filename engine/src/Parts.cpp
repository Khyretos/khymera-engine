#include "khy/Parts.h"
#include "khy/Log.h"
#include "khy/Isolation.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace khy::parts {

using json = nlohmann::ordered_json; // parts stay in the order they were added

const char* fieldTypeName(FieldType t) {
    switch (t) {
    case FieldType::Bool: return "bool";
    case FieldType::Int: return "int";
    case FieldType::Float: return "float";
    case FieldType::String: return "string";
    case FieldType::Vec3: return "vec3";
    case FieldType::Colour: return "colour";
    default: return "enum";
    }
}

int KindDesc::find(const std::string& field) const {
    for (size_t i = 0; i < fields.size(); ++i)
        if (fields[i].name == field) return int(i);
    return -1;
}

const Part* Thing::find(const std::string& kind) const {
    for (const Part& p : parts)
        if (p.kind == kind) return &p;
    return nullptr;
}
Part* Thing::find(const std::string& kind) {
    for (Part& p : parts)
        if (p.kind == kind) return &p;
    return nullptr;
}

std::string valueText(const Value& v) {
    std::ostringstream o;
    if (const auto* b = std::get_if<bool>(&v)) o << (*b ? "true" : "false");
    else if (const auto* i = std::get_if<int64_t>(&v)) o << *i;
    else if (const auto* d = std::get_if<double>(&v)) o << *d;
    else if (const auto* s = std::get_if<std::string>(&v)) o << *s;
    else {
        const glm::vec3& g = std::get<glm::vec3>(v);
        o << "(" << g.x << ", " << g.y << ", " << g.z << ")";
    }
    return o.str();
}

namespace {

bool hasRange(const FieldDesc& f) { return f.max > f.min; }
double clampTo(const FieldDesc& f, double v) { return hasRange(f) ? std::clamp(v, f.min, f.max) : v; }

bool toNumber(const Value& v, double& out) {
    if (const auto* d = std::get_if<double>(&v)) out = *d;
    else if (const auto* i = std::get_if<int64_t>(&v)) out = double(*i);
    else return false;
    return std::isfinite(out);
}

} // namespace

bool fitValue(const FieldDesc& f, const Value& in, Value& out) {
    double n = 0.0;
    switch (f.type) {
    case FieldType::Bool:
        if (const auto* b = std::get_if<bool>(&in)) out = *b;
        else if (toNumber(in, n)) out = n != 0.0;
        else return false;
        return true;
    case FieldType::Int:
        if (!toNumber(in, n)) return false;
        out = int64_t(std::llround(clampTo(f, n)));
        return true;
    case FieldType::Float:
        if (!toNumber(in, n)) return false;
        out = clampTo(f, n);
        return true;
    case FieldType::String:
        if (const auto* s = std::get_if<std::string>(&in)) out = *s;
        else return false;
        return true;
    case FieldType::Vec3:
    case FieldType::Colour: {
        const auto* g = std::get_if<glm::vec3>(&in);
        if (!g) return false;
        glm::vec3 r = *g;
        const double lo = f.type == FieldType::Colour ? 0.0 : f.min, hi = f.type == FieldType::Colour ? std::max(1.0, f.max) : f.max; // a light's colour may pass 1
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(r[i])) return false;
            if (hi > lo) r[i] = float(std::clamp(double(r[i]), lo, hi));
        }
        out = r;
        return true;
    }
    default: { // Enum: a word, or the number of one
        if (const auto* s = std::get_if<std::string>(&in)) {
            if (std::find(f.options.begin(), f.options.end(), *s) == f.options.end()) return false;
            out = *s;
            return true;
        }
        if (toNumber(in, n) && n >= 0 && size_t(n) < f.options.size()) {
            out = f.options[size_t(n)];
            return true;
        }
        return false;
    }
    }
}

namespace {

json valueJson(const Value& v) {
    if (const auto* b = std::get_if<bool>(&v)) return *b;
    if (const auto* i = std::get_if<int64_t>(&v)) return *i;
    if (const auto* d = std::get_if<double>(&v)) return *d;
    if (const auto* s = std::get_if<std::string>(&v)) return *s;
    const glm::vec3& g = std::get<glm::vec3>(v);
    return json::array({ g.x, g.y, g.z });
}

// A JSON value as a Value of the field's type (or, with no field, of its own type).
bool jsonValue(const json& j, const FieldDesc* f, Value& out) {
    Value raw;
    if (j.is_boolean()) raw = j.get<bool>();
    else if (j.is_number_integer()) raw = j.get<int64_t>();
    else if (j.is_number()) raw = j.get<double>();
    else if (j.is_string()) raw = j.get<std::string>();
    else if (j.is_array() && j.size() == 3 && j[0].is_number() && j[1].is_number() && j[2].is_number()) raw = glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
    else return false;
    if (!f) {
        out = raw;
        return true;
    }
    return fitValue(*f, raw, out);
}

bool sameValue(const Value& a, const Value& b) { return a == b; }

} // namespace

bool Store::registerKind(KindDesc kind) {
    auto fail = [&](const std::string& why) {
        lastProblem = "kind \"" + kind.name + "\": " + why;
        return false;
    };
    if (kind.name.empty()) return fail("no name");
    if (this->kind(kind.name)) return fail("the name is taken");
    for (size_t i = 0; i < kind.fields.size(); ++i) {
        FieldDesc& f = kind.fields[i];
        if (f.name.empty()) return fail("a field has no name");
        for (size_t k = 0; k < i; ++k)
            if (kind.fields[k].name == f.name) return fail("two fields are called \"" + f.name + "\"");
        if (f.syncBits < 0 || f.syncBits > 32) return fail("field \"" + f.name + "\": syncBits is 0 to 32");
        if (f.type == FieldType::Enum) {
            if (f.options.empty()) return fail("enum field \"" + f.name + "\" has no options");
            if (!std::holds_alternative<std::string>(f.def) || std::find(f.options.begin(), f.options.end(), std::get<std::string>(f.def)) == f.options.end()) f.def = f.options.front();
        }
        if (f.type == FieldType::String && !std::holds_alternative<std::string>(f.def)) f.def = std::string();
        if (f.type == FieldType::Bool && !std::holds_alternative<bool>(f.def)) f.def = false;
        if (f.type == FieldType::Vec3 || f.type == FieldType::Colour) {
            if (!std::holds_alternative<glm::vec3>(f.def)) f.def = glm::vec3(0.0f);
        }
        if (f.type == FieldType::Float && !std::holds_alternative<double>(f.def)) f.def = 0.0;
        if (f.type == FieldType::Int && !std::holds_alternative<int64_t>(f.def)) f.def = int64_t(0);
        Value fitted;
        if (!fitValue(f, f.def, fitted)) return fail("field \"" + f.name + "\": the default does not fit");
        f.def = fitted;
        if (f.syncBits > 0 && (f.type == FieldType::Float || f.type == FieldType::Int || f.type == FieldType::Vec3) && !hasRange(f)) return fail("field \"" + f.name + "\" is synced but has no range");
    }
    m_kinds.push_back(std::move(kind));
    return true;
}

const KindDesc* Store::kind(const std::string& name) const {
    for (const KindDesc& k : m_kinds)
        if (k.name == name) return &k;
    return nullptr;
}

std::vector<std::string> Store::kindNames() const {
    std::vector<std::string> out;
    out.reserve(m_kinds.size());
    for (const KindDesc& k : m_kinds) out.push_back(k.name);
    return out;
}

ThingId Store::create(const std::string& name) {
    const ThingId id = m_next++;
    Thing t;
    t.id = id;
    t.name = name;
    m_things[id] = std::move(t);
    if (onChange) onChange(id, {}, Change::ThingAdded);
    return id;
}

bool Store::createWithId(ThingId id, const std::string& name) {
    if (id == 0 || m_things.count(id)) return false;
    Thing t;
    t.id = id;
    t.name = name;
    m_things[id] = std::move(t);
    m_next = std::max(m_next, id + 1);
    if (onChange) onChange(id, {}, Change::ThingAdded);
    return true;
}

bool Store::destroy(ThingId id) {
    const auto it = m_things.find(id);
    if (it == m_things.end()) return false;
    const std::vector<Part> parts = it->second.parts;
    for (auto p = parts.rbegin(); p != parts.rend(); ++p) removePart(id, p->kind);
    m_things.erase(id);
    if (onChange) onChange(id, {}, Change::ThingRemoved);
    return true;
}

const Thing* Store::get(ThingId id) const {
    const auto it = m_things.find(id);
    return it == m_things.end() ? nullptr : &it->second;
}

ThingId Store::find(const std::string& name) const {
    for (const auto& [id, t] : m_things)
        if (t.name == name) return id;
    return 0;
}

std::vector<ThingId> Store::ids() const {
    std::vector<ThingId> out;
    out.reserve(m_things.size());
    for (const auto& [id, t] : m_things) out.push_back(id);
    return out;
}

bool Store::rename(ThingId id, const std::string& name) {
    const auto it = m_things.find(id);
    if (it == m_things.end()) return false;
    it->second.name = name;
    return true;
}

void Store::index(ThingId id, const std::string& kind, bool add) {
    auto& list = m_byKind[kind];
    const auto at = std::lower_bound(list.begin(), list.end(), id);
    if (add) {
        if (at == list.end() || *at != id) list.insert(at, id);
    } else if (at != list.end() && *at == id) {
        list.erase(at);
    }
}

bool Store::addPart(ThingId id, const std::string& kindName, const std::map<std::string, Value>& values) {
    const auto it = m_things.find(id);
    const KindDesc* k = kind(kindName);
    if (it == m_things.end()) {
        lastProblem = "no thing " + std::to_string(id);
        return false;
    }
    if (!k) {
        lastProblem = "no kind of part called \"" + kindName + "\"";
        return false;
    }
    if (it->second.find(kindName)) {
        lastProblem = "the thing already has a \"" + kindName + "\" part";
        return false;
    }
    Part p;
    p.kind = kindName;
    for (const FieldDesc& f : k->fields) p.values[f.name] = f.def;
    for (const auto& [name, v] : values) {
        const int fi = k->find(name);
        if (fi < 0) {
            if (!k->open) {
                lastProblem = "\"" + kindName + "\" has no field \"" + name + "\"";
                return false;
            }
            p.values[name] = v;
            continue;
        }
        Value fitted;
        if (!fitValue(k->fields[size_t(fi)], v, fitted)) {
            lastProblem = "\"" + kindName + "." + name + "\": " + valueText(v) + " does not fit a " + fieldTypeName(k->fields[size_t(fi)].type);
            return false;
        }
        p.values[name] = fitted;
    }
    it->second.parts.push_back(std::move(p));
    index(id, kindName, true);
    if (onChange) onChange(id, kindName, Change::PartAdded);
    return true;
}

bool Store::removePart(ThingId id, const std::string& kindName) {
    const auto it = m_things.find(id);
    if (it == m_things.end()) return false;
    auto& parts = it->second.parts;
    const auto p = std::find_if(parts.begin(), parts.end(), [&](const Part& x) { return x.kind == kindName; });
    if (p == parts.end()) return false;
    parts.erase(p);
    index(id, kindName, false);
    if (onChange) onChange(id, kindName, Change::PartRemoved);
    return true;
}

bool Store::setField(ThingId id, const std::string& kindName, const std::string& field, const Value& value) {
    const auto it = m_things.find(id);
    const KindDesc* k = kind(kindName);
    if (it == m_things.end() || !k) return false;
    Part* part = it->second.find(kindName);
    if (!part) {
        lastProblem = "the thing has no \"" + kindName + "\" part";
        return false;
    }
    const int fi = k->find(field);
    Value fitted = value;
    if (fi >= 0) {
        if (!fitValue(k->fields[size_t(fi)], value, fitted)) {
            lastProblem = "\"" + kindName + "." + field + "\": " + valueText(value) + " does not fit a " + fieldTypeName(k->fields[size_t(fi)].type);
            return false;
        }
    } else if (!k->open) {
        lastProblem = "\"" + kindName + "\" has no field \"" + field + "\"";
        return false;
    }
    const auto old = part->values.find(field);
    if (old != part->values.end() && sameValue(old->second, fitted)) return true;
    part->values[field] = fitted;
    if (onChange) onChange(id, kindName, Change::PartSet);
    return true;
}

bool Store::hasPart(ThingId id, const std::string& kindName) const {
    const Thing* t = get(id);
    return t && t->find(kindName);
}

bool Store::getField(ThingId id, const std::string& kindName, const std::string& field, Value& out) const {
    const Thing* t = get(id);
    const Part* p = t ? t->find(kindName) : nullptr;
    if (!p) return false;
    const auto v = p->values.find(field);
    if (v == p->values.end()) return false;
    out = v->second;
    return true;
}

std::vector<ThingId> Store::with(const std::vector<std::string>& kinds) const {
    if (kinds.empty()) return ids();
    const std::vector<ThingId>* smallest = nullptr;
    static const std::vector<ThingId> none;
    for (const std::string& k : kinds) {
        const auto it = m_byKind.find(k);
        if (it == m_byKind.end() || it->second.empty()) return {};
        if (!smallest || it->second.size() < smallest->size()) smallest = &it->second;
    }
    if (!smallest) return {};
    std::vector<ThingId> out;
    for (ThingId id : *smallest) {
        bool all = true;
        for (const std::string& k : kinds) {
            const auto& list = m_byKind.at(k);
            if (&list != smallest && !std::binary_search(list.begin(), list.end(), id)) {
                all = false;
                break;
            }
        }
        if (all) out.push_back(id);
    }
    (void)none;
    return out;
}

size_t Store::count(const std::string& kind) const {
    const auto it = m_byKind.find(kind);
    return it == m_byKind.end() ? 0 : it->second.size();
}

std::string Store::toJson() const {
    json j;
    j["version"] = 1;
    j["things"] = json::array();
    for (const auto& [id, t] : m_things) {
        json o;
        o["id"] = id;
        if (!t.name.empty()) o["name"] = t.name;
        json parts = json::object();
        for (const Part& p : t.parts) {
            json po = json::object();
            for (const auto& [name, v] : p.values) po[name] = valueJson(v);
            parts[p.kind] = po;
        }
        o["parts"] = parts;
        j["things"].push_back(o);
    }
    return j.dump(2) + "\n";
}

void Store::clearThings() {
    for (ThingId id : ids()) destroy(id);
    m_next = 1;
}

bool Store::fromJson(const std::string& text, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        lastProblem = why;
        return false;
    };
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not JSON, or not an object");
    struct Read {
        ThingId id;
        std::string name;
        std::vector<Part> parts;
    };
    std::vector<Read> read;
    std::set<ThingId> seen;
    if (const auto it = j.find("things"); it != j.end()) {
        if (!it->is_array()) return fail("\"things\" is not a list");
        for (const json& o : *it) {
            if (!o.is_object() || !o.contains("id") || !o["id"].is_number_unsigned()) return fail("a thing has no id");
            Read r;
            r.id = o["id"].get<ThingId>();
            if (r.id == 0 || !seen.insert(r.id).second) return fail("thing id " + std::to_string(r.id) + " is 0 or used twice");
            r.name = o.value("name", std::string());
            if (const auto ps = o.find("parts"); ps != o.end()) {
                if (!ps->is_object()) return fail("thing " + std::to_string(r.id) + ": \"parts\" is not an object");
                for (const auto& [kindName, po] : ps->items()) {
                    const KindDesc* k = kind(kindName);
                    if (!k) return fail("thing " + std::to_string(r.id) + ": no kind of part called \"" + kindName + "\"");
                    if (!po.is_object()) return fail("thing " + std::to_string(r.id) + "." + kindName + " is not an object");
                    Part p;
                    p.kind = kindName;
                    for (const FieldDesc& f : k->fields) p.values[f.name] = f.def;
                    for (const auto& [fname, fv] : po.items()) {
                        const int fi = k->find(fname);
                        if (fi < 0 && !k->open) continue; // a field a newer version had: left out quietly
                        Value v;
                        if (!jsonValue(fv, fi >= 0 ? &k->fields[size_t(fi)] : nullptr, v)) return fail("thing " + std::to_string(r.id) + "." + kindName + "." + fname + " does not fit");
                        p.values[fname] = v;
                    }
                    r.parts.push_back(std::move(p));
                }
            }
            read.push_back(std::move(r));
        }
    }
    clearThings();
    for (Read& r : read) {
        if (!createWithId(r.id, r.name)) continue; // a twin of an earlier id (or id 0): its parts would have joined the first thing
        Thing& t = m_things[r.id];
        for (Part& p : r.parts) {
            const std::string kindName = p.kind;
            t.parts.push_back(std::move(p));
            index(r.id, kindName, true);
            if (onChange) onChange(r.id, kindName, Change::PartAdded);
        }
    }
    return true;
}

bool Store::load(const std::string& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return true; // no file: no things
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file + ": can't open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return fromJson(ss.str(), error);
}

bool Store::save(const std::string& file, std::string* error) const {
    std::error_code ec;
    if (const auto parent = std::filesystem::path(file).parent_path(); !parent.empty()) khy::isolation::makeFolders(parent, ec);
    const std::string temp = file + ".tmp";
    {
        khy::isolation::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << toJson();
        if (!out) {
            if (error) *error = temp + ": can't write";
            return false;
        }
    }
    khy::isolation::rename(temp, file, ec);
    if (ec) {
        if (error) *error = file + ": " + ec.message();
        return false;
    }
    return true;
}

namespace {
FieldDesc field(const char* name, FieldType type, Value def, const char* tip, double lo = 0.0, double hi = 0.0, int bits = 0, const char* unit = "") {
    FieldDesc f;
    f.name = name;
    f.type = type;
    f.def = std::move(def);
    f.tip = tip;
    f.min = lo;
    f.max = hi;
    f.syncBits = bits;
    f.unit = unit;
    return f;
}
FieldDesc choice(const char* name, std::vector<std::string> options, const char* tip) {
    FieldDesc f;
    f.name = name;
    f.type = FieldType::Enum;
    f.options = std::move(options);
    f.tip = tip;
    f.syncBits = 8;
    return f;
}
} // namespace

void registerBuiltinKinds(Store& store) {
    using FT = FieldType;
    auto registerKind = [&store](KindDesc kind) { // a built-in kind that does not register is a bug in this table: say so
        const std::string name = kind.name;
        if (!store.registerKind(std::move(kind))) log::get("Parts")->error("built-in part kind \"{}\" did not register: {}", name, store.lastProblem);
    };
    KindDesc t;
    t.name = "transform";
    t.tip = "Where the thing is: its place, turn and size. Its other parts (a model, a light, a trigger area) follow it.";
    t.fields = { field("pos", FT::Vec3, glm::vec3(0.0f), "The place, in metres.", -4096, 4096, 20, "m"), field("yaw", FT::Float, 0.0, "Turn about up.", -180, 180, 12, "deg"),
                 field("scale", FT::Float, 1.0, "Size, 1 is as made.", 0.01, 100, 12) };
    registerKind(t);
    KindDesc m;
    m.name = "model";
    m.tip = "A model standing at the thing's place.";
    m.fields = { field("asset", FT::String, std::string(), "What models.load takes: \"POLYGON_Dungeon/SM_Wep_Torch_01\" or \"models/lantern.glb\"."), field("tint", FT::Colour, glm::vec3(1.0f), "Multiplies the model's colours.", 0, 1, 8),
                 field("visible", FT::Bool, true, "Shown or hidden.") };
    m.fields[0].syncBits = 1; // sent whole
    m.fields[2].syncBits = 1;
    registerKind(m);
    KindDesc b;
    b.name = "body";
    b.tip = "A physics body: its shape and weight (the physics system keeps the real body).";
    b.fields = { choice("shape", { "box", "sphere", "capsule" }, "The shape."), field("size", FT::Vec3, glm::vec3(1.0f), "Box: width, height, depth; sphere and capsule: radius in x, capsule height in y.", 0.01, 500, 16, "m"),
                 field("mass", FT::Float, 1.0, "Kilograms; 0 never moves.", 0, 100000, 16, "kg"), field("static", FT::Bool, false, "Fixed in place.") };
    b.fields[3].syncBits = 1;
    registerKind(b);
    KindDesc l;
    l.name = "light";
    l.tip = "A point light at the thing's place.";
    l.fields = { field("color", FT::Colour, glm::vec3(1.0f, 0.72f, 0.42f), "The light's colour.", 0, 1, 8), field("intensity", FT::Float, 2.0, "How bright.", 0, 50, 12), field("range", FT::Float, 6.0, "Where it fades out, in metres.", 0.1, 500, 12, "m"),
                 field("shadows", FT::Bool, false, "Casts shadows (costs more).") };
    l.fields[3].syncBits = 1;
    registerKind(l);
    KindDesc z;
    z.name = "zone";
    z.tip = "A trigger area at the thing's place (docs/ZONES.md): tells when something goes in and comes out.";
    z.fields = { choice("shape", { "box", "sphere", "capsule" }, "The shape."), field("size", FT::Vec3, glm::vec3(2.0f), "Box: width, height, depth.", 0.05, 1000, 16, "m"), field("radius", FT::Float, 1.0, "Sphere and capsule.", 0.05, 500, 14, "m"),
                 field("height", FT::Float, 2.0, "Capsule: the whole height.", 0.1, 500, 14, "m"), field("who", FT::String, std::string(), "Kinds that count (player body agent); empty is all."),
                 field("enabled", FT::Bool, true, "A switched-off zone holds nothing.") };
    z.fields[4].syncBits = 1;
    z.fields[5].syncBits = 1;
    registerKind(z);
    KindDesc s;
    s.name = "state";
    s.tip = "Script state: any field a script sets (numbers, words, yes or no, vectors), kept with the thing and sent with it.";
    s.open = true;
    registerKind(s);
}

} // namespace khy::parts
