#include "khy/modules/TeamsModule.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/GameData.h"
#include "khy/LuaAux.h"
#include "khy/Log.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <system_error>
#include <typeindex>

namespace khy {

std::vector<ModuleDependency> TeamsModule::dependencies() const {
    return { { std::type_index(typeid(ScriptModule)), false, "the game's data folder and the teams.* Lua table" } };
}

void TeamsModule::init(Application& app) {
    m_app = &app;
    if (auto* scripts = app.getModule<ScriptModule>(); scripts && scripts->gameData()) {
        const std::filesystem::path folder = scripts->gameData()->dataFolder();
        const std::vector<std::filesystem::path> files = folder.empty() ? std::vector<std::filesystem::path>{} : datafile::variants(folder, "teams");
        if (!files.empty()) m_file = files.front();
    }
    read();
    bindLua();
}

void TeamsModule::read() {
    if (m_file.empty()) {
        log::get(name())->info("teams: no data/teams.json, the default {} teams and {} colours", m_teams.teams().size(), m_teams.palette().size());
        return;
    }
    std::error_code ec;
    m_fileTime = std::filesystem::last_write_time(m_file, ec);
    datafile::Loaded loaded;
    std::string why;
    if (!datafile::load(m_file.parent_path(), "teams", loaded, &why) || !m_teams.load(loaded.data, &why)) {
        log::get(name())->warn("teams: {} not read ({}): the teams stay as they were", m_file.string(), why);
        return;
    }
    log::get(name())->info("teams: {} teams, {} colours from {}", m_teams.teams().size(), m_teams.palette().size(), m_file.string());
}

void TeamsModule::update(const UpdateContext& ctx) {
    if (m_file.empty() || (m_checkIn -= ctx.dt) > 0.0f) return;
    m_checkIn = 1.0f;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(m_file, ec);
    if (!ec && t != m_fileTime) read();
}

std::vector<Teams::Pick> TeamsModule::current() const {
    if (m_shared) return *m_shared;
    std::vector<std::optional<Teams::Pick>> picks = m_picker ? m_picker() : std::vector<std::optional<Teams::Pick>>{};
    if (picks.size() < m_luaPicks.size()) picks.resize(m_luaPicks.size());
    for (size_t i = 0; i < m_luaPicks.size(); ++i)
        if (m_luaPicks[i]) picks[i] = m_luaPicks[i];
    return m_teams.resolve(picks);
}

bool TeamsModule::coloursOf(int team, glm::vec3& main, glm::vec3& trim) const {
    const std::vector<Teams::Pick> now = current();
    if (team < 0 || team >= static_cast<int>(now.size())) {
        main = trim = glm::vec3(0.5f);
        return false;
    }
    main = m_teams.colour(now[static_cast<size_t>(team)][0]);
    trim = m_teams.colour(now[static_cast<size_t>(team)][1]);
    return true;
}

bool TeamsModule::coloursOf(const std::string& id, glm::vec3& main, glm::vec3& trim) const {
    return coloursOf(m_teams.teamIndex(id), main, trim);
}

void TeamsModule::pick(int team, const Teams::Pick& p) {
    if (team < 0) return;
    if (static_cast<size_t>(team) >= m_luaPicks.size()) m_luaPicks.resize(static_cast<size_t>(team) + 1);
    m_luaPicks[static_cast<size_t>(team)] = p;
}

namespace {
// A colour given as a palette name or a 0-based index; -1 when neither.
int colourArg(lua_State* L, int index, const Teams& teams) {
    if (lua_type(L, index) == LUA_TNUMBER) {
        const int i = static_cast<int>(lua_tointeger(L, index));
        return i >= 0 && i < static_cast<int>(teams.palette().size()) ? i : -1;
    }
    return lua_type(L, index) == LUA_TSTRING ? teams.colourIndex(lua_tostring(L, index)) : -1;
}
} // namespace

void TeamsModule::bindLua() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    ScriptVM& vm = scripts->vm();
    // teams.all() -> {red = {main = Vec, trim = Vec, name = "Red", index = 0, trimIndex = 9}, blue = ...}: every team now
    vm.registerFunction("teams", "all", [this](lua_State* L) {
        const std::vector<Teams::Pick> now = current();
        lua_createtable(L, 0, static_cast<int>(now.size()));
        for (size_t i = 0; i < now.size() && i < m_teams.teams().size(); ++i) {
            lua_createtable(L, 0, 5);
            ScriptVM::pushVec3(L, m_teams.colour(now[i][0]));
            lua_setfield(L, -2, "main");
            ScriptVM::pushVec3(L, m_teams.colour(now[i][1]));
            lua_setfield(L, -2, "trim");
            lua_pushstring(L, m_teams.colourName(now[i][0]).c_str());
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, now[i][0]);
            lua_setfield(L, -2, "index");
            lua_pushinteger(L, now[i][1]);
            lua_setfield(L, -2, "trimIndex");
            lua_setfield(L, -2, m_teams.teams()[i].id.c_str());
        }
        return 1;
    });
    // teams.ids() -> {"red", "blue", ...}: the teams in order
    vm.registerFunction("teams", "ids", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_teams.teams().size()), 0);
        for (size_t i = 0; i < m_teams.teams().size(); ++i) {
            lua_pushstring(L, m_teams.teams()[i].id.c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
    // teams.colours(id) -> main Vec, trim Vec, name; nil when there is no such team
    vm.registerFunction("teams", "colours", [this](lua_State* L) {
        const int i = m_teams.teamIndex(luaL_checkstring(L, 1));
        glm::vec3 main, trim;
        if (!coloursOf(i, main, trim)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, main);
        ScriptVM::pushVec3(L, trim);
        lua_pushstring(L, m_teams.colourName(current()[static_cast<size_t>(i)][0]).c_str());
        return 3;
    });
    // teams.hex(id [, scale]) -> "#33b84c": the team's main colour for a page's style; nil when there is no such team
    vm.registerFunction("teams", "hex", [this](lua_State* L) {
        glm::vec3 main, trim;
        if (!coloursOf(m_teams.teamIndex(luaL_checkstring(L, 1)), main, trim)) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushstring(L, Teams::hex(main, static_cast<float>(luaL_optnumber(L, 2, 1.0))).c_str());
        return 1;
    });
    // teams.palette() -> {{name = "Red", colour = Vec}, ...}: the colours a player can pick, in order (index from 0)
    vm.registerFunction("teams", "palette", [this](lua_State* L) {
        lua_createtable(L, static_cast<int>(m_teams.palette().size()), 0);
        for (size_t i = 0; i < m_teams.palette().size(); ++i) {
            lua_createtable(L, 0, 2);
            lua_pushstring(L, m_teams.palette()[i].name.c_str());
            lua_setfield(L, -2, "name");
            ScriptVM::pushVec3(L, m_teams.palette()[i].rgb);
            lua_setfield(L, -2, "colour");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
        return 1;
    });
    // teams.pick(id, main [, trim]): the team's colours, by palette name or index, over the lobby's
    vm.registerFunction("teams", "pick", [this](lua_State* L) {
        const int team = m_teams.teamIndex(luaL_checkstring(L, 1));
        if (team < 0) return luaL_error(L, "teams.pick: there is no team '%s'", lua_tostring(L, 1));
        const int main = colourArg(L, 2, m_teams);
        if (main < 0) return luaL_error(L, "teams.pick: '%s' is not a colour of the palette", luaL_tolstring(L, 2, nullptr));
        const int trim = lua_isnoneornil(L, 3) ? m_teams.teams()[static_cast<size_t>(team)].trim : colourArg(L, 3, m_teams);
        if (trim < 0) return luaL_error(L, "teams.pick: '%s' is not a colour of the palette", luaL_tolstring(L, 3, nullptr));
        pick(team, { main, trim });
        return 0;
    });
    // teams.share({main1, trim1, main2, trim2, ...} | nil): online, a joiner paints with the host's colours (palette
    // indices, team by team, as teams.all gives them); nil goes back to this machine's own
    vm.registerFunction("teams", "share", [this](lua_State* L) {
        if (!lua_istable(L, 1)) {
            setShared(std::nullopt);
            return 0;
        }
        std::vector<Teams::Pick> picks(m_teams.teams().size());
        for (size_t i = 0; i < picks.size() * 2; ++i) {
            lua_rawgeti(L, 1, static_cast<lua_Integer>(i + 1));
            const int v = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1)) : -1;
            lua_pop(L, 1);
            if (v < 0 || v >= static_cast<int>(m_teams.palette().size()))
                return luaL_error(L, "teams.share: entry %d is not a colour (0 to %d)", static_cast<int>(i + 1), static_cast<int>(m_teams.palette().size()) - 1);
            picks[i / 2][i % 2] = v;
        }
        setShared(std::move(picks));
        return 0;
    });
}

} // namespace khy
