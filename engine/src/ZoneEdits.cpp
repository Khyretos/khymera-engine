#include "khy/Zones.h"
#include "khy/Isolation.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace khy {

namespace {
using nlohmann::json;

json vec(const glm::vec3& v) { return json::array({ v.x, v.y, v.z }); }
glm::vec3 vecOf(const json& j, const glm::vec3& fallback) {
    if (!j.is_array() || j.size() != 3) return fallback;
    for (const auto& x : j)
        if (!x.is_number()) return fallback;
    return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

json toJ(const ZoneDesc& z) {
    json j;
    j["name"] = z.name;
    j["shape"] = zoneShapeName(z.shape);
    j["pos"] = vec(z.position);
    j["size"] = vec(z.size);
    j["radius"] = z.radius;
    j["height"] = z.height;
    j["yaw"] = z.yaw;
    j["who"] = z.who;
    return j;
}

ZoneDesc fromJ(const json& j, const ZoneDesc& base = {}) {
    ZoneDesc z = base;
    z.name = j.value("name", z.name);
    zoneShapeFromName(j.value("shape", std::string(zoneShapeName(z.shape))), z.shape);
    if (const auto p = j.find("pos"); p != j.end()) z.position = vecOf(*p, z.position);
    if (const auto s = j.find("size"); s != j.end()) z.size = vecOf(*s, z.size);
    z.radius = j.value("radius", z.radius);
    z.height = j.value("height", z.height);
    z.yaw = j.value("yaw", z.yaw);
    z.who = j.value("who", z.who);
    return z;
}
} // namespace

std::string ZoneEdits::toJson() const {
    json j;
    j["version"] = 1;
    j["added"] = json::array();
    for (const ZoneDesc& z : added) j["added"].push_back(toJ(z));
    j["changed"] = json::object();
    for (const auto& [name, z] : changed) j["changed"][name] = toJ(z);
    return j.dump(2) + "\n";
}

bool ZoneEdits::fromJson(const std::string& text, std::string* error) {
    const json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "not JSON, or not an object";
        return false;
    }
    std::vector<ZoneDesc> a;
    std::map<std::string, ZoneDesc> c;
    if (const auto it = j.find("added"); it != j.end() && it->is_array())
        for (const json& z : *it)
            if (z.is_object()) a.push_back(fromJ(z));
    if (const auto it = j.find("changed"); it != j.end() && it->is_object())
        for (const auto& [name, z] : it->items())
            if (z.is_object() && !name.empty()) {
                ZoneDesc d = fromJ(z);
                d.name = name;
                c[name] = std::move(d);
            }
    added = std::move(a);
    changed = std::move(c);
    return true;
}

bool ZoneEdits::load(const std::string& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        added.clear();
        changed.clear();
        return true;
    }
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = "can't read " + file;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string why;
    if (!fromJson(ss.str(), &why)) {
        if (error) *error = file + ": " + why;
        return false;
    }
    return true;
}

bool ZoneEdits::save(const std::string& file, std::string* error) const {
    const std::string tmp = file + ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "can't write " + tmp;
            return false;
        }
        out << toJson();
        if (!out) {
            if (error) *error = "writing " + tmp + " failed";
            return false;
        }
    }
    std::error_code ec;
    khy::isolation::rename(tmp, file, ec);
    if (ec) {
        if (error) *error = "can't replace " + file + ": " + ec.message();
        return false;
    }
    return true;
}

bool ZoneEdits::apply(ZoneDesc& desc) const {
    if (desc.name.empty()) return false;
    const auto it = changed.find(desc.name);
    if (it == changed.end()) return false;
    const std::string who = desc.who; // the filter belongs to the script
    desc = it->second;
    desc.who = who;
    return true;
}

} // namespace khy
