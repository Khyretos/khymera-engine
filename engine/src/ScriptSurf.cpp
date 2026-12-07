// surf.* for Lua (G369): see khy/ScriptSurf.h.
#include "khy/ScriptSurf.h"

#include "khy/ScriptVM.h"

#include <lua.h>
#include <lauxlib.h>

#include <algorithm>
#include <filesystem>

namespace khy {

std::vector<ScriptSurf*>& surfSpotsInUse() {
    static std::vector<ScriptSurf*> list;
    return list;
}

ScriptSurf::ScriptSurf() { surfSpotsInUse().push_back(this); }

ScriptSurf::~ScriptSurf() {
    auto& list = surfSpotsInUse();
    list.erase(std::remove(list.begin(), list.end(), this), list.end());
}

std::string ScriptSurf::spotPath(const std::string& folder, const std::string& name) {
    const std::filesystem::path p(name);
    if (p.extension() == ".json") return p.is_absolute() || folder.empty() ? name : (std::filesystem::path(folder) / p).string();
    return (std::filesystem::path(folder) / "surf" / (name + ".surf.json")).string();
}

void ScriptSurf::setSpot(const SurfSpot& spot, const std::string& file) {
    m_waves.setSpot(spot);
    m_loaded = true;
    m_file = file;
}

bool ScriptSurf::load(const std::string& name, std::string* why) {
    std::string first;
    for (const auto& folder : { writeFolder, readFolder }) {
        if (!folder) continue;
        const std::string path = spotPath(folder(), name);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            if (first.empty()) first = path;
            continue;
        }
        SurfSpot spot;
        if (!spot.loadJson(path, why)) return false;
        setSpot(spot, path);
        return true;
    }
    if (why) *why = "no surf spot " + (first.empty() ? name : first);
    return false;
}

namespace {

void pushFace(lua_State* L, const SurfFace& f) {
    lua_createtable(L, 0, 12);
    lua_pushnumber(L, f.height);
    lua_setfield(L, -2, "height");
    ScriptVM::pushVec3(L, f.normal);
    lua_setfield(L, -2, "normal");
    ScriptVM::pushVec3(L, f.flow);
    lua_setfield(L, -2, "flow");
    lua_pushinteger(L, lua_Integer(f.wave));
    lua_setfield(L, -2, "wave");
    lua_pushnumber(L, f.waveHeight);
    lua_setfield(L, -2, "waveHeight");
    lua_pushnumber(L, f.steepness);
    lua_setfield(L, -2, "steepness");
    lua_pushnumber(L, f.stage);
    lua_setfield(L, -2, "stage");
    lua_pushnumber(L, f.toPeel);
    lua_setfield(L, -2, "toPeel");
    lua_pushboolean(L, f.onFace);
    lua_setfield(L, -2, "onFace");
    lua_pushboolean(L, f.broken);
    lua_setfield(L, -2, "broken");
    lua_pushnumber(L, f.lip);
    lua_setfield(L, -2, "lip");
}

// (Vec [, t]) or (x, z [, t]): the point and the time (default: the shared clock).
glm::vec2 pointAndTime(lua_State* L, const ScriptSurf& s, double& t) {
    if (lua_isnumber(L, 1) && lua_isnumber(L, 2)) {
        t = luaL_optnumber(L, 3, s.now());
        return glm::vec2(float(lua_tonumber(L, 1)), float(lua_tonumber(L, 2)));
    }
    const glm::vec3 p = ScriptVM::toVec3(L, 1);
    t = luaL_optnumber(L, 2, s.now());
    return glm::vec2(p.x, p.z);
}

} // namespace

void ScriptSurf::bind(ScriptVM& vm) {
    // surf.load(name) -> true, or nil and why: <game>/surf/<name>.surf.json (the editor's View > Surf spot makes them)
    vm.registerFunction("surf", "load", [this](lua_State* L) {
        std::string why;
        if (!load(luaL_checkstring(L, 1), &why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // surf.time() -> the shared clock the waves follow (net.time)
    vm.registerFunction("surf", "time", [this](lua_State* L) {
        lua_pushnumber(L, now());
        return 1;
    });
    // surf.height(pos [, t]) or surf.height(x, z [, t]) -> m: the water's height there, swell and breakers
    vm.registerFunction("surf", "height", [this](lua_State* L) {
        double t = 0.0;
        const glm::vec2 xz = pointAndTime(L, *this, t);
        lua_pushnumber(L, m_loaded ? m_waves.height(xz, t) : 0.0f);
        return 1;
    });
    // surf.face(pos [, t]) -> {height, normal, flow, wave, waveHeight, steepness, stage, toPeel, onFace, broken, lip}
    vm.registerFunction("surf", "face", [this](lua_State* L) {
        double t = 0.0;
        const glm::vec2 xz = pointAndTime(L, *this, t);
        pushFace(L, m_loaded ? m_waves.face(xz, t) : SurfFace{});
        return 1;
    });
    // surf.crests([t]) -> {{index, height, travelled, breaksAt}, ...}: the breaking waves on their way in, seaward first
    vm.registerFunction("surf", "crests", [this](lua_State* L) {
        std::vector<SurfCrest> list;
        if (m_loaded) m_waves.crests(luaL_optnumber(L, 1, now()), list);
        lua_createtable(L, int(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            lua_createtable(L, 0, 4);
            lua_pushinteger(L, lua_Integer(list[i].index));
            lua_setfield(L, -2, "index");
            lua_pushnumber(L, list[i].height);
            lua_setfield(L, -2, "height");
            lua_pushnumber(L, list[i].travelled);
            lua_setfield(L, -2, "travelled");
            lua_pushnumber(L, list[i].breaksAt);
            lua_setfield(L, -2, "breaksAt");
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
}

} // namespace khy
