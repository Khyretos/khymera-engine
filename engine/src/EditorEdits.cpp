#include <algorithm>
#include <array>
#include "khy/Isolation.h"
#include "khy/EditorEdits.h"
#include "khy/Application.h"

#include "khy/Uuid.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <utility>

namespace khy {

void UndoStack::push(Step step) {
    while (m_steps.size() > m_next) m_steps.pop_back();
    if (m_savedAt > m_next) m_savedAt = SIZE_MAX; // the saved state was undone past and is now unreachable
    m_steps.push_back(std::move(step));
    ++m_next;
    if (m_steps.size() > m_limit) {
        m_steps.pop_front();
        --m_next;
        m_savedAt = m_savedAt == 0 || m_savedAt == SIZE_MAX ? SIZE_MAX : m_savedAt - 1;
    }
}

void UndoStack::mergeFrom(size_t from, std::string label) {
    if (m_next <= from + 1 || m_next > m_steps.size()) return;
    std::vector<Step> parts(m_steps.begin() + std::ptrdiff_t(from), m_steps.begin() + std::ptrdiff_t(m_next));
    m_steps.erase(m_steps.begin() + std::ptrdiff_t(from), m_steps.end());
    if (m_savedAt != SIZE_MAX && m_savedAt > from) m_savedAt = SIZE_MAX;
    m_steps.push_back({ std::move(label),
                        [parts] { for (auto it = parts.rbegin(); it != parts.rend(); ++it) it->undo(); },
                        [parts] { for (const Step& s : parts) s.redo(); } });
    m_next = m_steps.size();
}

bool UndoStack::undo() {
    if (!canUndo()) return false;
    --m_next;
    if (m_steps[m_next].undo) m_steps[m_next].undo();
    return true;
}

bool UndoStack::redo() {
    if (!canRedo()) return false;
    if (m_steps[m_next].redo) m_steps[m_next].redo();
    ++m_next;
    return true;
}

bool UndoStack::revertToSaved() {
    const bool reachable = m_savedAt != SIZE_MAX && m_savedAt <= m_steps.size();
    const size_t to = reachable ? m_savedAt : 0;
    while (m_next > to) undo();
    while (m_next < to) redo();
    return reachable;
}

void UndoStack::clear() {
    m_steps.clear();
    m_next = 0;
    m_savedAt = 0;
}

std::string unsavedNames(const std::vector<UnsavedKind>& kinds) {
    std::string out;
    for (const UnsavedKind& k : kinds)
        if (k.changed()) out += (out.empty() ? "" : ", ") + k.name;
    return out;
}

bool saveUnsaved(const std::vector<UnsavedKind>& kinds, std::string* message) {
    bool ok = true;
    std::string all;
    for (const UnsavedKind& k : kinds) {
        if (!k.changed()) continue;
        std::string said;
        if (!k.save(&said)) {
            ok = false;
            if (said.empty()) said = k.name + " not saved";
        }
        if (!said.empty()) all += (all.empty() ? "" : "; ") + said;
    }
    if (message) *message = all;
    return ok;
}

namespace {

// Rounded to 0.1 mm (and 0.0001 of a colour): the file stays readable and diffs stay small.
double tidy(float v) { return std::round(double(v) * 10000.0) / 10000.0; }
nlohmann::json vec(const glm::vec3& v) { return nlohmann::json::array({ tidy(v.x), tidy(v.y), tidy(v.z) }); }

bool readVec(const nlohmann::json& j, const char* key, glm::vec3& out) {
    if (!j.contains(key)) return true;
    const nlohmann::json& a = j[key];
    if (!a.is_array() || a.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!a[size_t(i)].is_number()) return false;
        out[i] = a[size_t(i)].get<float>();
        if (!std::isfinite(out[i])) return false;
    }
    return true;
}

} // namespace

LightOverride LightOverride::of(const Light& light) {
    LightOverride o;
    o.position = light.position;
    o.color = light.color;
    o.intensity = light.intensity;
    o.range = light.range;
    o.visible = light.enabled;
    o.travels = light.direction;
    o.spotInner = light.spotInner;
    o.spotOuter = light.spotOuter;
    o.shadows = light.castsShadows;
    o.shadowRange = light.shadowRange;
    return o;
}

void LightOverride::applyTo(Light& light) const {
    light.position = position;
    light.color = color;
    light.intensity = intensity;
    light.range = range;
    light.enabled = visible;
    light.direction = travels;
    light.spotInner = spotInner;
    light.spotOuter = spotOuter;
    if (shadows) {
        light.castsShadows = *shadows;
        light.shadowRange = shadowRange;
    }
}

bool EditorOverrides::load(const std::filesystem::path& file, std::string* error) {
    models.clear();
    lights.clear();
    hasWires = false;
    wires.clear();
    locked.clear();
    ids.clear();
    scene.clear();
    parents.clear();
    cameras.clear();
    viewCamera.clear();
    terrain.clear();
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return true;
    std::ifstream in(file, std::ios::binary);
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    auto fail = [&](const std::string& why) {
        if (error) *error = file.string() + ": " + why;
        models.clear();
        lights.clear();
        return false;
    };
    if (!j.is_object()) return fail("not a JSON object");
    lights.clear();
    if (j.contains("scene")) {
        if (!j["scene"].is_string()) return fail("\"scene\" is not a scene name");
        scene = j["scene"].get<std::string>();
    }
    if (j.contains("lights")) {
        if (!j["lights"].is_object()) return fail("\"lights\" is not an object");
        for (const auto& [key, l] : j["lights"].items()) {
            if (!l.is_object()) return fail("lights." + key + " is not an object");
            LightOverride o;
            if (!readVec(l, "position", o.position) || !readVec(l, "color", o.color)) return fail("lights." + key + ": position and color are [x, y, z]");
            for (const auto& [name, dst] : { std::pair<const char*, float*>{ "intensity", &o.intensity }, { "range", &o.range } }) {
                if (!l.contains(name)) continue;
                if (!l[name].is_number()) return fail("lights." + key + "." + name + " is not a number");
                *dst = l[name].get<float>();
            }
            if (l.contains("visible")) {
                if (!l["visible"].is_boolean()) return fail("lights." + key + ".visible is not true or false");
                o.visible = l["visible"].get<bool>();
            }
            if (l.contains("spot")) { // G837: {"travels": [x, y, z], "inner": deg, "outer": deg}
                const auto& s = l["spot"];
                if (!s.is_object() || !readVec(s, "travels", o.travels) || !s.contains("outer") || !s["outer"].is_number() ||
                    (s.contains("inner") && !s["inner"].is_number()))
                    return fail("lights." + key + ".spot is not {\"travels\": [x, y, z], \"inner\": degrees, \"outer\": degrees}");
                o.spotOuter = s["outer"].get<float>();
                o.spotInner = s.value("inner", 0.0f);
            }
            if (l.contains("shadows")) { // G837 step 2: {"on": true|false, "reach": metres}
                const auto& s = l["shadows"];
                if (!s.is_object() || !s.contains("on") || !s["on"].is_boolean() || (s.contains("reach") && !s["reach"].is_number()))
                    return fail("lights." + key + ".shadows is not {\"on\": true or false, \"reach\": metres}");
                o.shadows = s["on"].get<bool>();
                o.shadowRange = s.value("reach", o.shadowRange);
            }
            lights[key] = o;
        }
    }
    added.clear();
    if (j.contains("added")) {
        if (!j["added"].is_object()) return fail("\"added\" is not an object");
        for (const auto& [key, a] : j["added"].items()) {
            if (!a.is_string() || a.get<std::string>().empty()) return fail("added." + key + " is not an asset name");
            added[key] = a.get<std::string>();
        }
    }
    for (auto [name, dst] : { std::pair<const char*, std::map<std::string, std::string>*>{ "textures", &textures }, { "assetTextures", &assetTextures } }) {
        dst->clear();
        if (!j.contains(name)) continue;
        if (!j[name].is_object()) return fail(std::string("\"") + name + "\" is not an object");
        for (const auto& [key, t] : j[name].items()) {
            if (!t.is_string()) return fail(std::string(name) + "." + key + " is not a texture path");
            if (!t.get<std::string>().empty()) (*dst)[key] = t.get<std::string>();
        }
    }
    for (auto [name, dst] : { std::pair<const char*, std::map<std::string, Paint>*>{ "paints", &paints }, { "assetPaints", &assetPaints } }) {
        dst->clear();
        if (!j.contains(name)) continue;
        if (!j[name].is_object()) return fail(std::string("\"") + name + "\" is not an object");
        for (const auto& [key, one] : j[name].items()) {
            Paint paint;
            std::string why;
            if (!paintFromJson(one, paint, &why)) return fail(std::string(name) + "." + key + ": " + why);
            if (!paint.empty()) (*dst)[key] = paint;
        }
    }
    groups.clear();
    if (j.contains("groups")) {
        if (!j["groups"].is_object()) return fail("\"groups\" is not an object");
        for (const auto& [key, g] : j["groups"].items()) {
            if (!g.is_string()) return fail("groups." + key + " is not a name");
            if (!g.get<std::string>().empty()) groups[key] = g.get<std::string>();
        }
    }
    names.clear();
    if (j.contains("names")) {
        if (!j["names"].is_object()) return fail("\"names\" is not an object");
        for (const auto& [key, n] : j["names"].items()) {
            if (!n.is_string()) return fail("names." + key + " is not a name");
            if (!n.get<std::string>().empty()) names[key] = n.get<std::string>();
        }
    }
    icons.clear();
    if (j.contains("icons")) {
        if (!j["icons"].is_object()) return fail("\"icons\" is not an object");
        for (const auto& [key, ic] : j["icons"].items()) {
            if (!ic.is_object()) return fail("icons." + key + " is not an object");
            ItemIcon one{ ic.value("icon", std::string()), ic.value("colour", std::string()) };
            if (!one.icon.empty() || !one.colour.empty()) icons[key] = one;
        }
    }
    groupInfo.clear();
    if (j.contains("groupInfo")) {
        if (!j["groupInfo"].is_object()) return fail("\"groupInfo\" is not an object");
        for (const auto& [path, g] : j["groupInfo"].items()) {
            if (!g.is_object()) return fail("groupInfo." + path + " is not an object");
            GroupInfo info;
            info.id = g.value("id", std::string());
            info.icon = g.value("icon", std::string());
            info.script = g.value("script", std::string());
            info.colour = g.value("colour", std::string());
            groupInfo[path] = info;
        }
    }
    if (j.contains("ids")) {
        if (!j["ids"].is_object()) return fail("\"ids\" is not an object");
        for (const auto& [key, id] : j["ids"].items()) {
            if (!id.is_string() || !Uuid::looks(id.get<std::string>())) return fail("ids." + key + " is not a UUID");
            ids[key] = id.get<std::string>();
        }
    }
    parents.clear();
    if (j.contains("parents")) {
        if (!j["parents"].is_object()) return fail("\"parents\" is not an object");
        for (const auto& [key, parent] : j["parents"].items()) {
            if (!parent.is_string()) return fail("parents." + key + " is not a key");
            if (!parent.get<std::string>().empty() && parent.get<std::string>() != key) parents[key] = parent.get<std::string>();
        }
        // A loop (a file edited by hand) is cut where it closes: each child's chain must reach the top.
        for (auto it = parents.begin(); it != parents.end();) {
            std::set<std::string> seen{ it->first };
            bool loop = false;
            for (auto up = parents.find(it->second); up != parents.end(); up = parents.find(up->second))
                if (!seen.insert(up->first).second) {
                    loop = true;
                    break;
                }
            it = loop ? parents.erase(it) : std::next(it);
        }
    }
    held.clear();
    if (j.contains("held")) {
        if (!j["held"].is_object()) return fail("\"held\" is not an object");
        for (const auto& [key, where] : j["held"].items()) {
            if (!where.is_string()) return fail("held." + key + " is not a hand or slot name");
            if (!where.get<std::string>().empty()) held[key] = where.get<std::string>();
        }
    }
    cameras.clear();
    viewCamera.clear();
    if (j.contains("cameras")) {
        if (!j["cameras"].is_object()) return fail("\"cameras\" is not an object");
        for (const auto& [key, c] : j["cameras"].items()) {
            if (!c.is_object()) return fail("cameras." + key + " is not an object");
            SceneCamera one;
            for (const char* field : { "fov", "pitch" })
                if (c.contains(field) && !c[field].is_number()) return fail("cameras." + key + "." + field + " is not a number");
            one.fovDegrees = c.value("fov", 0.0f);
            one.pitchDegrees = c.value("pitch", 0.0f);
            if (!std::isfinite(one.fovDegrees) || !std::isfinite(one.pitchDegrees)) return fail("cameras." + key + ": fov and pitch are numbers");
            cameras[key] = one;
        }
    }
    if (j.contains("view_camera")) {
        if (!j["view_camera"].is_string()) return fail("\"view_camera\" is not a key");
        viewCamera = j["view_camera"].get<std::string>();
    }
    if (j.contains("locked")) {
        if (!j["locked"].is_array()) return fail("\"locked\" is not a list of keys");
        for (const auto& k : j["locked"]) {
            if (!k.is_string()) return fail("\"locked\" holds something that is not a key");
            locked.insert(k.get<std::string>());
        }
    }
    if (j.contains("hiddenBodies") && j["hiddenBodies"].is_array())
        for (const auto& k : j["hiddenBodies"])
            if (k.is_string()) hiddenBodies.insert(k.get<std::string>());
    if (j.contains("bakedModels") && j["bakedModels"].is_array())
        for (const auto& k : j["bakedModels"])
            if (k.is_string()) bakedModels.insert(k.get<std::string>());
    if (j.contains("bakedLights") && j["bakedLights"].is_array())
        for (const auto& k : j["bakedLights"])
            if (k.is_string()) bakedLights.insert(k.get<std::string>());
    if (j.contains("sceneWrecks") && j["sceneWrecks"].is_object()) {
        for (const auto& [f, k] : j["sceneWrecks"].items())
            sceneWrecks[f] = k.is_string() ? k.get<std::string>() : std::string();
    } else if (j.contains("sceneWrecks") && j["sceneWrecks"].is_array()) { // the first form: files only
        for (const auto& k : j["sceneWrecks"])
            if (k.is_string()) sceneWrecks[k.get<std::string>()];
    }
    if (j.contains("terrain") && j["terrain"].is_object())
        for (const auto& [key, v] : j["terrain"].items()) {
            if (v.is_number() || v.is_boolean()) terrain[key] = { v.is_boolean() ? (v.get<bool>() ? 1.0f : 0.0f) : v.get<float>() };
            else if (v.is_array() && v.size() == 3 && v[0].is_number() && v[1].is_number() && v[2].is_number())
                terrain[key] = { v[0].get<float>(), v[1].get<float>(), v[2].get<float>() };
            else return fail("terrain." + key + " is not a number or [x, y, z]");
        }
    if (j.contains("materialColours") && j["materialColours"].is_object())
        for (const auto& [key, mats] : j["materialColours"].items()) {
            if (!mats.is_object()) return fail("materialColours." + key + " is not {material: [r, g, b]}");
            for (const auto& [mat, c] : mats.items()) {
                char* end = nullptr;
                const long index = std::strtol(mat.c_str(), &end, 10);
                if (mat.empty() || *end || index < 0 || !c.is_array() || c.size() != 3 || !c[0].is_number() || !c[1].is_number() || !c[2].is_number())
                    return fail("materialColours." + key + "." + mat + ": a material number and [r, g, b]");
                materialColours[key][int(index)] = glm::vec3(c[0].get<float>(), c[1].get<float>(), c[2].get<float>());
            }
        }
    if (j.contains("movedBodies") && j["movedBodies"].is_object())
        for (const auto& [k, v] : j["movedBodies"].items())
            if (v.is_array() && v.size() == 7 && std::all_of(v.begin(), v.end(), [](const auto& n) { return n.is_number(); }))
                for (size_t i = 0; i < 7; ++i) movedBodies[k][i] = v[i].template get<float>();
    if (j.contains("sizedBodies") && j["sizedBodies"].is_object())
        for (const auto& [k, v] : j["sizedBodies"].items())
            if (v.is_array() && v.size() == 3 && std::all_of(v.begin(), v.end(), [](const auto& n) { return n.is_number() && n.template get<float>() > 0.0f; }))
                for (size_t i = 0; i < 3; ++i) sizedBodies[k][i] = v[i].template get<float>();
    if (j.contains("removedBodies")) {
        if (!j["removedBodies"].is_array()) return fail("\"removedBodies\" is not a list of keys");
        for (const auto& k : j["removedBodies"]) {
            if (!k.is_string()) return fail("\"removedBodies\" holds something that is not a key");
            removedBodies.insert(k.get<std::string>());
        }
    }
    if (j.contains("wires")) {
        WireSet set;
        nlohmann::json holder;
        holder["wires"] = j["wires"];
        std::string why;
        if (!set.fromJson(holder.dump(), &why)) return fail("\"wires\": " + why);
        wires = std::move(set.wires);
        hasWires = true;
    }
    if (!j.contains("models")) return true;
    if (!j["models"].is_object()) return fail("\"models\" is not an object");
    for (const auto& [key, m] : j["models"].items()) {
        if (!m.is_object()) return fail("models." + key + " is not an object");
        PlacedOverride p;
        if (!readVec(m, "position", p.position) || !readVec(m, "scale", p.scale) || !readVec(m, "tint", p.tint))
            return fail("models." + key + ": position, scale and tint are [x, y, z]");
        if (m.contains("yaw")) {
            if (!m["yaw"].is_number()) return fail("models." + key + ".yaw is not a number");
            p.yawDegrees = m["yaw"].get<float>();
        }
        const std::pair<const char*, float*> tilt[] = { { "pitch", &p.pitchDegrees }, { "roll", &p.rollDegrees } };
        for (const auto& [name, field] : tilt) {
            if (!m.contains(name)) continue;
            if (!m[name].is_number()) return fail("models." + key + "." + name + " is not a number");
            *field = m[name].get<float>();
        }
        if (m.contains("visible")) {
            if (!m["visible"].is_boolean()) return fail("models." + key + ".visible is not true or false");
            p.visible = m["visible"].get<bool>();
        }
        models[key] = p;
    }
    return true;
}

bool EditorOverrides::save(const std::filesystem::path& file, std::string* error) const {
    nlohmann::json j = nlohmann::json::object();
    j["about"] = "Edits made in the live editor (F2) to models and lights that scripts place, by script and spawn number. Applied when the script places them.";
    nlohmann::json ms = nlohmann::json::object();
    for (const auto& [key, p] : models) {
        ms[key] = { { "position", vec(p.position) }, { "yaw", tidy(p.yawDegrees) }, { "scale", vec(p.scale) }, { "tint", vec(p.tint) }, { "visible", p.visible } };
        if (p.pitchDegrees != 0.0f) ms[key]["pitch"] = tidy(p.pitchDegrees); // only a tilted one says so
        if (p.rollDegrees != 0.0f) ms[key]["roll"] = tidy(p.rollDegrees);
    }
    j["models"] = ms;
    nlohmann::json ls = nlohmann::json::object();
    for (const auto& [key, l] : lights) {
        ls[key] = { { "position", vec(l.position) }, { "color", vec(l.color) }, { "intensity", tidy(l.intensity) }, { "range", tidy(l.range) } };
        if (!l.visible) ls[key]["visible"] = false;
        if (l.spotOuter > 0.0f) ls[key]["spot"] = { { "travels", vec(l.travels) }, { "inner", tidy(l.spotInner) }, { "outer", tidy(l.spotOuter) } };
        if (l.shadows) ls[key]["shadows"] = { { "on", *l.shadows }, { "reach", tidy(l.shadowRange) } };
    }
    if (!ls.empty()) j["lights"] = ls;
    if (!groups.empty()) j["groups"] = groups;
    if (!added.empty()) j["added"] = added;
    if (!textures.empty()) j["textures"] = textures;
    if (!assetTextures.empty()) j["assetTextures"] = assetTextures;
    for (auto [name, src] : { std::pair<const char*, const std::map<std::string, Paint>*>{ "paints", &paints }, { "assetPaints", &assetPaints } }) {
        if (src->empty()) continue;
        nlohmann::json ps = nlohmann::json::object();
        for (const auto& [key, paint] : *src) ps[key] = paintToJson(paint);
        j[name] = ps;
    }
    if (!locked.empty()) j["locked"] = locked;
    if (!removedBodies.empty()) j["removedBodies"] = removedBodies;
    if (!hiddenBodies.empty()) j["hiddenBodies"] = hiddenBodies;
    if (!movedBodies.empty()) j["movedBodies"] = movedBodies;
    if (!sizedBodies.empty()) j["sizedBodies"] = sizedBodies;
    if (!bakedModels.empty()) j["bakedModels"] = bakedModels;
    if (!bakedLights.empty()) j["bakedLights"] = bakedLights;
    if (!sceneWrecks.empty()) j["sceneWrecks"] = sceneWrecks;
    for (const auto& [key, mats] : materialColours)
        for (const auto& [mat, c] : mats) j["materialColours"][key][std::to_string(mat)] = { c.x, c.y, c.z };
    for (const auto& [key, v] : terrain) {
        if (v.size() == 1) j["terrain"][key] = v[0];
        else j["terrain"][key] = v;
    }
    if (!names.empty()) j["names"] = names;
    if (!icons.empty()) {
        nlohmann::json ic = nlohmann::json::object();
        for (const auto& [key, one] : icons) {
            nlohmann::json o = nlohmann::json::object();
            if (!one.icon.empty()) o["icon"] = one.icon;
            if (!one.colour.empty()) o["colour"] = one.colour;
            ic[key] = o;
        }
        j["icons"] = ic;
    }
    if (!groupInfo.empty()) {
        nlohmann::json gi = nlohmann::json::object();
        for (const auto& [path, g] : groupInfo) {
            nlohmann::json one = { { "id", g.id } };
            if (!g.icon.empty()) one["icon"] = g.icon;
            if (!g.script.empty()) one["script"] = g.script;
            if (!g.colour.empty()) one["colour"] = g.colour;
            gi[path] = one;
        }
        j["groupInfo"] = gi;
    }
    if (!ids.empty()) j["ids"] = ids;
    if (!parents.empty()) j["parents"] = parents;
    if (!held.empty()) j["held"] = held;
    if (!cameras.empty()) {
        nlohmann::json cs = nlohmann::json::object();
        for (const auto& [key, c] : cameras) {
            nlohmann::json one = nlohmann::json::object();
            if (c.fovDegrees > 0.0f) one["fov"] = tidy(c.fovDegrees);
            if (c.pitchDegrees != 0.0f) one["pitch"] = tidy(c.pitchDegrees);
            cs[key] = one;
        }
        j["cameras"] = cs;
    }
    if (!viewCamera.empty()) j["view_camera"] = viewCamera;
    if (!scene.empty()) j["scene"] = scene;
    if (hasWires) {
        WireSet set;
        set.wires = wires;
        j["wires"] = nlohmann::json::parse(set.toJson())["wires"];
    }
    std::error_code ec;
    khy::isolation::makeFolders(file.parent_path(), ec);
    // Written next to it and moved over it: a crash mid-write leaves the old file whole.
    const std::filesystem::path temp = file.string() + ".tmp";
    {
        khy::isolation::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << j.dump(2) << '\n';
        if (!out) {
            if (error) *error = temp.string() + ": can't write";
            return false;
        }
    }
    khy::isolation::rename(temp, file, ec);
    if (ec) {
        if (error) *error = file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

bool matchesEveryWord(const std::string& text, const std::string& words) {
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string hay = lower(text), all = lower(words);
    size_t at = 0;
    while (at < all.size()) {
        const size_t end = std::min(all.find(' ', at), all.size());
        if (end > at && hay.find(all.substr(at, end - at)) == std::string::npos) return false;
        at = end + 1;
    }
    return true;
}

std::string groupContentsText(size_t models, size_t lights) {
    std::string out;
    auto add = [&](size_t n, const char* one, const char* many) {
        if (n == 0) return;
        if (!out.empty()) out += ", ";
        out += std::to_string(n) + " " + (n == 1 ? one : many);
    };
    add(models, "model", "models");
    add(lights, "light", "lights");
    return out.empty() ? std::string("empty") : out;
}

PlacedOverride decomposePlacement(const glm::mat4& m) {
    PlacedOverride p;
    p.position = glm::vec3(m[3]);
    p.scale = glm::vec3(glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])));
    const glm::vec3 x = p.scale.x > 1e-6f ? glm::vec3(m[0]) / p.scale.x : glm::vec3(1, 0, 0);
    const glm::vec3 y = p.scale.y > 1e-6f ? glm::vec3(m[1]) / p.scale.y : glm::vec3(0, 1, 0);
    const glm::vec3 z = p.scale.z > 1e-6f ? glm::vec3(m[2]) / p.scale.z : glm::vec3(0, 0, 1);
    // Ry * Rx * Rz read back (as a prefab part, EditorPrefabUi.cpp): z = (sin yaw cos pitch, -sin pitch, cos yaw cos
    // pitch); x.y = sin roll cos pitch, y.y = cos roll cos pitch.
    const float pitch = std::asin(std::clamp(-z.y, -1.0f, 1.0f));
    if (std::abs(std::cos(pitch)) < 1e-4f) { // straight up or down: yaw and roll turn about the same line, keep it all in yaw
        p.yawDegrees = glm::degrees(std::atan2(-x.z, x.x));
        p.pitchDegrees = glm::degrees(pitch);
        return p;
    }
    p.yawDegrees = glm::degrees(std::atan2(z.x, z.z));
    p.pitchDegrees = glm::degrees(pitch);
    p.rollDegrees = glm::degrees(std::atan2(x.y, y.y));
    // Rounding from a gizmo drag leaves a thousandth of a degree on an upright thing: it stays upright (and its file
    // keeps no "pitch"/"roll").
    if (std::abs(p.pitchDegrees) < 1e-3f) p.pitchDegrees = 0.0f;
    if (std::abs(p.rollDegrees) < 1e-3f) p.rollDegrees = 0.0f;
    return p;
}

glm::mat4 composePlacement(const PlacedOverride& p) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), p.position);
    m = glm::rotate(m, glm::radians(p.yawDegrees), glm::vec3(0, 1, 0));
    if (p.pitchDegrees != 0.0f) m = glm::rotate(m, glm::radians(p.pitchDegrees), glm::vec3(1, 0, 0));
    if (p.rollDegrees != 0.0f) m = glm::rotate(m, glm::radians(p.rollDegrees), glm::vec3(0, 0, 1));
    return glm::scale(m, p.scale);
}

bool uprightPlacement(const glm::mat4& m) {
    const float up = glm::length(glm::vec3(m[1]));
    return up > 1e-6f && m[1].y / up > 0.99999f; // within about a quarter of a degree of straight up
}

bool boxCopyPlacement(const glm::vec3& centre, const glm::vec3& halfExtents, const glm::quat& turn, PlacedOverride& out) {
    if (glm::dot(turn, turn) < 1e-12f) return false;
    const glm::quat q = glm::normalize(turn);
    out = decomposePlacement(glm::mat4_cast(q)); // its yaw, pitch and roll (an upright box: yaw only)
    out.position = centre - q * glm::vec3(0.0f, halfExtents.y, 0.0f); // the middle of its bottom, along its own down
    out.scale = halfExtents * 2.0f;
    out.tint = glm::vec3(1.0f);
    out.visible = true;
    return true;
}

std::array<glm::vec3, 8> boxCorners(const glm::vec3& lo, const glm::vec3& hi, const glm::mat4& m) {
    std::array<glm::vec3, 8> out;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        out[size_t(i)] = glm::vec3(m * glm::vec4(c, 1.0f));
    }
    return out;
}

bool cornerSnap(const std::vector<glm::vec3>& moving, const std::vector<glm::vec3>& others, float reach, glm::vec3& move, glm::vec3* at) {
    float best = reach * reach;
    bool found = false;
    for (const glm::vec3& a : moving)
        for (const glm::vec3& b : others) {
            const glm::vec3 d = b - a;
            const float d2 = glm::dot(d, d);
            if (d2 <= best) {
                best = d2;
                move = d;
                if (at) *at = b;
                found = true;
            }
        }
    return found;
}

std::vector<std::pair<uint32_t, bool>> PlayRestore::stop(const std::function<bool(uint32_t, bool&)>& shownNow) {
    std::vector<std::pair<uint32_t, bool>> back;
    for (const auto& [id, was] : m_shown)
        if (bool now = was; shownNow(id, now) && now != was) back.emplace_back(id, was);
    m_shown.clear();
    m_playing = false;
    return back;
}

namespace {
// How deep two turned boxes go into each other along `axis` (unit), below 0 when that axis separates them.
float overlapAlong(const OverlapBox& a, const glm::mat3& ra, const OverlapBox& b, const glm::mat3& rb, const glm::vec3& axis) {
    float ea = 0.0f, eb = 0.0f;
    for (int i = 0; i < 3; ++i) {
        ea += std::abs(glm::dot(ra[i], axis)) * a.half[i];
        eb += std::abs(glm::dot(rb[i], axis)) * b.half[i];
    }
    return ea + eb - std::abs(glm::dot(b.centre - a.centre, axis));
}
} // namespace

std::vector<std::pair<size_t, size_t>> overlappingBoxes(const std::vector<OverlapBox>& boxes, float depth, size_t most) {
    std::vector<std::pair<size_t, size_t>> out;
    // Each box's world bounds, swept along x: only boxes whose x spans meet are tried.
    struct Span {
        float lo, hi;
        size_t at;
    };
    std::vector<Span> spans;
    spans.reserve(boxes.size());
    std::vector<glm::mat3> turns(boxes.size());
    std::vector<glm::vec3> reach(boxes.size());
    for (size_t i = 0; i < boxes.size(); ++i) {
        turns[i] = glm::mat3_cast(glm::normalize(boxes[i].turn));
        glm::vec3 r(0.0f);
        for (int k = 0; k < 3; ++k) r += glm::abs(turns[i][k]) * boxes[i].half[k];
        reach[i] = r;
        spans.push_back({ boxes[i].centre.x - r.x, boxes[i].centre.x + r.x, i });
    }
    std::sort(spans.begin(), spans.end(), [](const Span& a, const Span& b) { return a.lo < b.lo; });
    for (size_t s = 0; s < spans.size() && out.size() < most; ++s)
        for (size_t t = s + 1; t < spans.size() && spans[t].lo <= spans[s].hi - depth && out.size() < most; ++t) {
            const size_t i = std::min(spans[s].at, spans[t].at), j = std::max(spans[s].at, spans[t].at);
            const OverlapBox &a = boxes[i], &b = boxes[j];
            if (!((a.moves && !a.resting) || (b.moves && !b.resting)) || (a.group != 0 && a.group == b.group)) continue;
            const glm::vec3 gap = glm::abs(b.centre - a.centre) - (reach[i] + reach[j]);
            if (gap.y > -depth || gap.z > -depth) continue; // their bounds don't go that deep into each other
            bool deep = true;
            for (int k = 0; k < 3 && deep; ++k) deep = overlapAlong(a, turns[i], b, turns[j], turns[i][k]) > depth && overlapAlong(a, turns[i], b, turns[j], turns[j][k]) > depth;
            for (int k = 0; k < 3 && deep; ++k)
                for (int m = 0; m < 3 && deep; ++m) {
                    const glm::vec3 axis = glm::cross(turns[i][k], turns[j][m]);
                    const float len = glm::length(axis);
                    if (len > 1e-4f) deep = overlapAlong(a, turns[i], b, turns[j], axis / len) > depth;
                }
            if (deep) out.emplace_back(i, j);
        }
    return out;
}

glm::vec3 pushApart(const OverlapBox& a, const OverlapBox& b, float gap) {
    const glm::mat3 ra = glm::mat3_cast(glm::normalize(a.turn)), rb = glm::mat3_cast(glm::normalize(b.turn));
    std::array<glm::vec3, 15> axes{};
    size_t n = 0;
    for (int k = 0; k < 3; ++k) axes[n++] = ra[k];
    for (int k = 0; k < 3; ++k) axes[n++] = rb[k];
    for (int k = 0; k < 3; ++k)
        for (int m = 0; m < 3; ++m) {
            const glm::vec3 axis = glm::cross(ra[k], rb[m]);
            const float len = glm::length(axis);
            if (len > 1e-4f) axes[n++] = axis / len;
        }
    float least = 1e30f;
    glm::vec3 along(0.0f, 1.0f, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const float d = overlapAlong(a, ra, b, rb, axes[i]);
        if (d <= 0.0f) return glm::vec3(0.0f); // this axis keeps them apart
        if (d < least - 1e-5f) {
            least = d;
            along = axes[i];
        }
    }
    const float side = glm::dot(b.centre - a.centre, along);
    if (side < 0.0f || (side == 0.0f && along.y < 0.0f)) along = -along; // away from a (straight on top of it: up)
    return along * (least + gap);
}

std::vector<glm::vec3> easeApart(std::vector<OverlapBox> boxes, float depth, float gap, int rounds) {
    std::vector<glm::vec3> moved(boxes.size(), glm::vec3(0.0f));
    const auto shift = [&](size_t i, const glm::vec3& by) {
        if (boxes[i].group == 0) {
            boxes[i].centre += by;
            moved[i] += by;
            return;
        }
        for (size_t k = 0; k < boxes.size(); ++k) // the whole group, so a breakable's pieces stay together
            if (boxes[k].group == boxes[i].group) {
                boxes[k].centre += by;
                moved[k] += by;
            }
    };
    for (int round = 0; round < rounds; ++round) {
        const std::vector<std::pair<size_t, size_t>> pairs = overlappingBoxes(boxes, depth, 100000);
        if (pairs.empty()) break;
        for (const auto& [i, j] : pairs) {
            const glm::vec3 push = pushApart(boxes[i], boxes[j], gap); // takes j out of i, with this round's moves
            if (push == glm::vec3(0.0f)) continue;
            if (boxes[i].moves && boxes[j].moves) {
                shift(i, push * -0.5f);
                shift(j, push * 0.5f);
            } else if (boxes[j].moves) shift(j, push);
            else shift(i, -push);
        }
    }
    return moved;
}

std::string pivotSpot(const glm::vec3& lo, const glm::vec3& hi) {
    // Each axis: 0 off the box, 1 inside, 2 in its middle, 3 on a side.
    const auto where = [&](int i) {
        const float size = hi[i] - lo[i], close = std::max(size * 0.05f, 0.005f);
        if (lo[i] - close > 0.0f || hi[i] + close < 0.0f) return 0;
        if (std::abs(lo[i]) <= close || std::abs(hi[i]) <= close) return 3;
        if (std::abs((lo[i] + hi[i]) * 0.5f) <= close) return 2;
        return 1;
    };
    const int x = where(0), y = where(1), z = where(2);
    if (x == 0 || y == 0 || z == 0) return "outside";
    const int sides = (x == 3 ? 1 : 0) + (z == 3 ? 1 : 0);
    std::string across = sides == 2 ? "corner" : sides == 1 ? "edge" : x == 2 && z == 2 ? "middle" : "inside";
    if (y == 3) return (std::abs(lo.y) <= std::abs(hi.y) ? "bottom " : "top ") + across;
    return across;
}

std::string colliderName(const glm::vec3& centre, const glm::quat& turn, const glm::vec3& halfExtents, const glm::vec3& middle) {
    int thin = 0;
    for (int i = 1; i < 3; ++i)
        if (halfExtents[i] < halfExtents[thin]) thin = i;
    float other = 1e30f;
    for (int i = 0; i < 3; ++i)
        if (i != thin) other = std::min(other, halfExtents[i]);
    if (halfExtents[thin] * 2.0f > other) return "Block"; // not a slab: as thick as it is wide, near enough
    glm::vec3 axis(0.0f);
    axis[thin] = 1.0f;
    const glm::vec3 across = turn * axis; // the slab's thin way, in the world
    if (std::abs(across.y) >= std::max(std::abs(across.x), std::abs(across.z))) return centre.y <= middle.y ? "Floor" : "Ceiling";
    if (std::abs(across.x) >= std::abs(across.z)) return centre.x >= middle.x ? "Wall east" : "Wall west";
    return centre.z >= middle.z ? "Wall south" : "Wall north";
}

} // namespace khy
