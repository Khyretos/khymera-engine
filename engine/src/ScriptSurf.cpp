// surf.* for Lua (G369): see khy/ScriptSurf.h.
#include "khy/ScriptSurf.h"

#include "khy/LuaAux.h"
#include "khy/OceanRenderer.h"
#include "khy/Module.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace khy {

std::vector<ScriptSurf*>& surfSpotsInUse() {
    static std::vector<ScriptSurf*> list;
    return list;
}

ScriptSurf::ScriptSurf(Application* app) : m_app(app) { surfSpotsInUse().push_back(this); }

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

void ScriptSurf::render(const RenderContext& ctx, const OceanWaves* sea, float seaTime) {
    if (!m_app || !m_loaded) return;
    m_stats = buildSurfBreakers(m_waves, now(), ctx.cameraPos, breakerSettings, m_vertices, m_indices);
    if (m_indices.empty()) return;
    if (!m_breakers) m_breakers = std::make_unique<OceanRenderer>(*m_app, m_vertices, m_indices, breakerSettings.column);
    else m_breakers->setSurface(m_vertices, m_indices, Mesh::Memory::HostVisible);
    OceanWaves own;
    if (!sea) {
        own.waves() = m_waves.spot().swell;
        own.seaLevel = m_waves.spot().seaLevel;
        seaTime = float(now());
        sea = &own;
    }
    // The ribbons' vertices are in the world (y over the sea level): drawn with cameraPos 0, like a river.
    m_breakers->drawOcean(ctx, *sea, seaTime, glm::vec3(0.0f));
}

void ScriptSurf::spray(float dt, const glm::vec3& camera, std::vector<SurfSpray>& out) const {
    out.clear();
    if (m_loaded) surfSpray(m_waves, now(), dt, camera, breakerSettings, out);
}

std::string ScriptSurf::boardPath(const std::string& folder, const std::string& name) {
    const std::filesystem::path p(name);
    if (p.extension() == ".json") return p.is_absolute() || folder.empty() ? name : (std::filesystem::path(folder) / p).string();
    return (std::filesystem::path(folder) / "surf" / (name + ".board.json")).string();
}

void ScriptSurf::setBoard(const SurfBoard& board, const std::string& file) {
    m_board = board;
    m_boardFile = file;
    for (auto& [id, r] : m_riders) r.sim.setBoard(board);
}

bool ScriptSurf::loadBoard(const std::string& name, std::string* why) {
    std::string first;
    for (const auto& folder : { writeFolder, readFolder }) {
        if (!folder) continue;
        const std::string path = boardPath(folder(), name);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) {
            if (first.empty()) first = path;
            continue;
        }
        SurfBoard b;
        if (!b.loadJson(path, why)) return false;
        setBoard(b, path);
        return true;
    }
    if (why) *why = "no surfboard " + (first.empty() ? name : first);
    return false;
}

void ScriptSurf::update(float dt) {
    if (!m_loaded || m_riders.empty()) return;
    const double t = now();
    for (auto& [id, r] : m_riders) {
        r.sim.step(m_waves, t, dt, r.control);
        for (std::string& e : r.sim.takeEvents())
            if (r.events.size() < 32) r.events.push_back(std::move(e));
        r.control.popUp = r.control.bail = false; // a press, not a hold
    }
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
    lua_pushnumber(L, double(f.height));
    lua_setfield(L, -2, "height");
    ScriptVM::pushVec3(L, f.normal);
    lua_setfield(L, -2, "normal");
    ScriptVM::pushVec3(L, f.flow);
    lua_setfield(L, -2, "flow");
    lua_pushinteger(L, lua_Integer(f.wave));
    lua_setfield(L, -2, "wave");
    lua_pushnumber(L, double(f.waveHeight));
    lua_setfield(L, -2, "waveHeight");
    lua_pushnumber(L, double(f.steepness));
    lua_setfield(L, -2, "steepness");
    lua_pushnumber(L, double(f.stage));
    lua_setfield(L, -2, "stage");
    lua_pushnumber(L, double(f.toPeel));
    lua_setfield(L, -2, "toPeel");
    lua_pushboolean(L, f.onFace);
    lua_setfield(L, -2, "onFace");
    lua_pushboolean(L, f.broken);
    lua_setfield(L, -2, "broken");
    lua_pushnumber(L, double(f.lip));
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
        lua_pushnumber(L, m_loaded ? double(m_waves.height(xz, t)) : double(0.0f));
        return 1;
    });
    // surf.face(pos [, t]) -> {height, normal, flow, wave, waveHeight, steepness, stage, toPeel, onFace, broken, lip}
    vm.registerFunction("surf", "face", [this](lua_State* L) {
        double t = 0.0;
        const glm::vec2 xz = pointAndTime(L, *this, t);
        pushFace(L, m_loaded ? m_waves.face(xz, t) : SurfFace{});
        return 1;
    });
    // surf.board(name) -> true, or nil and why: the board every surfer rides (<game>/surf/<name>.board.json)
    vm.registerFunction("surf", "board", [this](lua_State* L) {
        std::string why;
        if (!loadBoard(luaL_checkstring(L, 1), &why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // surf.rider(pos [, heading degrees]) -> id: a surfer lying on their board there
    vm.registerFunction("surf", "rider", [this](lua_State* L) {
        const glm::vec3 p = ScriptVM::toVec3(L, 1);
        const float heading = float(luaL_optnumber(L, 2, 0.0)) * 0.017453293f;
        const int id = m_nextRider++;
        Rider& r = m_riders[id];
        r.sim.setBoard(m_board);
        r.sim.place(glm::vec2(p.x, p.z), heading, m_waves, now());
        lua_pushinteger(L, id);
        return 1;
    });
    // surf.control(id, {paddle = 0..1, turn = -1..1, popUp = bool, bail = bool}): fields left out keep their value;
    // popUp and bail are presses (the next step uses them once)
    vm.registerFunction("surf", "control", [this](lua_State* L) {
        auto it = m_riders.find(int(luaL_checkinteger(L, 1)));
        if (it == m_riders.end() || !lua_istable(L, 2)) return 0;
        SurfControl& c = it->second.control;
        c.paddle = std::clamp(ScriptVM::fieldNumber(L, 2, "paddle", c.paddle), 0.0f, 1.0f);
        c.turn = std::clamp(ScriptVM::fieldNumber(L, 2, "turn", c.turn), -1.0f, 1.0f);
        c.popUp = ScriptVM::fieldBool(L, 2, "popUp", c.popUp);
        c.bail = ScriptVM::fieldBool(L, 2, "bail", c.bail);
        return 0;
    });
    // surf.riderState(id) -> {state, position, velocity, heading, speed, up, rider, caught, wave, rideTime, under,
    // events} or nil; events: what happened since the last call ("caught", "popup", "ride", "wipeout", ...)
    vm.registerFunction("surf", "riderState", [this](lua_State* L) {
        auto it = m_riders.find(int(luaL_checkinteger(L, 1)));
        if (it == m_riders.end()) {
            lua_pushnil(L);
            return 1;
        }
        const SurfRider& s = it->second.sim;
        lua_createtable(L, 0, 12);
        lua_pushstring(L, SurfRider::stateName(s.state()));
        lua_setfield(L, -2, "state");
        ScriptVM::pushVec3(L, s.boardPosition());
        lua_setfield(L, -2, "position");
        ScriptVM::pushVec3(L, s.boardVelocity());
        lua_setfield(L, -2, "velocity");
        lua_pushnumber(L, double(s.heading() * 57.29578f));
        lua_setfield(L, -2, "heading");
        lua_pushnumber(L, double(s.speed()));
        lua_setfield(L, -2, "speed");
        ScriptVM::pushVec3(L, s.boardUp());
        lua_setfield(L, -2, "up");
        ScriptVM::pushVec3(L, s.riderPosition());
        lua_setfield(L, -2, "rider");
        lua_pushboolean(L, s.caught());
        lua_setfield(L, -2, "caught");
        lua_pushinteger(L, lua_Integer(s.wave()));
        lua_setfield(L, -2, "wave");
        lua_pushnumber(L, double(s.rideTime()));
        lua_setfield(L, -2, "rideTime");
        lua_pushnumber(L, double(s.underWater()));
        lua_setfield(L, -2, "under");
        auto& ev = it->second.events;
        lua_createtable(L, int(ev.size()), 0);
        for (size_t i = 0; i < ev.size(); ++i) {
            lua_pushstring(L, ev[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, "events");
        ev.clear();
        return 1;
    });
    // surf.removeRider(id)
    vm.registerFunction("surf", "removeRider", [this](lua_State* L) {
        m_riders.erase(int(luaL_checkinteger(L, 1)));
        return 0;
    });
    // surf.crests([t]) -> {{index, height, travelled, along, breaksAt}, ...}: the breaking waves on their way in, seaward first
    vm.registerFunction("surf", "crests", [this](lua_State* L) {
        std::vector<SurfCrest> list;
        if (m_loaded) m_waves.crests(luaL_optnumber(L, 1, now()), list);
        lua_createtable(L, int(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            lua_createtable(L, 0, 5);
            lua_pushnumber(L, double(m_waves.spot().brk.startDistance + list[i].travelled));
            lua_setfield(L, -2, "along");
            lua_pushinteger(L, lua_Integer(list[i].index));
            lua_setfield(L, -2, "index");
            lua_pushnumber(L, double(list[i].height));
            lua_setfield(L, -2, "height");
            lua_pushnumber(L, double(list[i].travelled));
            lua_setfield(L, -2, "travelled");
            lua_pushnumber(L, list[i].breaksAt);
            lua_setfield(L, -2, "breaksAt");
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
}

} // namespace khy
