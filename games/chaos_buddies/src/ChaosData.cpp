// cb.data(name) -> the game's data/<name>.json (or .yml) as a Lua table, read
// fresh on every call, so an edit shows the next time a script asks (the
// scripts reload when saved; the data is read again then).
#include "ChaosData.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"

#include <filesystem>
#include <typeindex>

namespace chaos {

namespace {

// Pushes a JSON value as Lua: objects and arrays become tables (arrays from 1).
void pushJson(lua_State* L, const nlohmann::json& j, int depth = 0) {
    if (depth > 64) {
        lua_pushnil(L);
        return;
    }
    switch (j.type()) {
    case nlohmann::json::value_t::boolean: lua_pushboolean(L, j.get<bool>() ? 1 : 0); break;
    case nlohmann::json::value_t::number_integer:
    case nlohmann::json::value_t::number_unsigned: lua_pushinteger(L, j.get<lua_Integer>()); break;
    case nlohmann::json::value_t::number_float: lua_pushnumber(L, j.get<double>()); break;
    case nlohmann::json::value_t::string: {
        const std::string& s = j.get_ref<const std::string&>();
        lua_pushlstring(L, s.data(), s.size());
        break;
    }
    case nlohmann::json::value_t::array: {
        lua_createtable(L, int(j.size()), 0);
        lua_Integer i = 1;
        for (const nlohmann::json& v : j) {
            pushJson(L, v, depth + 1);
            lua_rawseti(L, -2, i++);
        }
        break;
    }
    case nlohmann::json::value_t::object: {
        lua_createtable(L, 0, int(j.size()));
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.key().rfind("//", 0) == 0) continue; // "// what" notes are for people
            pushJson(L, it.value(), depth + 1);
            lua_setfield(L, -2, it.key().c_str());
        }
        break;
    }
    default: lua_pushnil(L); break;
    }
}

bool validName(const std::string& n) {
    if (n.empty() || n.size() > 64) return false;
    for (char c : n)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}

} // namespace

std::vector<khy::ModuleDependency> ChaosDataModule::dependencies() const {
    return { { std::type_index(typeid(khy::ScriptModule)), false, "the cb.data Lua function" } };
}

void ChaosDataModule::init(khy::Application& app) {
    m_app = &app;
    auto* scripts = app.getModule<khy::ScriptModule>();
    if (!scripts) return;
    m_folder = (std::filesystem::path(scripts->gameFolder()) / "data").string();
    // cb.data(name) -> table, or nil and why (name: match, items, crates ...)
    scripts->vm().registerFunction("cb", "data", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (!validName(name)) return luaL_error(L, "cb.data: '%s' is not a data file name (lower-case letters, digits and _)", name.c_str());
        const std::vector<std::filesystem::path> files = khy::datafile::variants(m_folder, name);
        if (files.empty()) {
            lua_pushnil(L);
            lua_pushfstring(L, "no data/%s.json in %s", name.c_str(), m_folder.c_str());
            return 2;
        }
        nlohmann::json j;
        std::string why;
        if (!khy::datafile::loadFile(files.front(), j, &why)) {
            lua_pushnil(L);
            lua_pushlstring(L, why.data(), why.size());
            return 2;
        }
        pushJson(L, j);
        return 1;
    });
    // cb.restart(): a new match. Every script reloads at the start of the next frame, so
    // everything they made (walls, crates, HUD) is made again; never from inside a script.
    scripts->vm().registerFunction("cb", "restart", [this](lua_State*) {
        m_restart = true;
        return 0;
    });
    // cb.match() -> n: which match this is (0 the first, one more each cb.restart). What a script keeps in shared across
    // its own reload (the item slots) starts empty when the number changed (G585, Kees 10 Dec 22:46: "I spawned in with the
    // last weapon I had from last match").
    scripts->vm().registerFunction("cb", "match", [this](lua_State* L) {
        lua_pushinteger(L, m_match);
        return 1;
    });
    // cb.setup(table) keeps the match setup (the lobby's map seed, team count) across cb.restart; cb.setup() reads it
    // back (an empty table before any). Plain values only: numbers, text, true/false and tables of them.
    scripts->vm().registerFunction("cb", "setup", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            m_setup = khy::ScriptVM::toJson(L, 1);
            return 0;
        }
        pushJson(L, m_setup.is_object() ? m_setup : nlohmann::json::object());
        return 1;
    });
}

void ChaosDataModule::update(const khy::UpdateContext&) {
    if (!m_restart || !m_app) return;
    m_restart = false;
    ++m_match;
    if (auto* scripts = m_app->getModule<khy::ScriptModule>()) scripts->reloadAll();
}

} // namespace chaos
