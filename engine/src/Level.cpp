#include "khy/Level.h"
#include "khy/Isolation.h"
#include "khy/ModelAsset.h"
#include "khy/Text.h"
#include "khy/Uuid.h"
#include "khy/Parse.h"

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
#include <unordered_map>

namespace khy {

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
// A brush's own axis (0 width, 1 height, 2 depth) in the world, turned by its yaw.
glm::vec3 brushAxis(const LevelBrush& b, int axis) {
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    return axis == 0 ? glm::vec3(cs, 0, -sn) : axis == 1 ? glm::vec3(0, 1, 0) : glm::vec3(sn, 0, cs);
}
} // namespace

bool resizeBrushFaceTo(LevelBrush& b, int axis, float sign, float reach, float minSize) {
    if (axis < 0 || axis > 2) return false;
    const float newSize = std::max(std::max(minSize, 1e-3f), reach + b.size[axis] * 0.5f);
    if (std::abs(newSize - b.size[axis]) <= 1e-5f) return false;
    b.position += brushAxis(b, axis) * (sign * (newSize - b.size[axis]) * 0.5f);
    b.size[axis] = newSize;
    return true;
}

LevelBrush extrudeBrushFace(const LevelBrush& from, int axis, float sign, float reach, float grid) {
    LevelBrush b = from;
    b.id.clear();
    b.name = (from.name.empty() ? std::string(levelShapeName(from.shape)) : from.name) + " extruded";
    if (axis < 0 || axis > 2) axis = 1;
    sign = sign < 0.0f ? -1.0f : 1.0f;
    const bool keeps = from.shape == LevelShape::Box || (from.shape == LevelShape::Cylinder && axis == 1);
    if (!keeps) b.shape = LevelShape::Box;
    const float g = grid > 0.0f ? grid : 0.25f;
    const float depth = std::max(g, snapToGrid(reach, g));
    b.size[axis] = depth;
    // From the face outward: the face lies from.size/2 from the old centre, the new centre depth/2 beyond it.
    b.position = from.position + brushAxis(from, axis) * (sign * (from.size[axis] * 0.5f + depth * 0.5f));
    return b;
}

void brushBounds(const LevelBrush& b, glm::vec3& lo, glm::vec3& hi) {
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    const glm::vec3 h = b.size * 0.5f;
    const glm::vec3 ax = brushAxis(b, 0), az = brushAxis(b, 2);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 l((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z);
        const glm::vec3 w = b.position + ax * l.x + glm::vec3(0.0f, l.y, 0.0f) + az * l.z;
        lo = glm::min(lo, w);
        hi = glm::max(hi, w);
    }
}

float snapToEdges(float value, const std::vector<float>& edges, float reach, bool* snapped) {
    float best = value, bestGap = reach;
    bool found = false;
    for (float e : edges) {
        const float gap = std::abs(e - value);
        if (gap <= bestGap) {
            bestGap = gap;
            best = e;
            found = true;
        }
    }
    if (snapped) *snapped = found;
    return best;
}

glm::vec3 snapBrushToBoxes(const LevelBrush& brush, const std::vector<LevelSnapBox>& boxes, float reach, const glm::bvec3& axes) {
    glm::vec3 lo, hi;
    brushBounds(brush, lo, hi);
    glm::vec3 move(0.0f);
    for (int a = 0; a < 3; ++a) {
        if (!axes[a]) continue;
        float best = reach;
        bool found = false;
        for (const LevelSnapBox& box : boxes) {
            bool close = true;
            for (int o = 0; o < 3 && close; ++o)
                if (o != a) close = box.lo[o] <= hi[o] + reach && box.hi[o] >= lo[o] - reach;
            if (!close) continue;
            for (float edge : { box.lo[a], box.hi[a] })
                for (float face : { lo[a], hi[a] }) {
                    const float d = edge - face;
                    if (std::abs(d) <= std::abs(best) && (!found || std::abs(d) < std::abs(best))) {
                        best = d;
                        found = true;
                    }
                }
        }
        if (found) move[a] = best;
    }
    return move;
}

namespace {

std::string fixUp(std::string text, const std::map<std::string, std::string>& fix) {
    for (const auto& [key, value] : fix) {
        for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + value.size())) text.replace(at, key.size(), value);
    }
    return text;
}

bool expandInto(Level& level, const std::function<bool(const std::string&, Level&, std::string*)>& load, std::vector<std::string>& stack,
                std::string* error) {
    std::vector<LevelEntity> kept;
    std::vector<LevelBrush> addBrushes;
    std::vector<LevelEntity> addEntities;
    for (const LevelEntity& e : level.entities) {
        if (e.classname != "func_instance") {
            kept.push_back(e);
            continue;
        }
        const auto f = e.props.find("file");
        if (f == e.props.end() || f->second.empty()) {
            if (error) *error = "a func_instance has no file";
            return false;
        }
        if (std::find(stack.begin(), stack.end(), f->second) != stack.end() || stack.size() >= 8) {
            if (error) *error = "instance " + f->second + " places itself (or more than 8 deep)";
            return false;
        }
        Level inner;
        if (!load(f->second, inner, error)) return false;
        stack.push_back(f->second);
        const bool ok = expandInto(inner, load, stack, error);
        stack.pop_back();
        if (!ok) return false;
        std::map<std::string, std::string> fix;
        for (const auto& [k, v] : e.props)
            if (!k.empty() && k[0] == '$') fix[k] = v;
        const float rad = e.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
        auto place = [&](const glm::vec3& p) { return e.position + glm::vec3(p.x * cs + p.z * sn, p.y, -p.x * sn + p.z * cs); };
        for (LevelBrush b : inner.brushes) {
            b.id.clear();
            b.name = fixUp(b.name, fix);
            b.position = place(b.position);
            b.yaw += e.yaw;
            addBrushes.push_back(std::move(b));
        }
        for (LevelEntity ie : inner.entities) {
            ie.id.clear();
            ie.position = place(ie.position);
            ie.yaw += e.yaw;
            for (auto& [k, v] : ie.props) v = fixUp(v, fix);
            addEntities.push_back(std::move(ie));
        }
    }
    level.entities = std::move(kept);
    level.brushes.insert(level.brushes.end(), addBrushes.begin(), addBrushes.end());
    level.entities.insert(level.entities.end(), addEntities.begin(), addEntities.end());
    return true;
}

} // namespace

bool expandLevelInstances(Level& level, const std::function<bool(const std::string&, Level&, std::string*)>& load, std::string* error) {
    std::vector<std::string> stack;
    return expandInto(level, load, stack, error);
}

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
// A valid UUID in "id", else "" (a damaged id is replaced by ensureIds).
std::string idFrom(const json& o) {
    const std::string id = o.value("id", std::string());
    const auto parsed = Uuid::parse(id);
    return parsed ? parsed->str() : std::string();
}
} // namespace

bool Level::ensureIds() {
    bool changed = false;
    std::set<std::string> seen;
    auto fix = [&](std::string& id) {
        if (id.empty() || !seen.insert(id).second) { // missing, or a copy of another's
            do id = Uuid::make().str();
            while (!seen.insert(id).second);
            changed = true;
        }
    };
    for (LevelBrush& b : brushes) fix(b.id);
    for (LevelEntity& e : entities) fix(e.id);
    return changed;
}

const LevelEntity* Level::findEntity(const std::string& id) const {
    for (const LevelEntity& e : entities)
        if (!id.empty() && e.id == id) return &e;
    return nullptr;
}

const LevelBrush* Level::findBrush(const std::string& id) const {
    for (const LevelBrush& b : brushes)
        if (!id.empty() && b.id == id) return &b;
    return nullptr;
}

std::string Level::toJson() const {
    json j;
    j["version"] = 1;
    j["grid"] = grid;
    j["brushes"] = json::array();
    for (const LevelBrush& b : brushes) {
        json o;
        if (!b.id.empty()) o["id"] = b.id;
        if (!b.name.empty()) o["name"] = b.name;
        o["shape"] = levelShapeName(b.shape);
        o["pos"] = vec(b.position);
        o["size"] = vec(b.size);
        if (b.yaw != 0.0f) o["yaw"] = b.yaw;
        if (!b.material.empty()) o["material"] = b.material;
        if (b.subtract) o["op"] = "subtract";
        if (!b.layers.empty()) o["layers"] = b.layers;
        if (!b.collidesWith.empty()) o["collidesWith"] = b.collidesWith;
        j["brushes"].push_back(o);
    }
    j["entities"] = json::array();
    for (const LevelEntity& e : entities) {
        json o;
        if (!e.id.empty()) o["id"] = e.id;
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
            b.id = idFrom(o);
            if (!levelShapeFromName(o.value("shape", std::string("box")), b.shape)) return fail("brush shape must be box, wedge, cylinder or stairs");
            if (!readVec(o, "pos", b.position) || !readVec(o, "size", b.size)) return fail("brush pos and size are [x, y, z]");
            b.yaw = o.value("yaw", 0.0f);
            b.material = o.value("material", std::string());
            const std::string op = o.value("op", std::string("add"));
            if (op != "add" && op != "subtract") return fail("brush op must be add or subtract");
            b.subtract = op == "subtract";
            for (const char* key : { "layers", "collidesWith" })
                if (const auto l = o.find(key); l != o.end()) {
                    if (!l->is_array()) return fail(std::string("brush ") + key + " is a list of layer names");
                    for (const json& n : *l) {
                        if (!n.is_string()) return fail(std::string("brush ") + key + " is a list of layer names");
                        (std::string(key) == "layers" ? b.layers : b.collidesWith).push_back(n.get<std::string>());
                    }
                }
            read.brushes.push_back(std::move(b));
        }
    }
    if (const auto it = j.find("entities"); it != j.end()) {
        if (!it->is_array()) return fail("\"entities\" is not a list");
        for (const json& o : *it) {
            if (!o.is_object()) return fail("an entity is not an object");
            LevelEntity e;
            e.id = idFrom(o);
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
    isolation::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file + ": can't open";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return fromJson(ss.str(), error);
}

bool Level::differsFrom(const std::string& file) const {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return !brushes.empty() || !entities.empty();
    Level there;
    return !there.load(file) || there.toJson() != toJson();
}

std::string freeLevelName(const std::string& folder, const std::string& base) {
    std::error_code ec;
    std::string name = base;
    for (int n = 2; std::filesystem::exists(std::filesystem::path(folder) / (name + ".level.json"), ec); ++n) name = base + "_" + std::to_string(n);
    return name;
}

bool Level::save(const std::string& file, std::string* error) const {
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

bool levelSolidAt(const Level& level, const glm::vec3& p) {
    bool solid = false;
    for (const LevelBrush& b : level.brushes)
        if (b.subtract == solid && brushContains(b, p)) solid = !b.subtract;
    return solid;
}

csg::Solid brushSolid(const LevelBrush& b, int tag) {
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    const glm::vec3 h = b.size * 0.5f;
    auto world = [&](const glm::vec3& l) { return b.position + glm::vec3(l.x * cs + l.z * sn, l.y, -l.x * sn + l.z * cs); };
    csg::Solid out;
    // A face from corners in the brush's own space; `outward` (own space too) says which way it must face.
    auto face = [&](std::vector<glm::vec3> pts, const glm::vec3& outward) {
        glm::vec3 n(0.0f);
        for (size_t i = 0; i < pts.size(); ++i) n += glm::cross(pts[i], pts[(i + 1) % pts.size()]);
        if (glm::dot(n, outward) < 0.0f) std::reverse(pts.begin(), pts.end());
        for (glm::vec3& q : pts) q = world(q);
        csg::Polygon poly = csg::polygon(std::move(pts), tag);
        if (!poly.points.empty()) out.push_back(std::move(poly));
    };
    // An upright box from y0 to y1 and z0 to z1 across the whole width; `faces` picks its sides (bits: -x +x -y +y -z +z).
    auto slab = [&](float y0, float y1, float z0, float z1, int faces) {
        const float x0 = -h.x, x1 = h.x;
        if (faces & 1) face({ { x0, y0, z0 }, { x0, y0, z1 }, { x0, y1, z1 }, { x0, y1, z0 } }, { -1, 0, 0 });
        if (faces & 2) face({ { x1, y0, z0 }, { x1, y1, z0 }, { x1, y1, z1 }, { x1, y0, z1 } }, { 1, 0, 0 });
        if (faces & 4) face({ { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { x0, y0, z1 } }, { 0, -1, 0 });
        if (faces & 8) face({ { x0, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 } }, { 0, 1, 0 });
        if (faces & 16) face({ { x0, y0, z0 }, { x0, y1, z0 }, { x1, y1, z0 }, { x1, y0, z0 } }, { 0, 0, -1 });
        if (faces & 32) face({ { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } }, { 0, 0, 1 });
    };
    switch (b.shape) {
    case LevelShape::Wedge: // full height at +z, down to nothing at -z
        face({ { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { h.x, -h.y, h.z }, { -h.x, -h.y, h.z } }, { 0, -1, 0 });
        face({ { -h.x, -h.y, h.z }, { h.x, -h.y, h.z }, { h.x, h.y, h.z }, { -h.x, h.y, h.z } }, { 0, 0, 1 });
        face({ { -h.x, -h.y, -h.z }, { -h.x, h.y, h.z }, { h.x, h.y, h.z }, { h.x, -h.y, -h.z } }, { 0, h.z, -h.y });
        face({ { -h.x, -h.y, -h.z }, { -h.x, -h.y, h.z }, { -h.x, h.y, h.z } }, { -1, 0, 0 });
        face({ { h.x, -h.y, -h.z }, { h.x, h.y, h.z }, { h.x, -h.y, h.z } }, { 1, 0, 0 });
        break;
    case LevelShape::Cylinder: { // 16 sides round the up axis
        constexpr int kSides = 16;
        std::vector<glm::vec3> top, bottom;
        for (int i = 0; i < kSides; ++i) {
            const float a = float(i) / float(kSides) * 6.2831853f;
            top.push_back({ std::cos(a) * h.x, h.y, std::sin(a) * h.z });
            bottom.push_back({ std::cos(a) * h.x, -h.y, std::sin(a) * h.z });
        }
        for (int i = 0; i < kSides; ++i) {
            const int j = (i + 1) % kSides;
            const glm::vec3 mid = (bottom[size_t(i)] + bottom[size_t(j)]) * 0.5f;
            face({ bottom[size_t(i)], bottom[size_t(j)], top[size_t(j)], top[size_t(i)] }, { mid.x, 0, mid.z });
        }
        face(top, { 0, 1, 0 });
        face(bottom, { 0, -1, 0 });
        break;
    }
    case LevelShape::Stairs: { // eight steps rising toward +z, as brushContains has them; each step a column to the floor
        constexpr int kSteps = 8;
        const float dz = b.size.z / float(kSteps);
        face({ { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { h.x, -h.y, h.z }, { -h.x, -h.y, h.z } }, { 0, -1, 0 });
        for (int k = 0; k < kSteps; ++k) {
            const float z0 = -h.z + dz * float(k), z1 = z0 + dz;
            const float top = -h.y + b.size.y * float(k + 1) / float(kSteps), below = k == 0 ? -h.y : -h.y + b.size.y * float(k) / float(kSteps);
            slab(-h.y, top, z0, z1, 1 | 2 | 8);                                                         // sides and tread
            face({ { -h.x, below, z0 }, { -h.x, top, z0 }, { h.x, top, z0 }, { h.x, below, z0 } }, { 0, 0, -1 }); // riser
        }
        face({ { -h.x, -h.y, h.z }, { h.x, -h.y, h.z }, { h.x, h.y, h.z }, { -h.x, h.y, h.z } }, { 0, 0, 1 });
        break;
    }
    default: slab(-h.y, h.y, -h.z, h.z, 63); break;
    }
    return out;
}

namespace {

// A blockout colour for a material name: the usual ones look like what they are, the rest a light grey.
glm::vec3 blockoutColour(const std::string& material) {
    std::string m = material;
    for (char& c : m) c = char(std::tolower(static_cast<unsigned char>(c)));
    struct Known { const char* word; glm::vec3 colour; };
    static const Known kKnown[] = { { "brick", { 0.62f, 0.30f, 0.24f } }, { "steel", { 0.55f, 0.58f, 0.62f } }, { "metal", { 0.55f, 0.58f, 0.62f } }, { "wood", { 0.55f, 0.40f, 0.25f } },
                                    { "stone", { 0.50f, 0.50f, 0.47f } }, { "concrete", { 0.62f, 0.62f, 0.60f } }, { "grass", { 0.30f, 0.52f, 0.25f } }, { "glass", { 0.60f, 0.78f, 0.85f } } };
    for (const Known& k : kKnown)
        if (m.find(k.word) != std::string::npos) return k.colour;
    return glm::vec3(0.72f);
}

struct Island {
    csg::Solid solid;
    glm::vec3 lo{ 1e30f }, hi{ -1e30f };
};

void boundsOf(const csg::Solid& s, glm::vec3& lo, glm::vec3& hi) {
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    for (const csg::Polygon& p : s)
        for (const glm::vec3& q : p.points) {
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
}

bool overlaps(const glm::vec3& alo, const glm::vec3& ahi, const glm::vec3& blo, const glm::vec3& bhi) {
    constexpr float e = 1e-3f; // touching counts: two walls that meet lose the faces between them
    return alo.x <= bhi.x + e && blo.x <= ahi.x + e && alo.y <= bhi.y + e && blo.y <= ahi.y + e && alo.z <= bhi.z + e && blo.z <= ahi.z + e;
}

} // namespace

std::vector<LevelBox> levelCollisionBoxes(const Level& level) {
    // Each piece is a box in its brush's own frame (turned by the brush's yaw about its centre).
    struct Piece { glm::vec3 lo, hi; int brush; bool hull = false; };
    std::vector<Piece> pieces;
    auto turn = [](float yaw, const glm::vec3& v) { // brush frame -> world, as brushContains undoes it
        const float rad = yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
        return glm::vec3(v.x * cs + v.z * sn, v.y, -v.x * sn + v.z * cs);
    };
    for (size_t i = 0; i < level.brushes.size(); ++i) {
        const LevelBrush& b = level.brushes[i];
        if (b.size.x <= 0.001f || b.size.y <= 0.001f || b.size.z <= 0.001f) continue;
        if (!b.subtract) {
            const glm::vec3 h = b.size * 0.5f;
            if (b.shape == LevelShape::Stairs) {
                // A column per step, as brushContains has them (eight rising toward +z): exact, and cut like boxes.
                constexpr int kSteps = 8;
                for (int k = 0; k < kSteps; ++k)
                    pieces.push_back({ glm::vec3(-h.x, -h.y, -h.z + b.size.z * float(k) / float(kSteps)),
                                       glm::vec3(h.x, -h.y + b.size.y * float(k + 1) / float(kSteps), -h.z + b.size.z * float(k + 1) / float(kSteps)),
                                       int(i) });
            } else {
                pieces.push_back({ -h, h, int(i), b.shape == LevelShape::Wedge || b.shape == LevelShape::Cylinder });
            }
            continue;
        }
        std::vector<Piece> next;
        for (Piece p : pieces) {
            const LevelBrush& owner = level.brushes[size_t(p.brush)];
            if (p.hull) { // a wedge or a cylinder stays whole (its hull is exact; a box cut out of it is not)
                next.push_back(p);
                continue;
            }
            // The cut in the owner's frame: only when it sits square to it (the same turn or a quarter turn apart).
            const float rel = std::fmod(std::fmod(b.yaw - owner.yaw, 360.0f) + 360.0f, 360.0f);
            const float quarter = std::round(rel / 90.0f);
            if (std::abs(rel - quarter * 90.0f) > 1e-3f) {
                next.push_back(p);
                continue;
            }
            const bool swapped = int(quarter) % 2 == 1;
            const glm::vec3 half = (swapped ? glm::vec3(b.size.z, b.size.y, b.size.x) : b.size) * 0.5f;
            const glm::vec3 centre = turn(-owner.yaw, b.position - owner.position);
            const glm::vec3 clo = centre - half, chi = centre + half;
            const bool meets = p.lo.x < chi.x && clo.x < p.hi.x && p.lo.y < chi.y && clo.y < p.hi.y && p.lo.z < chi.z && clo.z < p.hi.z;
            if (!meets) {
                next.push_back(p);
                continue;
            }
            // Up to six boxes around the hole: the slabs beside it on x, then on y, then on z.
            for (int axis = 0; axis < 3; ++axis) {
                if (p.lo[axis] < clo[axis]) {
                    Piece s = p;
                    s.hi[axis] = clo[axis];
                    next.push_back(s);
                    p.lo[axis] = clo[axis];
                }
                if (p.hi[axis] > chi[axis]) {
                    Piece s = p;
                    s.lo[axis] = chi[axis];
                    next.push_back(s);
                    p.hi[axis] = chi[axis];
                }
            }
        }
        pieces = std::move(next);
    }
    std::vector<LevelBox> out;
    for (const Piece& p : pieces)
        if (glm::all(glm::greaterThan(p.hi - p.lo, glm::vec3(1e-4f)))) {
            const LevelBrush& owner = level.brushes[size_t(p.brush)];
            out.push_back({ owner.position + turn(owner.yaw, (p.lo + p.hi) * 0.5f), p.hi - p.lo, owner.yaw, p.brush, {} });
            if (!p.hull) continue;
            const glm::vec3 h = (p.hi - p.lo) * 0.5f;
            std::vector<glm::vec3>& pts = out.back().points;
            if (owner.shape == LevelShape::Wedge) { // full height at +z, down to nothing at -z (brushSolid's faces)
                pts = { { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { -h.x, -h.y, h.z }, { h.x, -h.y, h.z }, { -h.x, h.y, h.z }, { h.x, h.y, h.z } };
            } else { // 16 sides round the up axis, as brushSolid draws it
                constexpr int kSides = 16;
                for (int k = 0; k < kSides; ++k) {
                    const float a = float(k) / float(kSides) * 6.2831853f;
                    pts.push_back({ std::cos(a) * h.x, h.y, std::sin(a) * h.z });
                    pts.push_back({ std::cos(a) * h.x, -h.y, std::sin(a) * h.z });
                }
            }
        }
    return out;
}

ModelData bakeLevel(const Level& level, std::string* report) {
    // Brushes far apart never meet, so the level is kept as islands of joined brushes: a new brush only joins (or cuts)
    // the islands its box touches. A big level then costs about the sum of its rooms, not its whole size squared.
    std::vector<std::string> materials;
    auto tagOf = [&](const std::string& m) {
        for (size_t i = 0; i < materials.size(); ++i)
            if (materials[i] == m) return int(i);
        materials.push_back(m);
        return int(materials.size()) - 1;
    };
    std::vector<Island> islands;
    int adds = 0, cuts = 0;
    for (const LevelBrush& b : level.brushes) {
        if (b.size.x <= 0.001f || b.size.y <= 0.001f || b.size.z <= 0.001f) continue;
        Island brush;
        brush.solid = brushSolid(b, tagOf(b.material));
        boundsOf(brush.solid, brush.lo, brush.hi);
        if (!b.subtract) {
            ++adds;
            std::vector<Island> keep;
            for (Island& is : islands) {
                if (overlaps(is.lo, is.hi, brush.lo, brush.hi)) {
                    brush.solid = csg::unite(is.solid, brush.solid);
                    brush.lo = glm::min(brush.lo, is.lo);
                    brush.hi = glm::max(brush.hi, is.hi);
                } else {
                    keep.push_back(std::move(is));
                }
            }
            keep.push_back(std::move(brush));
            islands = std::move(keep);
        } else {
            ++cuts;
            for (Island& is : islands)
                if (overlaps(is.lo, is.hi, brush.lo, brush.hi)) is.solid = csg::subtract(is.solid, brush.solid);
        }
    }
    ModelData model;
    model.sourcePath = "baked level";
    model.boundsMin = glm::vec3(1e30f);
    model.boundsMax = glm::vec3(-1e30f);
    for (size_t m = 0; m < materials.size(); ++m) {
        ModelMaterial mat;
        mat.name = materials[m].empty() ? "blockout" : materials[m];
        mat.baseColor = blockoutColour(materials[m]);
        mat.roughness = 0.9f;
        mat.opaque = true;
        model.materials.push_back(mat);
        ModelMesh mesh;
        mesh.name = mat.name;
        mesh.material = uint32_t(m);
        model.meshes.push_back(std::move(mesh));
    }
    // Shared corners: a vertex per place, normal and texture spot in each mesh (a flat face's corners are shared by its
    // triangles; faces meeting at an angle keep their own normals).
    struct VertexKey {
        glm::ivec3 p, n;
        bool operator==(const VertexKey&) const = default;
    };
    struct VertexHash {
        size_t operator()(const VertexKey& k) const {
            // Learned from: Fowler, Noll, Vo, the FNV-1a hash (http://www.isthe.com/chongo/tech/comp/fnv/, public domain).
            uint64_t h = 1469598103934665603ull; // in 64 bits: size_t is 32 on the web, so it is folded at the end
            for (int v : { k.p.x, k.p.y, k.p.z, k.n.x, k.n.y, k.n.z }) h = (h ^ uint32_t(v)) * 1099511628211ull;
            return size_t(h ^ (h >> 32));
        }
    };
    std::vector<std::unordered_map<VertexKey, uint32_t, VertexHash>> shared(model.meshes.size());
    size_t triangles = 0;
    for (Island& is : islands) {
        csg::weld(is.solid);
        for (const csg::Polygon& p : is.solid) {
            if (p.points.size() < 3 || p.tag < 0 || size_t(p.tag) >= model.meshes.size()) continue;
            ModelMesh& mesh = model.meshes[size_t(p.tag)];
            const glm::vec3 a = glm::abs(p.normal);
            const int axis = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2; // the face is mapped as seen along this axis
            auto vertex = [&](const glm::vec3& q) {
                const VertexKey k{ glm::ivec3(glm::round(q * 10000.0f)), glm::ivec3(glm::round(p.normal * 1000.0f)) };
                auto [it, added] = shared[size_t(p.tag)].try_emplace(k, uint32_t(mesh.vertices.size()));
                if (added) {
                    ModelVertex v;
                    v.position = q;
                    v.normal = p.normal;
                    v.uv = axis == 0 ? glm::vec2(q.z, q.y) : axis == 1 ? glm::vec2(q.x, q.z) : glm::vec2(q.x, q.y);
                    mesh.vertices.push_back(v);
                    model.boundsMin = glm::min(model.boundsMin, q);
                    model.boundsMax = glm::max(model.boundsMax, q);
                }
                return it->second;
            };
            // A face that took corners on its edges (weld) has corners in a line: a fan from one corner would make
            // flat triangles and leave the long edge in place, so it fans from its middle instead.
            const size_t n = p.points.size();
            bool straight = false;
            for (size_t i = 0; i < n && !straight; ++i) {
                const glm::vec3 e0 = p.points[i] - p.points[(i + n - 1) % n], e1 = p.points[(i + 1) % n] - p.points[i];
                straight = glm::length(glm::cross(e0, e1)) <= 1e-6f * glm::length(e0) * glm::length(e1) + 1e-12f;
            }
            if (!straight) {
                const uint32_t first = vertex(p.points[0]);
                for (size_t i = 1; i + 1 < n; ++i) {
                    mesh.indices.insert(mesh.indices.end(), { first, vertex(p.points[i]), vertex(p.points[i + 1]) });
                    ++triangles;
                }
            } else {
                glm::vec3 mid(0.0f);
                for (const glm::vec3& q : p.points) mid += q;
                const uint32_t centre = vertex(mid / float(n));
                for (size_t i = 0; i < n; ++i) {
                    mesh.indices.insert(mesh.indices.end(), { centre, vertex(p.points[i]), vertex(p.points[(i + 1) % n]) });
                    ++triangles;
                }
            }
        }
    }
    std::erase_if(model.meshes, [](const ModelMesh& m) { return m.indices.empty(); });
    if (model.meshes.empty()) model.boundsMin = model.boundsMax = glm::vec3(0.0f);
    if (report) *report = "Baked " + std::to_string(adds) + " brushes and " + std::to_string(cuts) + " cuts into " + std::to_string(triangles) + " triangles";
    return model;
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
            if (o.shape == b.shape && o.subtract == b.subtract && glm::distance(o.position, b.position) < 0.001f && glm::distance(o.size, b.size) < 0.001f && std::abs(o.yaw - b.yaw) < 0.01f)
                add(K::Warning, nameOf(i) + " sits exactly on " + nameOf(k) + ": a duplicate.", int(i));
        }
        if (b.subtract) { // a cut must reach a brush placed before it, or it does nothing
            glm::vec3 lo, hi;
            boundsOf(brushSolid(b), lo, hi);
            bool reaches = false;
            for (size_t k = 0; k < i && !reaches; ++k) {
                if (level.brushes[k].subtract) continue;
                glm::vec3 olo, ohi;
                boundsOf(brushSolid(level.brushes[k]), olo, ohi);
                reaches = overlaps(lo, hi, olo, ohi);
            }
            if (!reaches) add(K::Warning, nameOf(i) + " is a cut that touches no brush before it: it cuts nothing (cuts only carve brushes above them in the list).", int(i));
        }
        if (level.grid > 0.0f) {
            const glm::vec3 lo = b.position - b.size * 0.5f, s = snapToGrid(lo, level.grid);
            if (b.yaw == 0.0f && glm::distance(lo, s) > 0.001f) add(K::Info, nameOf(i) + " is off the " + khy::floatText(double(level.grid)).substr(0, 4) + " m grid (gaps and overlaps can follow).", int(i));
        }
    }
    int start = -1;
    for (size_t i = 0; i < level.entities.size(); ++i)
        if (level.entities[i].classname == "info_player_start" || level.entities[i].classname == "player_start") {
            start = int(i);
            break;
        }
    if (start < 0) add(K::Error, "No player start: add an entity called info_player_start.");
    if (start >= 0 && levelSolidAt(level, level.entities[size_t(start)].position + glm::vec3(0, 0.1f, 0)))
        for (size_t i = 0; i < level.brushes.size(); ++i)
            if (!level.brushes[i].subtract && brushContains(level.brushes[i], level.entities[size_t(start)].position + glm::vec3(0, 0.1f, 0)))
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
            add(K::Info, "The level is too big to check for leaks on a " + khy::floatText(double(cell)).substr(0, 4) + " m grid.");
        } else {
            auto centre = [&](const glm::ivec3& c) { return lo + (glm::vec3(c) + 0.5f) * cell; };
            auto solid = [&](const glm::ivec3& c) { return levelSolidAt(level, centre(c)); };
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
            if (props.count("angle")) e.yaw = khy::toFloat(props["angle"].c_str());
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

} // namespace khy
