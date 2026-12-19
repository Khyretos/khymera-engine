#include "khy/SceneFile.h"
#include "khy/Isolation.h"

#include "khy/Concat.h"
#include "khy/DataFile.h"
#include "khy/Hash.h"
#include "khy/Log.h"
#include "khy/Uuid.h"

#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace khy {

namespace {

glm::vec3 vec3(const nlohmann::json& j, const glm::vec3& fallback) {
    if (!j.is_array() || j.size() != 3) return fallback;
    return glm::vec3(datafile::as<float>(j[0]), datafile::as<float>(j[1]), datafile::as<float>(j[2]));
}

// A float as the shortest decimal that reads back as the same float:
// 0.1f is written "0.1", not "0.10000000149011612" (JSON numbers are
// doubles), and still loads as exactly 0.1f.
double num(float f) {
    char buf[32];
    auto r = std::to_chars(buf, buf + sizeof(buf), f);
    *r.ptr = '\0';
    return std::strtod(buf, nullptr);
}
nlohmann::json arr(const glm::vec3& v) { return nlohmann::json::array({ num(v.x), num(v.y), num(v.z) }); }

const char* const kBreakables[] = { "wood", "stone", "glass", "ceramic", "metal" };

bool knownBreakable(const std::string& b) {
    for (const char* k : kBreakables) if (b == k) return true;
    return false;
}

SceneFile parseScene(const nlohmann::json& j, const std::string& sourceName); // below

// An object's colours and paint as JSON keys ("colors", "paint"), into `out`.
void writeLook(const SceneObject& o, nlohmann::json& out) {
    for (const auto& [material, c] : o.colours) out["colors"][std::to_string(material)] = arr(c);
    if (!o.paint.empty()) out["paint"] = paintToJson(o.paint);
}

// Reads "colors" and "paint" from an object's JSON; false with `why`.
bool readLook(const nlohmann::json& j, SceneObject& o, std::string* why) {
    o.colours.clear();
    o.paint = Paint{};
    if (j.contains("colors")) {
        const nlohmann::json& cs = j["colors"];
        if (!cs.is_object()) {
            if (why) *why = "\"colors\" is {material number: [r, g, b]}";
            return false;
        }
        for (const auto& [key, c] : cs.items()) {
            char* end = nullptr;
            const long material = std::strtol(key.c_str(), &end, 10);
            if (key.empty() || *end || material < 0 || material > 4096 || !c.is_array() || c.size() != 3) {
                if (why) *why = "\"colors\"." + key + ": a material number and [r, g, b]";
                return false;
            }
            o.colours[int(material)] = vec3(c, glm::vec3(1.0f));
        }
    }
    if (j.contains("paint") && !paintFromJson(j["paint"], o.paint, why)) return false;
    return true;
}

} // namespace

std::string SceneObject::lookJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeLook(*this, j);
    return j.empty() ? std::string() : j.dump();
}

bool SceneObject::lookFromJson(const std::string& text, std::string* why) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) {
        if (why) *why = "its look is not a JSON object";
        return false;
    }
    return readLook(j, *this, why);
}

SceneFile SceneFile::parse(const std::string& text, const std::string& sourceName) {
    std::string why;
    nlohmann::json j;
    if (!datafile::parseAny(text, j, &why)) throw std::runtime_error(sourceName + ": not valid JSON or YAML: " + why);
    // Numbers in any spelling (YAML keeps "0.900000" as text); a bad one is
    // "scene.yml:12: /objects/3/yaw: 'left' is not a number" (task 160).
    try {
        return parseScene(j, sourceName);
    } catch (const datafile::BadValue& bad) {
        throw std::runtime_error(datafile::describe(bad, j, sourceName, text));
    }
}

namespace {

SceneFile parseScene(const nlohmann::json& j, const std::string& sourceName) {
    if (!j.is_object()) throw std::runtime_error(sourceName + ": should be an object with \"format\": \"khy.scene\"");
    if (j.value("format", std::string()) != "khy.scene")
        throw std::runtime_error(sourceName + ": \"format\" must be \"khy.scene\"");
    if (datafile::number<int>(j, "version", 0) != 1)
        throw std::runtime_error(sourceName + ": unsupported \"version\" (this engine reads 1)");
    SceneFile s;
    s.name = j.value("name", std::string());
    s.description = j.value("description", std::string());
    if (j.contains("packs")) s.packs = j["packs"].get<std::vector<std::string>>();
    if (j.contains("spawn")) {
        s.spawn = vec3(j["spawn"].value("position", nlohmann::json()), glm::vec3(0.0f));
        s.spawnYaw = datafile::number<float>(j["spawn"], "yaw", 0.0f);
    }
    s.worldSeed = datafile::number<uint32_t>(j, "worldSeed", 0u);
    if (j.contains("mood")) {
        if (!j["mood"].is_string()) throw std::runtime_error(sourceName + ": \"mood\" must be a mood's name, e.g. \"golden_hour\"");
        s.mood = j["mood"].get<std::string>();
    }
    if (j.contains("sun")) {
        const nlohmann::json& sun = j["sun"];
        s.hasSun = true;
        s.sunDirection = vec3(sun.value("direction", nlohmann::json()), s.sunDirection);
        if (glm::dot(s.sunDirection, s.sunDirection) < 1e-8f) throw std::runtime_error(sourceName + ": \"sun\" direction is zero");
        s.sunDirection = glm::normalize(s.sunDirection);
        s.sunColor = vec3(sun.value("color", nlohmann::json()), s.sunColor);
        s.sunIntensity = datafile::number<float>(sun, "intensity", s.sunIntensity);
    }
    if (j.contains("ambient")) {
        s.hasAmbient = true;
        s.ambient = vec3(j["ambient"], s.ambient);
    }
    if (j.contains("lights")) {
        if (!j["lights"].is_array()) throw std::runtime_error(sourceName + ": \"lights\" must be an array");
        for (const nlohmann::json& l : j["lights"]) {
            SceneLight light;
            light.position = vec3(l.value("position", nlohmann::json()), light.position);
            light.color = vec3(l.value("color", nlohmann::json()), light.color);
            light.intensity = datafile::number<float>(l, "intensity", light.intensity);
            s.lights.push_back(light);
        }
    }
    if (j.contains("ground")) {
        const nlohmann::json& g = j["ground"];
        if (g.contains("size")) s.groundSize = glm::vec2(datafile::as<float>(g["size"].at(0)), datafile::as<float>(g["size"].at(1)));
        s.groundColor = vec3(g.value("color", nlohmann::json()), s.groundColor);
    }
    if (j.contains("graph")) s.graph = NodeGraph::fromJson(j["graph"].dump(), sourceName + ": graph");
    if (j.contains("recipes")) {
        if (!j["recipes"].is_object()) throw std::runtime_error(sourceName + ": \"recipes\" must be an object (block id -> graph)");
        for (auto it = j["recipes"].begin(); it != j["recipes"].end(); ++it)
            s.recipes[it.key()] = NodeGraph::fromJson(it->dump(), sourceName + ": recipes." + it.key());
    }
    if (!j.contains("objects") || !j["objects"].is_array()) throw std::runtime_error(sourceName + ": needs an \"objects\" array");
    int index = 0;
    for (const nlohmann::json& o : j["objects"]) {
        const std::string where = sourceName + ": objects[" + std::to_string(index++) + "]";
        SceneObject so;
        so.asset = o.value("asset", std::string());
        if (const auto id = Uuid::parse(o.value("id", std::string()))) so.id = id->str(); // a damaged one is replaced by ensureIds
        if (so.asset.empty()) throw std::runtime_error(where + " has no \"asset\"");
        so.position = vec3(o.value("position", nlohmann::json()), glm::vec3(0.0f));
        so.yaw = datafile::number<float>(o, "yaw", 0.0f);
        so.pitch = datafile::number<float>(o, "pitch", 0.0f);
        so.roll = datafile::number<float>(o, "roll", 0.0f);
        if (o.contains("scale")) so.scale = o["scale"].is_array() ? vec3(o["scale"], glm::vec3(1.0f)) : glm::vec3(datafile::as<float>(o["scale"]));
        const std::string c = o.value("collision", std::string("mesh"));
        if (c == "mesh") so.collision = SceneObject::Collision::Mesh;
        else if (c == "box") so.collision = SceneObject::Collision::Box;
        else if (c == "none") so.collision = SceneObject::Collision::None;
        else throw std::runtime_error(concat(where, ": \"collision\" is \"mesh\", \"box\" or \"none\", not \"", c, "\""));
        so.pivot = o.value("pivot", false);
        if (o.contains("grid")) {
            const nlohmann::json& g = o["grid"];
            if (g.contains("count")) so.gridCount = glm::ivec2(datafile::as<int>(g["count"].at(0)), datafile::as<int>(g["count"].at(1)));
            if (g.contains("step")) so.gridStep = glm::vec2(datafile::as<float>(g["step"].at(0)), datafile::as<float>(g["step"].at(1)));
            if (so.gridCount.x < 1 || so.gridCount.y < 1 || so.gridCount.x * so.gridCount.y > 10000)
                throw std::runtime_error(where + ": grid count must be 1..10000 cells");
        }
        so.pack = o.value("pack", std::string());
        so.texture = o.value("texture", std::string());
        so.breakable = o.value("breakable", std::string());
        if (!so.breakable.empty() && !knownBreakable(so.breakable))
            throw std::runtime_error(where + ": \"breakable\" is wood, stone, glass, ceramic or metal, not \"" + so.breakable + "\"");
        so.fractureSeed = datafile::number<uint32_t>(o, "fractureSeed", 0u);
        if (o.contains("graph")) so.graph = NodeGraph::fromJson(o["graph"].dump(), where + ".graph");
        so.script = datafile::text(o, "script");
        if (so.script.find("..") != std::string::npos || (!so.script.empty() && (so.script[0] == '/' || so.script[0] == '\\')))
            throw std::runtime_error(where + ".script: a file name in the game's scripts/ folder, not \"" + so.script + "\"");
        so.label = datafile::text(o, "name");
        so.group = datafile::text(o, "group");
        if (o.contains("tint")) so.tint = vec3(o["tint"], glm::vec3(1.0f));
        so.hidden = o.value("hidden", false);
        if (std::string why; !readLook(o, so, &why)) throw std::runtime_error(where + ": " + why);
        s.objects.push_back(std::move(so));
    }
    return s;
}

} // namespace

std::string SceneFile::toJson() const {
    // Key order as a person would write it (ordered_json keeps insertion
    // order), and defaults left out, so saved scenes stay readable diffs.
    nlohmann::ordered_json j;
    j["format"] = "khy.scene";
    j["version"] = 1;
    if (!name.empty()) j["name"] = name;
    if (!description.empty()) j["description"] = description;
    if (!packs.empty()) j["packs"] = packs;
    j["spawn"] = { { "position", arr(spawn) }, { "yaw", num(spawnYaw) } };
    if (groundSize.x > 0.0f || groundSize.y > 0.0f)
        j["ground"] = { { "size", { num(groundSize.x), num(groundSize.y) } }, { "color", arr(groundColor) } };
    if (worldSeed) j["worldSeed"] = worldSeed;
    if (!mood.empty()) j["mood"] = mood;
    if (hasSun) j["sun"] = { { "direction", arr(sunDirection) }, { "color", arr(sunColor) }, { "intensity", num(sunIntensity) } };
    if (hasAmbient) j["ambient"] = arr(ambient);
    if (!lights.empty()) {
        nlohmann::ordered_json ls = nlohmann::ordered_json::array();
        for (const SceneLight& l : lights) ls.push_back({ { "position", arr(l.position) }, { "color", arr(l.color) }, { "intensity", num(l.intensity) } });
        j["lights"] = ls;
    }
    nlohmann::ordered_json objs = nlohmann::ordered_json::array();
    for (const SceneObject& o : objects) {
        nlohmann::ordered_json e;
        if (!o.id.empty()) e["id"] = o.id;
        e["asset"] = o.asset;
        e["position"] = arr(o.position);
        if (o.yaw != 0.0f) e["yaw"] = num(o.yaw);
        if (o.pitch != 0.0f) e["pitch"] = num(o.pitch);
        if (o.roll != 0.0f) e["roll"] = num(o.roll);
        if (o.scale != glm::vec3(1.0f)) {
            if (o.scale.x == o.scale.y && o.scale.y == o.scale.z) e["scale"] = num(o.scale.x);
            else e["scale"] = arr(o.scale);
        }
        if (o.collision != SceneObject::Collision::Mesh) e["collision"] = o.collision == SceneObject::Collision::Box ? "box" : "none";
        if (o.pivot) e["pivot"] = true;
        if (o.gridCount != glm::ivec2(1, 1) || o.gridStep != glm::vec2(0.0f))
            e["grid"] = { { "count", { o.gridCount.x, o.gridCount.y } }, { "step", { num(o.gridStep.x), num(o.gridStep.y) } } };
        if (!o.pack.empty()) e["pack"] = o.pack;
        if (!o.texture.empty()) e["texture"] = o.texture;
        if (!o.breakable.empty()) e["breakable"] = o.breakable;
        if (o.fractureSeed) e["fractureSeed"] = o.fractureSeed;
        if (!o.graph.empty()) e["graph"] = nlohmann::ordered_json::parse(o.graph.toJson());
        if (!o.script.empty()) e["script"] = o.script;
        if (!o.label.empty()) e["name"] = o.label;
        if (!o.group.empty()) e["group"] = o.group;
        if (o.tint != glm::vec3(1.0f)) e["tint"] = arr(o.tint);
        if (o.hidden) e["hidden"] = true;
        if (!o.colours.empty() || !o.paint.empty()) {
            nlohmann::json look = nlohmann::json::object();
            writeLook(o, look);
            for (const auto& [k, v] : look.items()) e[k] = nlohmann::ordered_json::parse(v.dump());
        }
        objs.push_back(std::move(e));
    }
    if (!graph.empty()) j["graph"] = nlohmann::ordered_json::parse(graph.toJson());
    if (!recipes.empty()) {
        nlohmann::ordered_json r = nlohmann::ordered_json::object();
        for (const auto& [block, g] : recipes) r[block] = nlohmann::ordered_json::parse(g.toJson());
        j["recipes"] = std::move(r);
    }
    j["objects"] = std::move(objs);
    // One line per array of numbers ("position": [1, 0, 2]), as people
    // write scenes, instead of dump()'s one number per line.
    const std::string text = j.dump(2);
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '[') {
            const size_t end = text.find_first_of("[]{}\"", i + 1);
            if (end != std::string::npos && text[end] == ']') {
                std::string inner;
                bool space = false;
                for (size_t k = i + 1; k < end; ++k) {
                    const char ch = text[k];
                    if (ch == ' ' || ch == '\n') { space = !inner.empty(); continue; }
                    if (space && inner.back() == ',') inner += ' ';
                    space = false;
                    inner += ch;
                }
                out += '[' + inner + ']';
                i = end;
                continue;
            }
        }
        out += text[i];
    }
    return out + "\n";
}

void SceneFile::save(const std::string& path) const {
    // A.scene.yml someone wrote by hand stays YAML (khy/DataFile.h).
    const std::filesystem::path target = datafile::saveTarget(path);
    const std::string text = datafile::forFile(toJson(), target);
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error(path + ": can't write (is the folder there and writable?)");
        out << text;
        out.flush();
        if (!out) throw std::runtime_error(path + ": write failed (disk full?)");
    }
    std::error_code ec;
    khy::isolation::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        throw std::runtime_error(path + ": can't replace the file: " + ec.message());
    }
}

SceneFile SceneFile::load(const std::string& path, LoadInfo* info) {
    LoadInfo local;
    LoadInfo& li = info ? *info : local;
    li = LoadInfo{};
    std::string text;
    std::filesystem::path used;
    const bool haveText = datafile::readText(path, text, nullptr, &used);
    const std::string kkb = bakedPath(haveText ? used.string() : path);
    std::string bytes;
    if (isolation::ifstream in{kkb, std::ios::binary}) {
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        SceneFile baked;
        std::string why;
        uint64_t sourceHash = 0;
        if (!fromBaked(bytes.data(), bytes.size(), baked, &why, &sourceHash)) {
            li.note = kkb + ": " + why;
            log::get("scene")->warn("{}; reading the text file instead", li.note);
        } else if (!haveText || sourceHash == hash64(text)) {
            li.baked = true;
            li.file = std::filesystem::path(kkb).generic_string();
            return baked;
        } else {
            li.note = kkb + " is older than its text file (bake again: khy_bakedata)";
            log::get("scene")->debug("{}", li.note);
        }
    }
    if (!haveText) throw std::runtime_error(path + ": can't open");
    li.file = used.generic_string();
    return parse(text, li.file);
}

glm::mat4 SceneObject::turn() const {
    glm::mat4 r = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0, 1, 0));
    if (pitch != 0.0f) r = glm::rotate(r, glm::radians(pitch), glm::vec3(1, 0, 0));
    if (roll != 0.0f) r = glm::rotate(r, glm::radians(roll), glm::vec3(0, 0, 1));
    return r;
}

glm::mat4 SceneFile::placement(const SceneObject& o, const glm::vec3& bmin, const glm::vec3& bmax, glm::ivec2 cell) {
    // Grid cells step along the object's own (rotated) X/Z axes, so a
    // rotated fence line stays a line.
    const glm::mat4 rot = o.turn();
    const glm::vec3 step = glm::vec3(rot * glm::vec4(static_cast<float>(cell.x) * o.gridStep.x, 0.0f, static_cast<float>(cell.y) * o.gridStep.y, 0.0f));
    glm::mat4 t = glm::translate(glm::mat4(1.0f), o.position + step) * rot;
    t = glm::scale(t, o.scale);
    if (o.pivot) return t;
    const glm::vec3 c = (bmin + bmax) * 0.5f;
    return glm::translate(t, glm::vec3(-c.x, -bmin.y, -c.z));
}

std::map<std::string, int> SceneFile::assetsUsed() const {
    std::map<std::string, int> used;
    for (const SceneObject& o : objects) used[o.asset] += o.gridCount.x * o.gridCount.y;
    return used;
}

bool SceneFile::ensureIds() {
    bool changed = false;
    std::set<std::string> seen;
    for (SceneObject& o : objects) {
        if (!o.id.empty() && seen.insert(o.id).second) continue;
        do o.id = Uuid::make().str();
        while (!seen.insert(o.id).second);
        changed = true;
    }
    return changed;
}

const SceneObject* SceneFile::findObject(const std::string& id) const {
    for (const SceneObject& o : objects)
        if (!id.empty() && o.id == id) return &o;
    return nullptr;
}

size_t SceneFile::instanceCount() const {
    size_t n = 0;
    for (const SceneObject& o : objects) n += static_cast<size_t>(o.gridCount.x * o.gridCount.y);
    return n;
}

} // namespace khy
