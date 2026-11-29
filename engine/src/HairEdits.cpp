#include "khy/Isolation.h"
#include "khy/HairEdits.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

namespace khy {

HairTune hairTuneOf(const HairDesc& desc) {
    const HairStyle& s = desc.style;
    HairTune t;
    t.stretch = s.stretch;
    t.bend = s.bend;
    t.stiffRoot = s.stiffRoot;
    t.density = s.density;
    t.damping = s.damping;
    t.airDrag = s.airDrag;
    t.friction = s.friction;
    t.thickness = s.thickness;
    t.hold = s.hold;
    t.maxStretch = s.maxStretch;
    t.gravity = s.gravity;
    t.iterations = s.iterations;
    t.volume = s.volume;
    t.cohesion = s.cohesion;
    t.wind = desc.wind;
    return t;
}

void applyHairTune(HairDesc& desc, const HairTune& t) {
    HairStyle& s = desc.style;
    s.stretch = t.stretch;
    s.bend = t.bend;
    s.stiffRoot = t.stiffRoot;
    s.density = t.density;
    s.damping = t.damping;
    s.airDrag = t.airDrag;
    s.friction = t.friction;
    s.thickness = t.thickness;
    s.hold = t.hold;
    s.maxStretch = t.maxStretch;
    s.gravity = t.gravity;
    s.iterations = t.iterations;
    s.volume = t.volume;
    s.cohesion = t.cohesion;
    desc.wind = t.wind;
}

namespace {

// Every number of a tune with its JSON name: one list for reading, writing,
// comparing and the C++ snippet, so a new field can't be missed in one of them.
template <class T, class F>
void eachNumber(T& t, F&& visit) {
    visit("stretch", t.stretch);
    visit("bend", t.bend);
    visit("stiffRoot", t.stiffRoot);
    visit("density", t.density);
    visit("damping", t.damping);
    visit("airDrag", t.airDrag);
    visit("friction", t.friction);
    visit("thickness", t.thickness);
    visit("hold", t.hold);
    visit("maxStretch", t.maxStretch);
    visit("gravity", t.gravity);
    visit("volume", t.volume);
    visit("cohesion", t.cohesion);
}

nlohmann::json toJ(HairTune t) {
    nlohmann::json j;
    eachNumber(t, [&](const char* name, float& v) { j[name] = v; });
    j["iterations"] = t.iterations;
    j["wind"] = t.wind;
    return j;
}

HairTune fromJ(const nlohmann::json& j) {
    HairTune t;
    // Every number the file has; a file from before a field existed keeps the default.
    eachNumber(t, [&](const char* name, float& v) {
        if (const auto x = j.find(name); x != j.end() && x->is_number()) v = x->get<float>();
    });
    if (const auto x = j.find("iterations"); x != j.end() && x->is_number_integer()) t.iterations = std::max(1, x->get<int>());
    t.wind = j.value("wind", t.wind);
    return t;
}

std::string num(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.4gf", double(v));
    std::string s = b;
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) s.insert(s.size() - 1, ".0");
    return s;
}

} // namespace

bool operator==(const HairTune& a, const HairTune& b) {
    HairTune x = a, y = b;
    if (x.iterations != y.iterations || x.wind != y.wind) return false;
    std::vector<float> ys;
    eachNumber(y, [&](const char*, float& v) { ys.push_back(v); });
    bool same = true;
    size_t i = 0;
    eachNumber(x, [&](const char*, float& v) { same = same && v == ys[i++]; });
    return same;
}

std::string HairEdits::toJson() const {
    nlohmann::json j;
    j["version"] = 1;
    j["hairs"] = nlohmann::json::object();
    for (const auto& [name, tune] : hairs) j["hairs"][name] = toJ(tune);
    return j.dump(2) + "\n";
}

bool HairEdits::fromJson(const std::string& text, std::string* error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not JSON, or not an object";
        return false;
    }
    std::map<std::string, HairTune> read;
    if (const auto h = j.find("hairs"); h != j.end() && h->is_object())
        for (const auto& [name, tune] : h->items())
            if (tune.is_object() && !name.empty()) read[name] = fromJ(tune);
    hairs = std::move(read);
    return true;
}

bool HairEdits::load(const std::filesystem::path& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        hairs.clear();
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

bool HairEdits::save(const std::filesystem::path& file, std::string* error) const {
    const std::filesystem::path tmp = file.string() + ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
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
    khy::isolation::rename(tmp, file, ec); // whole or not at all
    if (ec) {
        if (error) *error = "can't replace " + file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

bool HairEdits::apply(HairDesc& desc) const {
    if (desc.name.empty()) return false;
    const auto it = hairs.find(desc.name);
    if (it == hairs.end()) return false;
    applyHairTune(desc, it->second);
    return true;
}

std::string hairTuneCpp(const HairTune& tune, const std::string& desc) {
    std::string out;
    HairTune now = tune;
    HairTune base = hairTuneOf(HairDesc{}); // HairStyle's own defaults
    std::vector<float> was;
    eachNumber(base, [&](const char*, float& v) { was.push_back(v); });
    size_t i = 0;
    eachNumber(now, [&](const char* name, float& v) {
        if (v != was[i]) out += desc + ".style." + name + " = " + num(v) + ";\n";
        ++i;
    });
    if (now.iterations != base.iterations) out += desc + ".style.iterations = " + std::to_string(now.iterations) + ";\n";
    if (now.wind != base.wind) out += desc + ".wind = " + num(now.wind) + ";\n";
    if (out.empty()) out = "// " + desc + ": the same as HairStyle's defaults, nothing to set\n";
    return out;
}

} // namespace khy
