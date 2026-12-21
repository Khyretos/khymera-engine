#include "khy/HouseKit.h"
#include "khy/HouseStatic.h"
#include "khy/Isolation.h"
#include "khy/StreetPlan.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <set>
#include <system_error>

// house.plan (G433): khy/HouseKit.h to Lua.

namespace khy::housekit {

namespace {

void pushFlat(lua_State* L, glm::vec2 p, float y = 0.0f) { ScriptVM::pushVec3(L, glm::vec3(p.x, y, p.y)); }

void pushRect(lua_State* L, const Rect& r) {
    lua_createtable(L, 0, 2);
    pushFlat(L, r.min);
    lua_setfield(L, -2, "min");
    pushFlat(L, r.max);
    lua_setfield(L, -2, "max");
}

void setString(lua_State* L, const char* key, const std::string& v) {
    lua_pushstring(L, v.c_str());
    lua_setfield(L, -2, key);
}
void setNumber(lua_State* L, const char* key, double v) {
    lua_pushnumber(L, static_cast<lua_Number>(v));
    lua_setfield(L, -2, key);
}
void setInt(lua_State* L, const char* key, lua_Integer v) {
    lua_pushinteger(L, v);
    lua_setfield(L, -2, key);
}

const char* openingName(Opening::Kind k) {
    switch (k) {
    case Opening::Kind::Door: return "door";
    case Opening::Kind::OuterDoor: return "outer_door";
    case Opening::Kind::Window: return "window";
    case Opening::Kind::Gate: return "gate";
    }
    return "door";
}

const char* wallName(Wall::Kind k) {
    switch (k) {
    case Wall::Kind::Outer: return "outer";
    case Wall::Kind::Party: return "party";
    case Wall::Kind::Inner: return "inner";
    case Wall::Kind::Rail: return "rail";
    case Wall::Kind::Fence: return "fence";
    case Wall::Kind::Shed: return "shed";
    case Wall::Kind::Garage: return "garage";
    }
    return "inner";
}

} // namespace

std::vector<glm::vec2> simplifyPath(const std::vector<glm::vec2>& path) {
    if (path.size() < 3) return path;
    std::vector<glm::vec2> out{ path.front() };
    for (size_t i = 1; i + 1 < path.size(); ++i) {
        const glm::vec2 a = glm::normalize(path[i] - out.back() + glm::vec2(1e-6f));
        const glm::vec2 b = glm::normalize(path[i + 1] - path[i] + glm::vec2(1e-6f));
        if (glm::dot(a, b) < 0.999f) out.push_back(path[i]);
    }
    out.push_back(path.back());
    return out;
}

namespace {

// One walk: from `from` to each stop in turn (nearest first within each list, the lists in order), each leg the shortest
// walk on the check's grid. `back`: the walk ends where it began.
Route walkStops(const Check& c, glm::vec2 from, const std::vector<std::vector<const walkreach::Target*>>& lists, bool back) {
    Route r;
    r.name = c.name;
    r.unit = c.unit;
    r.storey = c.storey;
    glm::vec2 at = from;
    r.path.push_back(at);
    auto leg = [&](const walkreach::Target& t, const std::string& name) {
        walkreach::Plan p = c.plan;
        p.entrances = { at };
        p.explain = false;
        const walkreach::Result res = walkreach::check(p, { t });
        r.stops.push_back(name);
        if (res.targets.empty() || !res.targets[0].reached) return;
        const std::vector<glm::vec2> s = simplifyPath(res.targets[0].path);
        for (size_t i = 1; i < s.size(); ++i) r.path.push_back(s[i]);
        at = res.targets[0].standAt;
    };
    for (std::vector<const walkreach::Target*> stops : lists)
        while (!stops.empty()) {
            size_t best = 0;
            float bestD = 1e30f;
            for (size_t i = 0; i < stops.size(); ++i) {
                const float d = glm::length(0.5f * (stops[i]->area.min + stops[i]->area.max) - at);
                if (d < bestD) {
                    bestD = d;
                    best = i;
                }
            }
            leg(*stops[best], stops[best]->group.empty() ? stops[best]->id : stops[best]->group);
            stops.erase(stops.begin() + static_cast<std::ptrdiff_t>(best));
        }
    if (back) {
        walkreach::Target home = walkreach::roomTarget("start", Rect{ from - glm::vec2(0.15f), from + glm::vec2(0.15f) });
        leg(home, "start");
    }
    return r;
}

bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

} // namespace

std::vector<Route> routes(const House& h) {
    std::vector<Route> out;
    for (const Check& c : h.checks) {
        if (c.plan.entrances.empty()) continue;
        auto reached = [&](size_t i) { return i < c.result.targets.size() && c.result.targets[i].reached; };
        if (c.storey == 0) {
            // The ground: one walk per home, in from the street at its own front door: its rooms, then outside (the
            // garden, terrace, pool, shed, the brandgang), then back in to the foot of its stairs.
            for (size_t u = 0; u < h.unitRects.size() && u < c.plan.entrances.size(); ++u) {
                const std::string tag = "u" + std::to_string(u + 1) + ".";
                std::vector<const walkreach::Target*> rooms, outside, stair;
                std::set<std::string> seen;
                for (size_t i = 0; i < c.targets.size(); ++i) {
                    const walkreach::Target& t = c.targets[i];
                    if (!reached(i)) continue;
                    const bool mine = startsWith(t.id, tag) || (t.kind == "brandgang");
                    if (!mine) continue;
                    if (!t.group.empty()) {
                        if (seen.insert(t.group).second) rooms.push_back(&t);
                    } else if (t.kind == "stair") {
                        stair.push_back(&t);
                    } else if (t.kind == "garden" || t.kind == "terrace" || t.kind == "pool" || t.kind == "shed" || t.kind == "brandgang") {
                        outside.push_back(&t);
                    }
                }
                Route r = walkStops(c, c.plan.entrances[u], { rooms, outside, stair }, false);
                r.name = "u" + std::to_string(u + 1) + " storey 0";
                r.unit = static_cast<int>(u);
                out.push_back(std::move(r));
            }
            continue;
        }
        // An upper storey: from the stairs' top to every room and back; and, where stairs go on up from it (to an attic),
        // the walk from the top to their foot. An attic is one room entered in it: its walk goes to the middle of each
        // part a person stands upright in and to its bed (each the nearest square of a target would be at the stairs).
        const bool attic = c.storey >= h.storeys;
        std::vector<walkreach::Target> middles;
        middles.reserve(c.targets.size());
        std::vector<const walkreach::Target*> rooms, up;
        std::set<std::string> seen;
        for (size_t i = 0; i < c.targets.size(); ++i) {
            if (!reached(i)) continue;
            const walkreach::Target& t = c.targets[i];
            if (attic && t.kind != "stair") {
                const glm::vec2 m = t.group.empty() ? c.result.targets[i].standAt : 0.5f * (t.area.min + t.area.max);
                middles.push_back(walkreach::roomTarget(t.group.empty() ? t.id : t.group, Rect{ m - glm::vec2(0.15f), m + glm::vec2(0.15f) }));
                rooms.push_back(&middles.back());
                continue;
            }
            if (!t.group.empty() && seen.insert(t.group).second) rooms.push_back(&t);
            if (t.kind == "stair") up.push_back(&t);
        }
        out.push_back(walkStops(c, c.plan.entrances.front(), { rooms }, true));
        if (!up.empty()) {
            Route r = walkStops(c, c.plan.entrances.front(), { up }, false);
            r.name += " to stairs";
            r.toStairs = true;
            out.push_back(std::move(r));
        }
    }
    return out;
}

// house.layout's and house.generate's result (G485): the lots with their verdicts, the counts, and the file as a Lua table.
void pushTown(lua_State* L, const streetplan::Town& town, const streetplan::Summary& sum, const std::string& text) {
    lua_newtable(L);
    lua_newtable(L);
    for (size_t i = 0; i < town.lots.size(); ++i) {
        const streetplan::Placement& p = town.lots[i];
        const House h = streetplan::houseFor(town, i);
        lua_newtable(L);
        setString(L, "building", typeName(p.building.type));
        setInt(L, "units", static_cast<lua_Integer>(h.unitRects.size()));
        setInt(L, "seed", static_cast<lua_Integer>(h.params.seed));
        setString(L, "street", p.streetId);
        setNumber(L, "yaw", std::round(double(p.yaw) * 180.0 / 3.14159265358979 * 1000.0) / 1000.0); // degrees, as the file gave them
        pushFlat(L, p.origin);
        lua_setfield(L, -2, "pos");
        pushRect(L, p.plot);
        lua_setfield(L, -2, "plot");
        pushRect(L, p.ground);
        lua_setfield(L, -2, "ground");
        lua_pushboolean(L, h.report.ok() ? 1 : 0);
        lua_setfield(L, -2, "livable");
        setInt(L, "pieces", static_cast<lua_Integer>(h.pieces.size()));
        lua_newtable(L); // what failed
        if (!h.report.ok())
            for (size_t k = 0; k < h.report.lines.size(); ++k) {
                lua_pushstring(L, h.report.lines[k].c_str());
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
        lua_setfield(L, -2, "problems");
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    lua_setfield(L, -2, "lots");
    setInt(L, "houses", sum.houses);
    setInt(L, "homes", sum.homes);
    setInt(L, "livable", sum.livable);
    setInt(L, "overlaps", sum.overlaps);
    setInt(L, "pieces", sum.pieces);
    // the file itself as a Lua table: the streets, the lots as written (keys this does not read, such as a lot's
    // "first"), and the game's own keys (a park, a lake, speed bumps), so a game reads its town from this one call
    ScriptVM::pushJson(L, nlohmann::json::parse(text, nullptr, false));
    lua_setfield(L, -2, "data");
}

void bindLua(ScriptVM& vm, std::function<std::string()> writeFolder, std::function<std::string()> readFolder) {
    vm.registerFunction("house", "plan", [writeFolder, readFolder](lua_State* L) {
        const char* what = "house.plan";
        luaL_checktype(L, 1, LUA_TTABLE);
        Params p;
        // file: the editor's saved parameters (houses/<name>.house.json in the project's folder, else the game's).
        const std::string file = ScriptVM::fieldString(L, 1, "file", "");
        if (!file.empty()) {
            std::string path, why;
            for (const auto* folder : { &writeFolder, &readFolder }) {
                if (!*folder) continue;
                const std::string f = paramsPath((*folder)(), file);
                std::error_code ec;
                if (std::filesystem::exists(f, ec)) {
                    path = f;
                    break;
                }
            }
            if (path.empty() && !writeFolder && !readFolder) path = paramsPath("", file);
            if (path.empty()) luaError(L, "%s: no house file \"%s\" (houses/%s.house.json in the game's folder; the editor's House kit panel saves one)", what, file.c_str(), file.c_str());
            if (!loadParams(path, &p, &why)) luaError(L, "%s: %s", what, why.c_str());
        }
        const std::string type = ScriptVM::fieldString(L, 1, "type", typeName(p.type));
        if (!typeFromName(type, &p.type)) luaError(L, "%s: type is \"row\", \"semi\" or \"villa\" (not \"%s\")", what, type.c_str());
        p.units = static_cast<int>(ScriptVM::fieldNumber(L, 1, "units", static_cast<float>(p.units)));
        p.seed = static_cast<uint32_t>(std::max(0.0f, ScriptVM::fieldNumber(L, 1, "seed", static_cast<float>(p.seed))));
        p.width = ScriptVM::fieldNumber(L, 1, "width", p.width);
        p.depth = ScriptVM::fieldNumber(L, 1, "depth", p.depth);
        p.storeyHeight = ScriptVM::fieldNumber(L, 1, "storeyHeight", p.storeyHeight);
        p.roofPitch = ScriptVM::fieldNumber(L, 1, "roofPitch", p.roofPitch);
        p.frontGarden = ScriptVM::fieldNumber(L, 1, "frontGarden", p.frontGarden);
        p.backGarden = ScriptVM::fieldNumber(L, 1, "backGarden", p.backGarden);
        p.brandgang = ScriptVM::fieldNumber(L, 1, "brandgang", p.brandgang);
        p.walkerRadius = ScriptVM::fieldNumber(L, 1, "walkerRadius", p.walkerRadius);
        p.headroom = ScriptVM::fieldNumber(L, 1, "headroom", p.headroom);
        const std::string roof = ScriptVM::fieldString(L, 1, "roof", roofName(p.roof));
        if (!roofFromName(roof, &p.roof)) luaError(L, "%s: roof is \"loft\", \"attic\" or \"flat\" (not \"%s\")", what, roof.c_str());
        const std::string garage = ScriptVM::fieldString(L, 1, "garage", garageName(p.garage));
        if (!garageFromName(garage, &p.garage)) luaError(L, "%s: garage is \"none\", \"parking\" or \"garage\" (not \"%s\")", what, garage.c_str());
        p.carLength = ScriptVM::fieldNumber(L, 1, "carLength", p.carLength);
        p.carWidth = ScriptVM::fieldNumber(L, 1, "carWidth", p.carWidth);
        const float nums[] = { p.width, p.depth, p.storeyHeight, p.roofPitch, p.frontGarden, p.backGarden, p.brandgang, p.walkerRadius, p.headroom,
                               p.carLength, p.carWidth };
        for (float n : nums)
            if (!std::isfinite(n) || n < 0.0f || n > 100.0f) luaError(L, "%s: sizes are numbers from 0 to 100", what);
        if (p.units < 1 || p.units > 12) luaError(L, "%s: units is 1 to 12", what);
        if (p.roofPitch > 60.0f) luaError(L, "%s: roofPitch is 0 (the type's) to 60 degrees", what);
        // edits = { {op = "move", storey = 0, a = "hall", b = "living", by = 0.3}, ... }: in place of the file's (G484).
        lua_getfield(L, 1, "edits");
        if (lua_istable(L, -1)) {
            p.edits.clear();
            const int list = lua_gettop(L);
            for (lua_Integer i = 1;; ++i) {
                lua_rawgeti(L, list, i);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                if (!lua_istable(L, -1)) luaError(L, "%s: edits[%d] is a table {op = ..., storey = ..., a = ..., b = ...}", what, static_cast<int>(i));
                const int at = lua_gettop(L);
                Edit e;
                const std::string op = ScriptVM::fieldString(L, at, "op", "");
                if (!editOpFromName(op, &e.op)) luaError(L, "%s: edits[%d].op is move, open, close, door, nodoor or kind (not \"%s\")", what, static_cast<int>(i), op.c_str());
                e.storey = static_cast<int>(ScriptVM::fieldNumber(L, at, "storey", 0.0f));
                e.a = ScriptVM::fieldString(L, at, "a", "");
                e.b = ScriptVM::fieldString(L, at, "b", "");
                e.kind = ScriptVM::fieldString(L, at, "kind", "");
                e.by = ScriptVM::fieldNumber(L, at, "by", 0.0f);
                if (e.storey < 0 || e.storey > 8 || !std::isfinite(e.by) || std::abs(e.by) > 20.0f)
                    luaError(L, "%s: edits[%d]: storey is 0 to 8, by is -20 to 20 (m)", what, static_cast<int>(i));
                p.edits.push_back(std::move(e));
                lua_pop(L, 1);
            }
        } else if (!lua_isnil(L, -1)) {
            luaError(L, "%s: edits is a list of tables", what);
        }
        lua_pop(L, 1);
        // bake = {file = "dormant/lot1", ratio = 0.3, pos = Vec, yaw = degrees}: the house as one static OBJ too (G430).
        bool bake = false;
        std::string bakeFile;
        housestatic::Options bakeOptions;
        glm::vec3 bakePos(0.0f);
        float bakeYaw = 0.0f;
        lua_getfield(L, 1, "bake");
        if (lua_istable(L, -1)) {
            bake = true;
            const int at = lua_gettop(L);
            bakeFile = ScriptVM::fieldString(L, at, "file", "");
            bakeOptions.ratio = ScriptVM::fieldNumber(L, at, "ratio", 1.0f);
            bakePos = ScriptVM::fieldVec3(L, at, "pos", glm::vec3(0.0f));
            bakeYaw = ScriptVM::fieldNumber(L, at, "yaw", 0.0f) * 3.14159265f / 180.0f;
            if (bakeFile.empty() || bakeFile.find("..") != std::string::npos) luaError(L, "%s: bake.file is a name like \"dormant/lot1\" (written as <name>.obj in the game's folder)", what);
            if (!(bakeOptions.ratio > 0.0f && bakeOptions.ratio <= 1.0f)) luaError(L, "%s: bake.ratio is above 0 and at most 1", what);
        }
        lua_pop(L, 1);
        const House h = generate(p);

        lua_newtable(L);
        setString(L, "type", typeName(h.params.type));
        setString(L, "roof", roofName(h.params.roof));
        lua_pushboolean(L, h.attic ? 1 : 0);
        lua_setfield(L, -2, "attic");
        setNumber(L, "width", double(h.width));
        setNumber(L, "depth", double(h.depth));
        setInt(L, "storeys", h.storeys);
        setNumber(L, "storeyHeight", double(h.params.storeyHeight));
        setNumber(L, "mass", double(h.mass));
        pushRect(L, h.footprint);
        lua_setfield(L, -2, "footprint");
        pushRect(L, h.plot);
        lua_setfield(L, -2, "plot");
        lua_createtable(L, static_cast<int>(h.frontDoors.size()), 0);
        for (size_t i = 0; i < h.frontDoors.size(); ++i) {
            pushFlat(L, h.frontDoors[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "frontDoors");

        lua_createtable(L, static_cast<int>(h.rooms.size()), 0);
        for (size_t i = 0; i < h.rooms.size(); ++i) {
            const Room& r = h.rooms[i];
            lua_newtable(L);
            setString(L, "id", r.id);
            setString(L, "kind", r.kind);
            setInt(L, "unit", r.unit + 1);
            setInt(L, "storey", r.storey);
            setNumber(L, "area", double(r.area()));
            lua_createtable(L, static_cast<int>(r.rects.size()), 0);
            for (size_t k = 0; k < r.rects.size(); ++k) {
                pushRect(L, r.rects[k]);
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
            lua_setfield(L, -2, "rects");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "rooms");

        lua_createtable(L, static_cast<int>(h.walls.size()), 0);
        for (size_t i = 0; i < h.walls.size(); ++i) {
            const Wall& w = h.walls[i];
            lua_newtable(L);
            setString(L, "id", w.id);
            setString(L, "kind", wallName(w.kind));
            pushFlat(L, w.a, w.y);
            lua_setfield(L, -2, "a");
            pushFlat(L, w.b, w.y);
            lua_setfield(L, -2, "b");
            setNumber(L, "height", double(w.height));
            setNumber(L, "thickness", double(w.thickness));
            setInt(L, "storey", w.storey);
            setInt(L, "unit", w.unit + 1);
            lua_createtable(L, static_cast<int>(w.openings.size()), 0);
            for (size_t k = 0; k < w.openings.size(); ++k) {
                const Opening& o = w.openings[k];
                lua_newtable(L);
                setString(L, "kind", openingName(o.kind));
                setNumber(L, "at", double(o.at));
                setNumber(L, "width", double(o.width));
                setNumber(L, "sill", double(o.sill));
                setNumber(L, "top", double(o.top));
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
            lua_setfield(L, -2, "openings");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "walls");

        lua_createtable(L, static_cast<int>(h.stairs.size()), 0);
        for (size_t i = 0; i < h.stairs.size(); ++i) {
            const Stair& s = h.stairs[i];
            lua_newtable(L);
            setInt(L, "unit", s.unit + 1);
            setInt(L, "fromStorey", s.fromStorey);
            setInt(L, "risers", s.risers);
            pushRect(L, s.rect);
            lua_setfield(L, -2, "rect");
            pushFlat(L, s.bottom, static_cast<float>(s.fromStorey) * h.params.storeyHeight);
            lua_setfield(L, -2, "bottom");
            pushFlat(L, s.top, static_cast<float>(s.fromStorey + 1) * h.params.storeyHeight);
            lua_setfield(L, -2, "top");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "stairs");

        lua_createtable(L, static_cast<int>(h.plotAreas.size()), 0);
        for (size_t i = 0; i < h.plotAreas.size(); ++i) {
            const PlotArea& a = h.plotAreas[i];
            lua_newtable(L);
            setString(L, "id", a.id);
            setString(L, "kind", a.kind);
            setInt(L, "unit", a.unit + 1);
            pushRect(L, a.rect);
            lua_setfield(L, -2, "rect");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "plotAreas");

        lua_createtable(L, static_cast<int>(h.editNotes.size()), 0);
        for (size_t i = 0; i < h.editNotes.size(); ++i) {
            lua_pushstring(L, h.editNotes[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "editNotes");
        setInt(L, "edits", static_cast<int>(h.params.edits.size()));
        setString(L, "garage", garageName(h.params.garage));
        lua_createtable(L, static_cast<int>(h.bays.size()), 0);
        for (size_t i = 0; i < h.bays.size(); ++i) {
            const Bay& b = h.bays[i];
            lua_newtable(L);
            setString(L, "id", b.id);
            setInt(L, "unit", b.unit + 1);
            lua_pushboolean(L, b.covered ? 1 : 0);
            lua_setfield(L, -2, "covered");
            pushRect(L, b.rect);
            lua_setfield(L, -2, "rect");
            pushRect(L, b.car);
            lua_setfield(L, -2, "car");
            setNumber(L, "doorWidth", double(b.doorWidth));
            setNumber(L, "beside", double(b.beside));
            lua_pushboolean(L, b.fits ? 1 : 0);
            lua_setfield(L, -2, "fits");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "bays");

        lua_createtable(L, static_cast<int>(h.fixtures.size()), 0);
        for (size_t i = 0; i < h.fixtures.size(); ++i) {
            const Fixture& f = h.fixtures[i];
            lua_newtable(L);
            setString(L, "id", f.id);
            setString(L, "kind", f.kind);
            setString(L, "room", f.room);
            setInt(L, "unit", f.unit + 1);
            setInt(L, "storey", f.storey);
            setNumber(L, "height", double(f.height));
            pushRect(L, f.box);
            lua_setfield(L, -2, "box");
            pushFlat(L, f.front);
            lua_setfield(L, -2, "front");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "fixtures");

        lua_createtable(L, static_cast<int>(h.pieces.size()), 0);
        for (size_t i = 0; i < h.pieces.size(); ++i) {
            const Piece& q = h.pieces[i];
            lua_createtable(L, 0, 10);
            setString(L, "id", q.id);
            setString(L, "material", q.material);
            setString(L, "role", q.role);
            setString(L, "owner", q.owner);
            setInt(L, "unit", q.unit + 1);
            setInt(L, "storey", q.storey);
            ScriptVM::pushVec3(L, q.pos);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, q.size);
            lua_setfield(L, -2, "size");
            lua_createtable(L, 0, 4); // as physics.box{quat = ...} reads it
            setNumber(L, "x", double(q.rot.x));
            setNumber(L, "y", double(q.rot.y));
            setNumber(L, "z", double(q.rot.z));
            setNumber(L, "w", double(q.rot.w));
            lua_setfield(L, -2, "quat");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "pieces");

        lua_newtable(L);
        for (const auto& [name, m] : h.materials) {
            lua_createtable(L, 0, 2);
            setNumber(L, "density", double(m.density));
            setString(L, "like", m.like);
            lua_setfield(L, -2, name.c_str());
        }
        lua_setfield(L, -2, "materials");

        lua_newtable(L);
        for (const auto& [pair, types] : h.joints) {
            lua_createtable(L, static_cast<int>(types.size()), 0);
            for (size_t k = 0; k < types.size(); ++k) {
                lua_pushstring(L, types[k].c_str());
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
            lua_setfield(L, -2, pair.c_str());
        }
        lua_setfield(L, -2, "joints");

        lua_newtable(L);
        lua_pushboolean(L, h.report.ok());
        lua_setfield(L, -2, "ok");
        setInt(L, "unreached", h.report.unreached);
        setInt(L, "targets", h.report.targets);
        lua_createtable(L, static_cast<int>(h.report.lines.size()), 0);
        for (size_t i = 0; i < h.report.lines.size(); ++i) {
            lua_pushstring(L, h.report.lines[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "lines");
        lua_setfield(L, -2, "report");

        const std::vector<Route> rs = routes(h);
        lua_createtable(L, static_cast<int>(rs.size()), 0);
        for (size_t i = 0; i < rs.size(); ++i) {
            const Route& r = rs[i];
            lua_newtable(L);
            setString(L, "name", r.name);
            lua_pushboolean(L, r.toStairs ? 1 : 0);
            lua_setfield(L, -2, "toStairs");
            setInt(L, "unit", r.unit + 1);
            setInt(L, "storey", r.storey);
            const float y = static_cast<float>(r.storey) * h.params.storeyHeight;
            lua_createtable(L, static_cast<int>(r.path.size()), 0);
            for (size_t k = 0; k < r.path.size(); ++k) {
                pushFlat(L, r.path[k], y);
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
            lua_setfield(L, -2, "path");
            lua_createtable(L, static_cast<int>(r.stops.size()), 0);
            for (size_t k = 0; k < r.stops.size(); ++k) {
                lua_pushstring(L, r.stops[k].c_str());
                lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1));
            }
            lua_setfield(L, -2, "stops");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        lua_setfield(L, -2, "routes");
        if (bake) {
            const HlodResult r = housestatic::bake(h, bakeOptions, bakePos, bakeYaw);
            std::string folder = writeFolder ? writeFolder() : std::string();
            const std::filesystem::path fileHere = (folder.empty() ? std::filesystem::path() : std::filesystem::path(folder)) / (bakeFile + ".obj");
            std::string why;
            if (!hlodWriteObj(r.model, fileHere, &why)) luaError(L, "%s: bake: %s", what, why.c_str());
            lua_newtable(L);
            setString(L, "file", bakeFile + ".obj");
            setInt(L, "triangles", static_cast<lua_Integer>(r.trianglesAfter));
            setInt(L, "trianglesBefore", static_cast<lua_Integer>(r.trianglesBefore));
            setInt(L, "parts", static_cast<lua_Integer>(r.partsAfter));
            lua_setfield(L, -2, "static");
        }
        return 1;
    });
    // house.layout{file = "town1"}: a town's layout file (levels/town1.layout.json) with each lot's livable verdict (G485).
    vm.registerFunction("house", "layout", [writeFolder, readFolder](lua_State* L) {
        const char* what = "house.layout";
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string file = ScriptVM::fieldString(L, 1, "file", "");
        if (file.empty()) luaError(L, "%s: file = \"town1\" (levels/town1.layout.json in the game's folder)", what);
        std::string path;
        for (const auto* folder : { &writeFolder, &readFolder }) {
            if (!*folder) continue;
            const std::filesystem::path f = file.find('.') != std::string::npos ? std::filesystem::path(file) : std::filesystem::path((*folder)()) / "levels" / (file + ".layout.json");
            std::error_code ec;
            if (std::filesystem::exists(f, ec)) { path = f.generic_string(); break; }
        }
        if (path.empty()) luaError(L, "%s: no layout file \"%s\" (levels/%s.layout.json in the game's folder)", what, file.c_str(), file.c_str());
        std::ifstream in(path);
        std::stringstream text;
        text << in.rdbuf();
        streetplan::Town town;
        std::string why;
        if (!streetplan::parseLayout(text.str(), &town, &why)) luaError(L, "%s: %s: %s", what, path.c_str(), why.c_str());
        const streetplan::Summary sum = streetplan::build(town);
        pushTown(L, town, sum, text.str());
        return 1;
    });
    // house.generate{count = 36, seed = 1, ...}: a town generated along a grid of streets (G485), with each lot's verdict; save = "name"
    // also writes it as levels/<name>.layout.json, which house.layout and the editor read like a drawn one.
    vm.registerFunction("house", "generate", [writeFolder](lua_State* L) {
        const char* what = "house.generate";
        streetplan::GenerateParams g;
        std::string save;
        if (!lua_isnoneornil(L, 1)) {
            luaL_checktype(L, 1, LUA_TTABLE);
            const float count = ScriptVM::fieldNumber(L, 1, "count", static_cast<float>(g.count));
            if (!(count >= 1.0f && count <= 2000.0f)) luaError(L, "%s: count is 1 to 2000 buildings", what);
            g.count = static_cast<int>(count);
            g.seed = static_cast<uint32_t>(std::max(1.0f, ScriptVM::fieldNumber(L, 1, "seed", static_cast<float>(g.seed))));
            g.rowUnits = static_cast<int>(ScriptVM::fieldNumber(L, 1, "rowUnits", static_cast<float>(g.rowUnits)));
            if (g.rowUnits < 1 || g.rowUnits > 12) luaError(L, "%s: rowUnits is 1 to 12", what);
            g.streetLength = ScriptVM::fieldNumber(L, 1, "streetLength", g.streetLength);
            if (!(g.streetLength >= 20.0f && g.streetLength <= 2000.0f)) luaError(L, "%s: streetLength is 20 to 2000 m", what);
            const std::string roof = ScriptVM::fieldString(L, 1, "roof", "loft");
            if (!roofFromName(roof, &g.roof)) luaError(L, "%s: roof is \"loft\", \"attic\" or \"flat\"", what);
            lua_getfield(L, 1, "mix");
            if (lua_istable(L, -1)) {
                const int mix = lua_gettop(L);
                g.rowWeight = ScriptVM::fieldNumber(L, mix, "row", 0.0f);
                g.semiWeight = ScriptVM::fieldNumber(L, mix, "semi", 0.0f);
                g.villaWeight = ScriptVM::fieldNumber(L, mix, "villa", 0.0f);
                if (g.rowWeight < 0.0f || g.semiWeight < 0.0f || g.villaWeight < 0.0f || g.rowWeight + g.semiWeight + g.villaWeight <= 0.0f)
                    luaError(L, "%s: mix = {row = 4, semi = 1, villa = 1} (weights, at least one above 0)", what);
            } else if (!lua_isnil(L, -1)) {
                luaError(L, "%s: mix = {row = 4, semi = 1, villa = 1}", what);
            }
            lua_pop(L, 1);
            save = ScriptVM::fieldString(L, 1, "save", "");
            if (!save.empty() && (save.find("..") != std::string::npos || save.find('/') != std::string::npos || save.find('\\') != std::string::npos))
                luaError(L, "%s: save is a plain name (levels/<name>.layout.json)", what);
        }
        const streetplan::Town town = streetplan::generate(g);
        const std::string text = streetplan::toLayoutJson(town);
        if (!save.empty()) {
            const std::string folder = writeFolder ? writeFolder() : std::string();
            if (folder.empty()) luaError(L, "%s: save: this game has no folder to write in", what);
            const std::filesystem::path file = std::filesystem::path(folder) / "levels" / (save + ".layout.json");
            std::error_code ec;
            isolation::makeFolders(file.parent_path(), ec);
            if (!isolation::checkWrite(file.string())) luaError(L, "%s: save: can't write %s", what, file.generic_string().c_str());
            isolation::ofstream out(file);
            out << text;
            if (!out) luaError(L, "%s: save: can't write %s", what, file.generic_string().c_str());
        }
        pushTown(L, town, streetplan::build(town), text);
        return 1;
    });
}

} // namespace khy::housekit
