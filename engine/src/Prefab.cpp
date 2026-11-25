#include "kke/Prefab.h"
#include "kke/Isolation.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace kke::prefab {

namespace {
constexpr const char* kKindNames[] = { "light", "effect", "sound", "model", "socket", "origin", "prefab" };
static_assert(std::size(kKindNames) == size_t(PartKind::Count));
constexpr const char* kSuffix = ".prefab.json";

glm::vec3 vec3Of(const nlohmann::json& j, const char* key, glm::vec3 fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
    for (const auto& v : *it)
        if (!v.is_number()) return fallback;
    return { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
}
nlohmann::json arrayOf(const glm::vec3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
// Short numbers in the file: 0.6 rather than 0.6000000238418579.
float tidy(float v) { return std::round(v * 10000.0f) / 10000.0f; }
glm::vec3 tidy(const glm::vec3& v) { return { tidy(v.x), tidy(v.y), tidy(v.z) }; }
} // namespace

const char* kindName(PartKind kind) { return kind < PartKind::Count ? kKindNames[size_t(kind)] : "?"; }

bool kindFromName(const std::string& name, PartKind& out) {
    for (size_t i = 0; i < std::size(kKindNames); ++i)
        if (name == kKindNames[i]) {
            out = PartKind(i);
            return true;
        }
    return false;
}

glm::mat4 Part::local() const {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, glm::radians(rotationDegrees.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.z), glm::vec3(0.0f, 0.0f, 1.0f));
    if (kind == PartKind::Model && scale != 1.0f) m = glm::scale(m, glm::vec3(scale));
    return m;
}

int Prefab::find(const std::string& partName) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == partName) return int(i);
    return -1;
}

std::string Prefab::uniqueName(const std::string& base) const {
    if (find(base) < 0) return base;
    for (int n = 2;; ++n)
        if (const std::string s = base + std::to_string(n); find(s) < 0) return s;
}

bool fromJson(const std::string& text, Prefab& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not a JSON object");
    Prefab p;
    p.name = out.name;
    p.model = j.value("model", std::string());
    if (p.model.empty()) return fail("no \"model\" (what models.load takes)");
    p.about = j.value("about", std::string());
    if (const auto parts = j.find("parts"); parts != j.end()) {
        if (!parts->is_array()) return fail("\"parts\" is not a list");
        for (const auto& pj : *parts) {
            if (!pj.is_object()) return fail("a part is not an object");
            Part part;
            part.name = pj.value("name", std::string());
            const std::string kind = pj.value("kind", std::string());
            if (!kindFromName(kind, part.kind)) return fail("part \"" + part.name + "\": unknown kind \"" + kind + "\" (light, effect, sound, model, socket, origin, prefab)");
            if (part.name.empty()) part.name = p.uniqueName(kind);
            if (p.find(part.name) >= 0) return fail("two parts are called \"" + part.name + "\"");
            part.position = vec3Of(pj, "pos", part.position);
            part.rotationDegrees = vec3Of(pj, "rot", part.rotationDegrees);
            part.color = vec3Of(pj, "color", part.color);
            part.intensity = pj.value("intensity", part.intensity);
            part.range = pj.value("range", part.range);
            part.shadows = pj.value("shadows", part.shadows);
            part.asset = pj.value("asset", std::string());
            part.scale = pj.value("scale", part.scale);
            part.volume = pj.value("volume", part.volume);
            if ((part.kind == PartKind::Effect || part.kind == PartKind::Sound || part.kind == PartKind::Model || part.kind == PartKind::Prefab) &&
                part.asset.empty())
                return fail("part \"" + part.name + "\" (" + kind + ") has no \"asset\"");
            p.parts.push_back(std::move(part));
        }
    }
    if (const auto w = j.find("wires"); w != j.end()) {
        nlohmann::json holder;
        holder["wires"] = *w;
        WireSet set;
        if (std::string why; !set.fromJson(holder.dump(), &why)) return fail("\"wires\": " + why);
        p.wires = std::move(set.wires);
    }
    out = std::move(p);
    return true;
}

std::string toJson(const Prefab& prefab) {
    nlohmann::ordered_json j;
    j["model"] = prefab.model;
    if (!prefab.about.empty()) j["about"] = prefab.about;
    nlohmann::ordered_json parts = nlohmann::ordered_json::array();
    const Part defaults;
    for (const Part& part : prefab.parts) {
        nlohmann::ordered_json pj;
        pj["name"] = part.name;
        pj["kind"] = kindName(part.kind);
        pj["pos"] = arrayOf(tidy(part.position));
        if (part.rotationDegrees != glm::vec3(0.0f)) pj["rot"] = arrayOf(tidy(part.rotationDegrees));
        switch (part.kind) {
        case PartKind::Light:
            pj["color"] = arrayOf(tidy(part.color));
            pj["intensity"] = tidy(part.intensity);
            pj["range"] = tidy(part.range);
            if (part.shadows) pj["shadows"] = true;
            break;
        case PartKind::Effect:
        case PartKind::Model:
        case PartKind::Prefab:
            pj["asset"] = part.asset;
            if (part.scale != defaults.scale) pj["scale"] = tidy(part.scale);
            break;
        case PartKind::Sound:
            pj["asset"] = part.asset;
            if (part.volume != defaults.volume) pj["volume"] = tidy(part.volume);
            break;
        default: break;
        }
        parts.push_back(std::move(pj));
    }
    j["parts"] = std::move(parts);
    if (!prefab.wires.empty()) {
        WireSet set;
        set.wires = prefab.wires;
        j["wires"] = nlohmann::ordered_json::parse(set.toJson())["wires"];
    }
    return j.dump(2) + "\n";
}

void Library::setFolder(const std::filesystem::path& folder) {
    if (folder == m_folder) return;
    m_folder = folder;
    m_prefabs.clear();
    m_times.clear();
    m_problems.clear();
}

bool Library::refresh() {
    bool changed = false;
    std::error_code ec;
    std::map<std::string, std::filesystem::file_time_type> seen;
    if (!m_folder.empty() && std::filesystem::is_directory(m_folder, ec))
        for (const auto& entry : std::filesystem::directory_iterator(m_folder, ec)) {
            const std::string file = entry.path().filename().string();
            if (file.size() <= std::char_traits<char>::length(kSuffix) || file.compare(file.size() - std::char_traits<char>::length(kSuffix), std::string::npos, kSuffix) != 0)
                continue;
            const std::string name = file.substr(0, file.size() - std::char_traits<char>::length(kSuffix));
            const auto time = entry.last_write_time(ec);
            seen[name] = time;
            if (auto t = m_times.find(name); t != m_times.end() && t->second == time) continue;
            isolation::ifstream in(entry.path(), std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            Prefab p;
            p.name = name;
            std::string why;
            if (fromJson(ss.str(), p, &why)) {
                m_prefabs[name] = std::move(p);
                m_problems.erase(file);
            } else {
                m_problems[file] = why;
            }
            changed = true;
        }
    for (auto it = m_times.begin(); it != m_times.end();)
        if (!seen.count(it->first)) {
            m_prefabs.erase(it->first);
            it = m_times.erase(it);
            changed = true;
        } else {
            ++it;
        }
    for (const auto& [name, time] : seen) m_times[name] = time;
    return changed;
}

const Prefab* Library::get(const std::string& name) const {
    const auto it = m_prefabs.find(name);
    return it == m_prefabs.end() ? nullptr : &it->second;
}

std::vector<std::string> Library::names() const {
    std::vector<std::string> out;
    out.reserve(m_prefabs.size());
    for (const auto& [name, p] : m_prefabs) out.push_back(name);
    return out;
}

bool Library::save(const Prefab& prefab, std::string* error) {
    std::error_code ec;
    std::filesystem::create_directories(m_folder, ec);
    const std::filesystem::path file = fileOf(prefab.name);
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << toJson(prefab);
        if (!out) {
            if (error) *error = "could not write " + file.string();
            return false;
        }
    }
    m_prefabs[prefab.name] = prefab;
    m_times[prefab.name] = std::filesystem::last_write_time(file, ec);
    return true;
}

} // namespace kke::prefab
