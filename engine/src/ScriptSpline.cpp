// spline.*: curves for Lua (khy/Spline.h, G781, docs/PATHS.md). A script samples a curve of its own through points
// (the racing game's centripetal Catmull-Rom), or reads a path the editor's Paths panel drew in the open scene: a car
// that follows a road, a camera on a rail, lamps along a street.
#include "khy/Spline.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

// A list of Vecs (or {x, y, z}) at `index`: at least two.
std::vector<glm::vec3> splinePointsAt(lua_State* L, int index, const char* what) {
    if (!lua_istable(L, index)) luaError(L, "%s: points is a list of Vec", what);
    std::vector<glm::vec3> pts;
    const lua_Integer n = lua_Integer(lua_rawlen(L, index));
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, index, i);
        if (!lua_istable(L, -1)) luaError(L, "%s: point %d is not a Vec", what, int(i));
        pts.push_back(ScriptVM::toVec3(L, -1));
        lua_pop(L, 1);
    }
    if (pts.size() < 2) luaError(L, "%s: needs at least two points (%d given)", what, int(pts.size()));
    return pts;
}

void splinePushVecs(lua_State* L, const std::vector<glm::vec3>& pts) {
    lua_createtable(L, int(pts.size()), 0);
    for (size_t i = 0; i < pts.size(); ++i) {
        ScriptVM::pushVec3(L, pts[i]);
        lua_rawseti(L, -2, lua_Integer(i) + 1);
    }
}

// opts {closed=, spacing=} at `index` (nil: the defaults).
void splineOptionsAt(lua_State* L, int index, bool& closed, float& spacing, const char* what) {
    if (lua_isnoneornil(L, index)) return;
    if (!lua_istable(L, index)) luaError(L, "%s: opts is a table {closed=, spacing=}", what);
    closed = ScriptVM::fieldBool(L, index, "closed", closed);
    spacing = ScriptVM::fieldNumber(L, index, "spacing", spacing);
    if (!(spacing >= 0.01f && spacing <= 1000.0f)) luaError(L, "%s: spacing %g is outside 0.01..1000 m", what, double(spacing));
}

// The scene's paths now (the file read each call: the editor may have saved since).
std::vector<NamedSpline> splineScenePaths(lua_State* L, const std::function<std::filesystem::path()>& file, const char* what) {
    std::vector<NamedSpline> paths;
    if (!file) return paths;
    std::string why;
    if (!loadScenePaths(file(), paths, &why)) luaError(L, "%s: %s", what, why.c_str());
    return paths;
}

void splineSetNumber(lua_State* L, const char* key, double v) {
    lua_pushnumber(L, lua_Number(v));
    lua_setfield(L, -2, key);
}

} // namespace

void bindSplineLua(ScriptVM& vm, const std::function<std::filesystem::path()>& pathsFile) {
    // spline.sample(points [, {closed=, spacing=}]) -> {Vec...}: a smooth curve through the points, about spacing (1 m) apart.
    vm.registerFunction("spline", "sample", [](lua_State* L) {
        const char* what = "spline.sample";
        const std::vector<glm::vec3> pts = splinePointsAt(L, 1, what);
        bool closed = false;
        float spacing = 1.0f;
        splineOptionsAt(L, 2, closed, spacing, what);
        splinePushVecs(L, catmullRomThrough(pts, closed, spacing));
        return 1;
    });
    // spline.length(points [, {closed=}]) -> metres along that curve.
    vm.registerFunction("spline", "length", [](lua_State* L) {
        const char* what = "spline.length";
        const std::vector<glm::vec3> pts = splinePointsAt(L, 1, what);
        bool closed = false;
        float spacing = 0.25f;
        splineOptionsAt(L, 2, closed, spacing, what);
        const std::vector<glm::vec3> line = catmullRomThrough(pts, closed, spacing);
        double len = 0.0;
        for (size_t i = 1; i < line.size(); ++i) len += double(glm::length(line[i] - line[i - 1]));
        if (closed && line.size() > 1) len += double(glm::length(line.front() - line.back()));
        lua_pushnumber(L, lua_Number(len));
        return 1;
    });
    // spline.paths([tag]) -> {"Main street", ...}: the paths the editor drew in the open scene (with a tag: only those
    // tagged so, e.g. "ai_road").
    vm.registerFunction("spline", "paths", [pathsFile](lua_State* L) {
        const std::vector<NamedSpline> paths = splineScenePaths(L, pathsFile, "spline.paths");
        const std::string tag = luaL_optstring(L, 1, "");
        lua_createtable(L, int(paths.size()), 0);
        lua_Integer n = 0;
        for (const NamedSpline& p : paths) {
            if (!tag.empty() && !p.spline.hasTag(tag)) continue;
            lua_pushstring(L, p.name.c_str());
            lua_rawseti(L, -2, ++n);
        }
        return 1;
    });
    // spline.path(name [, spacing]) -> {name, closed, tags, kind, length, points, widths, line, along, distances} or nil: a path the
    // editor drew, its own points and the curve sampled about spacing (1 m) apart.
    vm.registerFunction("spline", "path", [pathsFile](lua_State* L) {
        const char* what = "spline.path";
        const std::string name = luaL_checkstring(L, 1);
        const float spacing = float(luaL_optnumber(L, 2, 1.0));
        if (!(spacing >= 0.01f && spacing <= 1000.0f)) luaError(L, "%s: spacing %g is outside 0.01..1000 m", what, double(spacing));
        const std::vector<NamedSpline> paths = splineScenePaths(L, pathsFile, what);
        const auto it = std::find_if(paths.begin(), paths.end(), [&](const NamedSpline& p) { return p.name == name; });
        if (it == paths.end()) {
            lua_pushnil(L);
            return 1;
        }
        const Spline& s = it->spline;
        const std::vector<SplineSample> samples = s.sample(spacing);
        lua_createtable(L, 0, 10);
        lua_pushstring(L, it->name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushboolean(L, s.closed);
        lua_setfield(L, -2, "closed");
        lua_createtable(L, int(s.tags.size()), 0);
        for (size_t i = 0; i < s.tags.size(); ++i) {
            lua_pushstring(L, s.tags[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "tags");
        lua_pushstring(L, s.look.preset.c_str());
        lua_setfield(L, -2, "kind");
        splineSetNumber(L, "length", samples.empty() ? 0.0 : double(samples.back().distance));
        std::vector<glm::vec3> pts, line, along;
        for (const SplinePoint& p : s.points) pts.push_back(p.at);
        splinePushVecs(L, pts);
        lua_setfield(L, -2, "points");
        lua_createtable(L, int(s.points.size()), 0);
        for (size_t i = 0; i < s.points.size(); ++i) {
            lua_pushnumber(L, lua_Number(s.points[i].width));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "widths");
        for (const SplineSample& one : samples) {
            line.push_back(one.at);
            along.push_back(one.along);
        }
        splinePushVecs(L, line);
        lua_setfield(L, -2, "line");
        splinePushVecs(L, along);
        lua_setfield(L, -2, "along");
        lua_createtable(L, int(samples.size()), 0);
        for (size_t i = 0; i < samples.size(); ++i) {
            lua_pushnumber(L, lua_Number(samples[i].distance));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "distances");
        return 1;
    });
}

} // namespace khy
