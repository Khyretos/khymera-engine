#include "kke/Isolation.h"
#include "kke/ClothEdits.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

namespace kke {

ClothTune clothTuneOf(const ClothDesc& desc) {
    ClothTune t;
    t.fabric = desc.fabric;
    t.gravity = desc.gravity;
    t.wind = desc.wind;
    t.backStop = desc.backStop;
    return t;
}

void applyClothTune(ClothDesc& desc, const ClothTune& tune) {
    desc.fabric = tune.fabric;
    desc.gravity = tune.gravity;
    desc.wind = tune.wind;
    desc.backStop = tune.backStop;
}

namespace {

// Every number of a Fabric with its JSON name: one list for reading,
// writing, comparing and the C++ snippet, so a new field can't be missed in one of them.
template <class F>
void eachNumber(Fabric& f, F&& visit) {
    visit("density", f.density);
    visit("stretch", f.stretch);
    visit("shear", f.shear);
    visit("bend", f.bend);
    visit("damping", f.damping);
    visit("airDrag", f.airDrag);
    visit("friction", f.friction);
    visit("thickness", f.thickness);
    visit("maxStretch", f.maxStretch);
    visit("roughness", f.roughness);
    visit("sheen", f.sheen);
    visit("weaveScale", f.weaveScale);
    visit("fuzz", f.fuzz);
    visit("specular", f.specular);
}

nlohmann::json vec(const glm::vec3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
glm::vec3 vecOf(const nlohmann::json& j, const glm::vec3& fallback) {
    if (!j.is_array() || j.size() != 3) return fallback;
    for (const auto& x : j)
        if (!x.is_number()) return fallback;
    return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

nlohmann::json toJ(const ClothTune& t) {
    nlohmann::json f;
    Fabric fabric = t.fabric;
    f["name"] = fabric.name;
    eachNumber(fabric, [&](const char* name, float& v) { f[name] = v; });
    f["iterations"] = fabric.iterations;
    f["weave"] = fabric.weave;
    f["color"] = vec(fabric.color);
    f["sheenColor"] = vec(fabric.sheenColor);
    nlohmann::json j;
    j["fabric"] = f;
    j["gravity"] = t.gravity;
    j["wind"] = t.wind;
    j["backStop"] = t.backStop;
    return j;
}

ClothTune fromJ(const nlohmann::json& j) {
    ClothTune t;
    if (const auto f = j.find("fabric"); f != j.end() && f->is_object()) {
        // The preset first, then every number the file has: a file from before a field existed keeps the preset's.
        t.fabric = clothFabric(f->value("name", std::string("cotton")));
        eachNumber(t.fabric, [&](const char* name, float& v) {
            if (const auto x = f->find(name); x != f->end() && x->is_number()) v = x->get<float>();
        });
        if (const auto x = f->find("iterations"); x != f->end() && x->is_number_integer()) t.fabric.iterations = std::max(1, x->get<int>());
        if (const auto x = f->find("weave"); x != f->end() && x->is_number_integer()) t.fabric.weave = x->get<int>();
        if (const auto x = f->find("color"); x != f->end()) t.fabric.color = vecOf(*x, t.fabric.color);
        if (const auto x = f->find("sheenColor"); x != f->end()) t.fabric.sheenColor = vecOf(*x, t.fabric.sheenColor);
    }
    t.gravity = j.value("gravity", t.gravity);
    t.wind = j.value("wind", t.wind);
    t.backStop = j.value("backStop", t.backStop);
    return t;
}

} // namespace

bool operator==(const ClothTune& a, const ClothTune& b) {
    if (a.gravity != b.gravity || a.wind != b.wind || a.backStop != b.backStop) return false;
    Fabric x = a.fabric, y = b.fabric;
    if (x.name != y.name || x.iterations != y.iterations || x.weave != y.weave || x.color != y.color || x.sheenColor != y.sheenColor) return false;
    bool same = true;
    std::vector<float> ys;
    eachNumber(y, [&](const char*, float& v) { ys.push_back(v); });
    size_t i = 0;
    eachNumber(x, [&](const char*, float& v) { same = same && v == ys[i++]; });
    return same;
}

std::string ClothEdits::toJson() const {
    nlohmann::json j;
    j["version"] = 1;
    j["cloths"] = nlohmann::json::object();
    for (const auto& [name, tune] : cloths) j["cloths"][name] = toJ(tune);
    return j.dump(2) + "\n";
}

bool ClothEdits::fromJson(const std::string& text, std::string* error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not JSON, or not an object";
        return false;
    }
    std::map<std::string, ClothTune> read;
    if (const auto c = j.find("cloths"); c != j.end() && c->is_object())
        for (const auto& [name, tune] : c->items())
            if (tune.is_object() && !name.empty()) read[name] = fromJ(tune);
    cloths = std::move(read);
    return true;
}

bool ClothEdits::load(const std::filesystem::path& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        cloths.clear();
        return true;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + file.string();
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string why;
    if (!fromJson(ss.str(), &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    return true;
}

bool ClothEdits::save(const std::filesystem::path& file, std::string* error) const {
    const std::filesystem::path tmp = file.string() + ".tmp";
    {
        kke::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "can't write " + tmp.string();
            return false;
        }
        out << toJson();
        if (!out) {
            if (error) *error = "writing " + tmp.string() + " failed";
            return false;
        }
    }
    std::error_code ec;
    kke::isolation::rename(tmp, file, ec); // whole or not at all
    if (ec) {
        if (error) *error = "can't replace " + file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

bool ClothEdits::apply(ClothDesc& desc) const {
    if (desc.name.empty()) return false;
    const auto it = cloths.find(desc.name);
    if (it == cloths.end()) return false;
    applyClothTune(desc, it->second);
    return true;
}

namespace {
std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.4gf", double(v));
    std::string s = b;
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) s.insert(s.size() - 1, ".0");
    return s;
}
std::string vecCpp(const glm::vec3& v) { return "{ " + num(v.x) + ", " + num(v.y) + ", " + num(v.z) + " }"; }
} // namespace

std::string clothTuneCpp(const ClothTune& tune, const std::string& desc) {
    std::string out = desc + ".fabric = kke::clothFabric(\"" + tune.fabric.name + "\");\n";
    Fabric preset = clothFabric(tune.fabric.name);
    Fabric now = tune.fabric;
    std::vector<float> was;
    eachNumber(preset, [&](const char*, float& v) { was.push_back(v); });
    size_t i = 0;
    eachNumber(now, [&](const char* name, float& v) {
        if (v != was[i]) out += desc + ".fabric." + name + " = " + num(v) + ";\n";
        ++i;
    });
    if (now.iterations != preset.iterations) out += desc + ".fabric.iterations = " + std::to_string(now.iterations) + ";\n";
    if (now.weave != preset.weave) out += desc + ".fabric.weave = " + std::to_string(now.weave) + ";\n";
    if (now.color != preset.color) out += desc + ".fabric.color = " + vecCpp(now.color) + ";\n";
    if (now.sheenColor != preset.sheenColor) out += desc + ".fabric.sheenColor = " + vecCpp(now.sheenColor) + ";\n";
    const ClothDesc defaults;
    if (tune.gravity != defaults.gravity) out += desc + ".gravity = " + num(tune.gravity) + ";\n";
    if (tune.wind != defaults.wind) out += desc + ".wind = " + num(tune.wind) + ";\n";
    if (tune.backStop != defaults.backStop) out += desc + ".backStop = " + num(tune.backStop) + ";\n";
    return out;
}

} // namespace kke
