// The joint library (khy/JointLibrary.h).
#include "khy/DataFile.h"
#include "khy/JointLibrary.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace khy {

bool jointMotionValid(const std::string& m) { return m == "pull" || m == "twist" || m == "pry" || m == "cut"; }

JointLibrary::JointLibrary() {
    // Real-ish numbers bent for games. Point: N per joint (a 3 in nail withdraws at about 600 N, shears at 900 N).
    // Surface: Pa over the shared face (gypsum plaster ~0.15 MPa pulled, glue ~0.5 MPa, mortar ~0.2 MPa).
    auto add = [this](const char* name, JointKind kind, float pull, float shear, const char* undo, const char* tool, const char* tie, const char* tieTool) {
        JointType t;
        t.name = name;
        t.kind = kind;
        t.pull = pull;
        t.shear = shear;
        t.undo = undo;
        t.tool = tool;
        t.tie = tie;
        t.tieTool = tieTool;
        m_types.push_back(std::move(t));
    };
    add("nail", JointKind::Point, 600.0f, 900.0f, "pull", "claw hammer", "hammer", "hammer");
    add("screw", JointKind::Point, 1800.0f, 1500.0f, "twist", "impact driver", "drive", "impact driver");
    add("bracket", JointKind::Point, 3000.0f, 3000.0f, "pry", "crowbar", "hammer", "hammer");
    add("rebar", JointKind::Point, 20000.0f, 15000.0f, "cut", "bolt cutter", "bolt", "rebar tier");
    add("plaster", JointKind::Surface, 150000.0f, 300000.0f, "pry", "crowbar", "spread", "trowel");
    add("glue", JointKind::Surface, 500000.0f, 1000000.0f, "cut", "putty knife", "spread", "glue gun");
    add("mortar", JointKind::Surface, 200000.0f, 500000.0f, "pry", "chisel", "spread", "trowel");
}

const JointType* JointLibrary::find(const std::string& name) const {
    for (const JointType& t : m_types)
        if (t.name == name) return &t;
    return nullptr;
}

bool JointLibrary::set(const JointType& type, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = std::string("joint type '") + type.name + "': " + why;
        return false;
    };
    if (type.name.empty()) return fail("needs a name");
    if (type.pull < 0.0f || type.shear < 0.0f) return fail("strength can't be negative");
    if (!jointMotionValid(type.undo)) return fail("undo must be pull, twist, pry or cut");
    for (JointType& t : m_types)
        if (t.name == type.name) {
            t = type;
            ++m_version;
            return true;
        }
    m_types.push_back(type);
    ++m_version;
    return true;
}

bool JointLibrary::remove(const std::string& name) {
    const auto it = std::find_if(m_types.begin(), m_types.end(), [&](const JointType& t) { return t.name == name; });
    if (it == m_types.end()) return false;
    m_types.erase(it);
    ++m_version;
    return true;
}

bool JointLibrary::parseJson(const std::string& text, std::string* error) try {
    nlohmann::json j = khy::datafile::parseJsonSafe(text);
    if (j.is_discarded() || !j.is_object() || !j.contains("joints") || !j["joints"].is_array()) {
        if (error) *error = "not a joints file: expected {\"joints\": [...]}";
        return false;
    }
    for (const nlohmann::json& r : j["joints"]) {
        if (!r.is_object()) {
            if (error) *error = "a joints row is not an object";
            return false;
        }
        JointType t;
        if (const JointType* old = find(r.value("name", std::string()))) t = *old; // a row changes only what it names
        t.name = r.value("name", std::string());
        const std::string kind = r.value("kind", t.kind == JointKind::Point ? "point" : "surface");
        if (kind != "point" && kind != "surface") {
            if (error) *error = "joint type '" + t.name + "': kind must be point or surface";
            return false;
        }
        t.kind = kind == "point" ? JointKind::Point : JointKind::Surface;
        t.model = r.value("model", t.model);
        t.pull = r.value("pull", t.pull);
        t.shear = r.value("shear", t.shear);
        t.undo = r.value("undo", t.undo);
        t.tool = r.value("tool", t.tool);
        t.tie = r.value("tie", t.tie);
        t.tieTool = r.value("tieTool", t.tieTool);
        if (!set(t, error)) return false;
    }
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

bool JointLibrary::loadJson(const std::string& path, std::string* error) {
    std::ifstream in(path);
    if (!in) {
        if (error) *error = "can't read " + path;
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return parseJson(ss.str(), error);
}

std::string JointLibrary::toJson() const {
    nlohmann::json rows = nlohmann::json::array();
    for (const JointType& t : m_types)
        rows.push_back({ { "name", t.name }, { "kind", t.kind == JointKind::Point ? "point" : "surface" }, { "model", t.model },
                         { "pull", t.pull }, { "shear", t.shear }, { "undo", t.undo }, { "tool", t.tool }, { "tie", t.tie },
                         { "tieTool", t.tieTool } });
    return nlohmann::json{ { "joints", rows } }.dump(2) + "\n";
}

bool JointLibrary::saveJson(const std::string& path, std::string* error) const {
    std::ofstream out(path);
    if (!out) {
        if (error) *error = "can't write " + path;
        return false;
    }
    out << toJson();
    return bool(out);
}

} // namespace khy
