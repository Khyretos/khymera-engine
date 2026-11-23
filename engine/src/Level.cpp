#include "kke/Level.h"
#include "kke/Text.h"
#include "kke/Parse.h"

#include <cctype>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>
#include <system_error>

namespace kke {

using nlohmann::json;

const char* levelShapeName(LevelShape s) {
    switch (s) {
    case LevelShape::Wedge: return "wedge";
    case LevelShape::Cylinder: return "cylinder";
    case LevelShape::Stairs: return "stairs";
    default: return "box";
    }
}

bool levelShapeFromName(const std::string& n, LevelShape& out) {
    for (LevelShape s : { LevelShape::Box, LevelShape::Wedge, LevelShape::Cylinder, LevelShape::Stairs })
        if (n == levelShapeName(s)) {
            out = s;
            return true;
        }
    return false;
}

float snapToGrid(float v, float grid) { return grid > 0.0f ? std::round(v / grid) * grid : v; }
bool resizeBrushFace(LevelBrush& b, int axis, float sign, float reach, float grid) {
    if (axis < 0 || axis > 2) return false;
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    const glm::vec3 dir = axis == 0 ? glm::vec3(cs, 0, -sn) : axis == 1 ? glm::vec3(0, 1, 0) : glm::vec3(sn, 0, cs);
    const float g = grid > 0.0f ? grid : 0.25f;
    const float newSize = std::max(g, snapToGrid(reach + b.size[axis] * 0.5f, g));
    if (std::abs(newSize - b.size[axis]) <= 1e-4f) return false;
    b.position += dir * (sign * (newSize - b.size[axis]) * 0.5f);
    b.size[axis] = newSize;
    return true;
}

glm::vec3 snapToGrid(const glm::vec3& v, float grid) { return { snapToGrid(v.x, grid), snapToGrid(v.y, grid), snapToGrid(v.z, grid) }; }

namespace {
json vec(const glm::vec3& v) { return json::array({ std::round(v.x * 1000.0f) / 1000.0f, std::round(v.y * 1000.0f) / 1000.0f, std::round(v.z * 1000.0f) / 1000.0f }); }
bool readVec(const json& o, const char* key, glm::vec3& out) {
    const auto it = o.find(key);
    if (it == o.end()) return true;
    if (!it->is_array() || it->size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!(*it)[size_t(i)].is_number()) return false;
        out[i] = (*it)[size_t(i)].get<float>();
    }
    return true;
}
} // namespace

std::string Level::toJson() const {
    json j;
    j["version"] = 1;
    j["grid"] = grid;
    j["brushes"] = json::array();
    for (const LevelBrush& b : brushes) {
        json o;
        if (!b.name.empty()) o["name"] = b.name;
        o["shape"] = levelShapeName(b.shape);
        o["pos"] = vec(b.position);
        o["size"] = vec(b.size);
        if (b.yaw != 0.0f) o["yaw"] = b.yaw;
        if (!b.material.empty()) o["material"] = b.material;
        j["brushes"].push_back(o);
    }
    j["entities"] = json::array();
    for (const LevelEntity& e : entities) {
        json o;
        o["class"] = e.classname;
        o["pos"] = vec(e.position);
        if (e.yaw != 0.0f) o["yaw"] = e.yaw;
        if (!e.props.empty()) o["props"] = e.props;
        j["entities"].push_back(o);
    }
    return j.dump(2) + "\n";
}

bool Level::fromJson(const std::string& text, std::string* error) {
    const json j = json::parse(text, nullptr, false);
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (j.is_discarded() || !j.is_object()) return fail("not JSON, or not an object");
    Level read;
    read.grid = std::max(j.value("grid", 0.5f), 0.0f);
    if (const auto it = j.find("brushes"); it != j.end()) {
        if (!it->is_array()) return fail("\"brushes\" is not a list");
        for (const json& o : *it) {
            if (!o.is_object()) return fail("a brush is not an object");
            LevelBrush b;
            b.name = o.value("name", std::string());
            if (!levelShapeFromName(o.value("shape", std::string("box")), b.shape)) return fail("brush shape must be box, wedge, cylinder or stairs");
            if (!readVec(o, "pos", b.position) || !readVec(o, "size", b.size)) return fail("brush pos and size are [x, y, z]");
            b.yaw = o.value("yaw", 0.0f);
            b.material = o.value("material", std::string());
            read.brushes.push_back(std::move(b));
        }
    }
    if (const auto it = j.find("entities"); it != j.end()) {
        if (!it->is_array()) return fail("\"entities\" is not a list");
        for (const json& o : *it) {
            if (!o.is_object()) return fail("an entity is not an object");
            LevelEntity e;
            e.classname = o.value("class", std::string());
            if (e.classname.empty()) return fail("an entity has no \"class\"");
            if (!readVec(o, "pos", e.position)) return fail("entity pos is [x, y, z]");
            e.yaw = o.value("yaw", 0.0f);
            if (const auto p = o.find("props"); p != o.end() && p->is_object())
                for (const auto& [k, v] : p->items()) e.props[k] = v.is_string() ? v.get<std::string>() : v.dump();
            read.entities.push_back(std::move(e));
        }
    }
    *this = std::move(read);
    return true;
}

bool Level::load(const std::string& file, std::string* error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file + ": can't open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return fromJson(ss.str(), error);
}

bool Level::save(const std::string& file, std::string* error) const {
    std::error_code ec;
    if (const auto parent = std::filesystem::path(file).parent_path(); !parent.empty()) std::filesystem::create_directories(parent, ec);
    const std::string temp = file + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << toJson();
        if (!out) {
            if (error) *error = temp + ": can't write";
            return false;
        }
    }
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        if (error) *error = file + ": " + ec.message();
        return false;
    }
    return true;
}

bool brushContains(const LevelBrush& b, const glm::vec3& point) {
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    glm::vec3 d = point - b.position;
    // into the brush's own space (undo the turn about up)
    const glm::vec3 l(d.x * cs - d.z * sn, d.y, d.x * sn + d.z * cs);
    const glm::vec3 h = b.size * 0.5f;
    if (std::abs(l.x) > h.x || std::abs(l.y) > h.y || std::abs(l.z) > h.z) return false;
    switch (b.shape) {
    case LevelShape::Cylinder: return (l.x * l.x) / std::max(h.x * h.x, 1e-6f) + (l.z * l.z) / std::max(h.z * h.z, 1e-6f) <= 1.0f;
    case LevelShape::Wedge: { // full height at +z, down to nothing at -z
        const float t = (l.z + h.z) / std::max(b.size.z, 1e-6f);
        return (l.y + h.y) <= t * b.size.y + 1e-4f;
    }
    case LevelShape::Stairs: { // eight steps rising toward +z
        const float t = std::floor((l.z + h.z) / std::max(b.size.z, 1e-6f) * 8.0f) + 1.0f;
        return (l.y + h.y) <= std::min(t / 8.0f, 1.0f) * b.size.y + 1e-4f;
    }
    default: return true;
    }
}

std::vector<LevelProblem> levelProblems(const Level& level, float cell) {
    using K = LevelProblem::Kind;
    std::vector<LevelProblem> out;
    auto add = [&](K kind, std::string text, int brush = -1, int entity = -1) { out.push_back({ kind, std::move(text), brush, entity }); };
    auto nameOf = [&](size_t i) { return level.brushes[i].name.empty() ? "brush " + std::to_string(i + 1) : level.brushes[i].name; };
    for (size_t i = 0; i < level.brushes.size(); ++i) {
        const LevelBrush& b = level.brushes[i];
        if (b.size.x <= 0.001f || b.size.y <= 0.001f || b.size.z <= 0.001f) add(K::Error, nameOf(i) + " has no size (a side is 0): it is not a solid.", int(i));
        for (size_t k = 0; k < i; ++k) {
            const LevelBrush& o = level.brushes[k];
            if (o.shape == b.shape && glm::distance(o.position, b.position) < 0.001f && glm::distance(o.size, b.size) < 0.001f && std::abs(o.yaw - b.yaw) < 0.01f)
                add(K::Warning, nameOf(i) + " sits exactly on " + nameOf(k) + ": a duplicate.", int(i));
        }
        if (level.grid > 0.0f) {
            const glm::vec3 lo = b.position - b.size * 0.5f, s = snapToGrid(lo, level.grid);
            if (b.yaw == 0.0f && glm::distance(lo, s) > 0.001f) add(K::Info, nameOf(i) + " is off the " + kke::floatText(level.grid).substr(0, 4) + " m grid (gaps and overlaps can follow).", int(i));
        }
    }
    int start = -1;
    for (size_t i = 0; i < level.entities.size(); ++i)
        if (level.entities[i].classname == "info_player_start" || level.entities[i].classname == "player_start") {
            start = int(i);
            break;
        }
    if (start < 0) add(K::Error, "No player start: add an entity called info_player_start.");
    if (start >= 0)
        for (size_t i = 0; i < level.brushes.size(); ++i)
            if (brushContains(level.brushes[i], level.entities[size_t(start)].position + glm::vec3(0, 0.1f, 0)))
                add(K::Error, "The player start is inside " + nameOf(i) + ".", int(i), start);
    // Leak: flood the empty space from the start; if it reaches the edge of the level's box it is open to the outside.
    if (start >= 0 && !level.brushes.empty()) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const LevelBrush& b : level.brushes) {
            const float r = 0.5f * glm::length(b.size) + 0.01f;
            lo = glm::min(lo, b.position - glm::vec3(r));
            hi = glm::max(hi, b.position + glm::vec3(r));
        }
        const glm::vec3 sp = level.entities[size_t(start)].position + glm::vec3(0, cell * 0.5f, 0);
        lo = glm::min(lo, sp) - glm::vec3(cell * 2.0f);
        hi = glm::max(hi, sp) + glm::vec3(cell * 2.0f);
        const glm::ivec3 n = glm::max(glm::ivec3(glm::ceil((hi - lo) / cell)), glm::ivec3(3));
        if (double(n.x) * n.y * n.z > 4.0e6) {
            add(K::Info, "The level is too big to check for leaks on a " + kke::floatText(cell).substr(0, 4) + " m grid.");
        } else {
            auto centre = [&](const glm::ivec3& c) { return lo + (glm::vec3(c) + 0.5f) * cell; };
            auto solid = [&](const glm::ivec3& c) {
                const glm::vec3 p = centre(c);
                for (const LevelBrush& b : level.brushes)
                    if (brushContains(b, p)) return true;
                return false;
            };
            std::vector<char> seen(size_t(n.x) * size_t(n.y) * size_t(n.z), 0);
            auto idx = [&](const glm::ivec3& c) { return (size_t(c.z) * size_t(n.y) + size_t(c.y)) * size_t(n.x) + size_t(c.x); };
            glm::ivec3 s0 = glm::clamp(glm::ivec3(glm::floor((sp - lo) / cell)), glm::ivec3(0), n - 1);
            if (!solid(s0)) {
                std::queue<glm::ivec3> q;
                q.push(s0);
                seen[idx(s0)] = 1;
                bool leak = false;
                const glm::ivec3 dirs[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                while (!q.empty() && !leak) {
                    const glm::ivec3 c = q.front();
                    q.pop();
                    for (const glm::ivec3& d : dirs) {
                        const glm::ivec3 m = c + d;
                        if (m.x < 0 || m.y < 0 || m.z < 0 || m.x >= n.x || m.y >= n.y || m.z >= n.z) {
                            leak = true;
                            break;
                        }
                        if (seen[idx(m)] || solid(m)) continue;
                        seen[idx(m)] = 1;
                        q.push(m);
                    }
                }
                if (leak) add(K::Error, "LEAK: the space around the player start is open to the outside, so this is not a closed room.", -1, start);
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------- .map import

namespace {

struct Tok {
    std::string text;
    bool quoted = false;
};

// Splits a .map into { } ( ) [ ] and words; "quoted strings" keep their spaces; // comments go.
std::vector<Tok> tokens(const std::string& s) {
    std::vector<Tok> out;
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
        } else if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            while (i < s.size() && s[i] != '\n') ++i;
        } else if (c == '"') {
            size_t e = s.find('"', i + 1);
            if (e == std::string::npos) e = s.size();
            out.push_back({ s.substr(i + 1, e - i - 1), true });
            i = e + 1;
        } else if (std::string("{}()[]").find(c) != std::string::npos) {
            out.push_back({ std::string(1, c), false });
            ++i;
        } else {
            size_t e = i;
            while (e < s.size() && !std::isspace(static_cast<unsigned char>(s[e])) && std::string("{}()[]\"").find(s[e]) == std::string::npos) ++e;
            out.push_back({ s.substr(i, e - i), false });
            i = e;
        }
    }
    return out;
}

struct Plane {
    glm::dvec3 n;
    double d;
};

// The corners a convex brush has: every three planes that meet in a point inside all of them.
std::vector<glm::dvec3> brushCorners(std::vector<Plane> planes) {
    for (int flip = 0; flip < 2; ++flip) {
        std::vector<glm::dvec3> pts;
        const size_t np = planes.size();
        for (size_t a = 0; a < np; ++a)
            for (size_t b = a + 1; b < np; ++b)
                for (size_t c = b + 1; c < np; ++c) {
                    const glm::dvec3 bc = glm::cross(planes[b].n, planes[c].n);
                    const double den = glm::dot(planes[a].n, bc);
                    if (std::abs(den) < 1e-9) continue;
                    const glm::dvec3 p = (planes[a].d * bc + planes[b].d * glm::cross(planes[c].n, planes[a].n) + planes[c].d * glm::cross(planes[a].n, planes[b].n)) / den;
                    bool inside = true;
                    for (const Plane& pl : planes)
                        if (glm::dot(pl.n, p) - pl.d > 0.01) {
                            inside = false;
                            break;
                        }
                    if (inside) pts.push_back(p);
                }
        if (pts.size() >= 4) return pts;
        for (Plane& pl : planes) { // the points ran the other way round: turn the planes
            pl.n = -pl.n;
            pl.d = -pl.d;
        }
    }
    return {};
}

} // namespace

bool importMap(const std::string& text, Level& out, std::string* error, std::vector<std::string>* report, float scale) {
    const std::vector<Tok> t = tokens(text);
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    Level level;
    auto toLevel = [&](const glm::dvec3& q) { return glm::vec3(float(q.x) * scale, float(q.z) * scale, float(-q.y) * scale); }; // Z up -> Y up
    size_t i = 0;
    int brushNo = 0, sloped = 0, skipped = 0;
    auto num = [&](double& v) {
        if (i >= t.size()) return false;
        char* end = nullptr;
        v = std::strtod(t[i].text.c_str(), &end);
        if (end == t[i].text.c_str()) return false;
        ++i;
        return true;
    };
    while (i < t.size()) {
        if (t[i].text != "{" || t[i].quoted) return fail("expected '{' to start an entity, found '" + t[i].text + "'");
        ++i;
        std::map<std::string, std::string> props;
        std::vector<std::pair<glm::dvec3, glm::dvec3>> boxes; // each brush's box in map units
        while (i < t.size() && !(t[i].text == "}" && !t[i].quoted)) {
            if (t[i].quoted) { // "key" "value"
                if (i + 1 >= t.size() || !t[i + 1].quoted) return fail("a property \"" + t[i].text + "\" has no value");
                props[t[i].text] = t[i + 1].text;
                i += 2;
            } else if (t[i].text == "{") { // a brush
                ++i;
                std::vector<Plane> planes;
                while (i < t.size() && !(t[i].text == "}" && !t[i].quoted)) {
                    glm::dvec3 p[3];
                    for (int k = 0; k < 3; ++k) {
                        if (i >= t.size() || t[i].text != "(") return fail("a face must start with ( x y z )");
                        ++i;
                        if (!num(p[k].x) || !num(p[k].y) || !num(p[k].z)) return fail("a face point is not three numbers");
                        if (i >= t.size() || t[i].text != ")") return fail("a face point is not closed with )");
                        ++i;
                    }
                    if (i >= t.size()) return fail("a face has no texture name");
                    ++i; // the texture; then the offsets: Quake "x y rot sx sy" or Valve 220 "[ ux uy uz o ] [ vx vy vz o ] rot sx sy"
                    while (i < t.size() && !t[i].quoted && t[i].text != "(" && t[i].text != "}") ++i;
                    const glm::dvec3 n = glm::cross(p[2] - p[0], p[1] - p[0]);
                    if (glm::length(n) < 1e-9) continue; // a face with no area
                    const glm::dvec3 nn = glm::normalize(n);
                    planes.push_back({ nn, glm::dot(nn, p[0]) });
                }
                if (i >= t.size()) return fail("a brush is not closed with }");
                ++i; // the brush's }
                ++brushNo;
                const std::vector<glm::dvec3> pts = brushCorners(planes);
                if (pts.empty()) {
                    ++skipped;
                    if (report) report->push_back("brush " + std::to_string(brushNo) + " has no volume (its planes do not close): left out");
                    continue;
                }
                glm::dvec3 lo(1e18), hi(-1e18);
                for (const glm::dvec3& p : pts) {
                    lo = glm::min(lo, p);
                    hi = glm::max(hi, p);
                }
                // A box has every plane axis aligned; anything else is a slope, a turned wall or a cylinder.
                bool aligned = true;
                for (const Plane& pl : planes) {
                    const double m = std::max({ std::abs(pl.n.x), std::abs(pl.n.y), std::abs(pl.n.z) });
                    if (m < 0.999) aligned = false;
                }
                if (!aligned) ++sloped;
                boxes.push_back({ lo, hi });
            } else {
                return fail("unexpected '" + t[i].text + "' in an entity");
            }
        }
        if (i >= t.size()) return fail("an entity is not closed with }");
        ++i; // the entity's }
        const std::string cls = props.count("classname") ? props["classname"] : "";
        if (cls == "worldspawn" || (cls.empty() && !boxes.empty()) || cls.rfind("func_", 0) == 0) {
            for (const auto& [lo, hi] : boxes) {
                LevelBrush b;
                const glm::vec3 a = toLevel(lo), c = toLevel(hi);
                const glm::vec3 mn = glm::min(a, c), mx = glm::max(a, c);
                b.position = (mn + mx) * 0.5f;
                b.size = mx - mn;
                b.name = cls == "worldspawn" || cls.empty() ? "brush " + std::to_string(level.brushes.size() + 1) : cls + " " + std::to_string(level.brushes.size() + 1);
                level.brushes.push_back(std::move(b));
            }
        } else if (!cls.empty()) {
            LevelEntity e;
            e.classname = cls;
            if (props.count("origin")) {
                std::istringstream is(props["origin"]);
                glm::dvec3 o(0.0);
                is >> o.x >> o.y >> o.z;
                e.position = toLevel(o);
            }
            if (props.count("angle")) e.yaw = kke::toFloat(props["angle"].c_str());
            for (const auto& [k, v] : props)
                if (k != "classname" && k != "origin" && k != "angle") e.props[k] = v;
            level.entities.push_back(std::move(e));
        }
    }
    if (report) {
        if (sloped) report->push_back(std::to_string(sloped) + " brush(es) are not plain boxes (slopes, turned walls, cylinders): kept as the box that holds them");
        if (skipped) report->push_back(std::to_string(skipped) + " brush(es) left out");
    }
    out = std::move(level);
    return true;
}

} // namespace kke
