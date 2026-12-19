// Chaos Buddies' cb.data, cb.restart, cb.match and cb.setup. Since 19 Dec cb.restart, cb.match and cb.setup are the
// engine's khy.restart, khy.restarts and khy.keep for every game (ScriptModule::bindGameData) under CB's old names.
// cb.data reads data/<name>.json until the engine's data.load (KD) lands; then it becomes that one too.
#include "ChaosData.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <typeindex>

namespace chaos {

std::vector<khy::ModuleDependency> ChaosDataModule::dependencies() const {
    return { { std::type_index(typeid(khy::ScriptModule)), false, "the cb.data Lua function" } };
}

void ChaosDataModule::init(khy::Application& app) {
    auto* scripts = app.getModule<khy::ScriptModule>();
    if (!scripts) return;
    m_folder = (std::filesystem::path(scripts->gameFolder()) / "data").string();
    // cb.data(name) -> table, or nil and why (name: match, items, crates ...); read afresh on every call
    scripts->vm().registerFunction("cb", "data", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const bool plain = !name.empty() && name.size() <= 64 &&
                           std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
        if (!plain) return luaL_error(L, "cb.data: '%s' is not a data file name (lower-case letters, digits and _)", name.c_str());
        khy::datafile::Loaded loaded;
        std::string why;
        if (!khy::datafile::load(m_folder, name, loaded, &why)) {
            if (!khy::datafile::exists(m_folder, name)) why = "no data/" + name + ".json in " + m_folder;
            lua_pushnil(L);
            lua_pushlstring(L, why.data(), why.size());
            return 2;
        }
        khy::ScriptVM::pushJson(L, loaded.data);
        return 1;
    });
    // cb.restart(): khy.restart (a new match: every script loads again at the start of the next frame)
    scripts->vm().registerFunction("cb", "restart", [scripts](lua_State*) {
        scripts->requestRestart();
        return 0;
    });
    // cb.match() -> n: khy.restarts (0 the first match, one more each restart). What a script keeps in shared across its
    // own reload (the item slots) starts empty when the number changed (G585).
    scripts->vm().registerFunction("cb", "match", [scripts](lua_State* L) {
        lua_pushinteger(L, scripts->restarts());
        return 1;
    });
    // cb.setup(table) keeps the match setup across cb.restart; cb.setup() reads it back: khy.keep
    scripts->vm().registerFunction("cb", "setup", [scripts](lua_State* L) {
        if (lua_istable(L, 1)) {
            scripts->keep(khy::ScriptVM::toJson(L, 1).dump());
            return 0;
        }
        const nlohmann::json j = scripts->kept().empty() ? nlohmann::json::object() : nlohmann::json::parse(scripts->kept(), nullptr, false);
        khy::ScriptVM::pushJson(L, j.is_object() ? j : nlohmann::json::object());
        return 1;
    });
}

} // namespace chaos
