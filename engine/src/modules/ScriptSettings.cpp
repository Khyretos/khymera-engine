// settings.*: every player setting by key (khy/SettingsCatalog.h), and the
// game's own rows in the shared Settings menu (GameShellModule), from Lua.
// docs/api/lua/settings.yaml; docs/GAME_SHELL.md "Settings".
#include "khy/Application.h"
#include "khy/ScriptVM.h"
#include "khy/SettingsCatalog.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/SettingsModule.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace khy {

namespace {

// A Lua value as a setting's text: true/false, a number, a string.
std::string valueText(lua_State* L, int index, const char* fn) {
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: return lua_toboolean(L, index) ? "true" : "false";
    case LUA_TNUMBER: {
        if (lua_isinteger(L, index)) return std::to_string(lua_tointeger(L, index));
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%g", lua_tonumber(L, index));
        return buf;
    }
    case LUA_TSTRING: return lua_tostring(L, index);
    default: luaL_error(L, "%s: the value is true/false, a number or a string", fn); return {};
    }
}

// A setting's text pushed as what it is: a boolean, a number, or a string.
void pushValue(lua_State* L, SettingInfo::Kind kind, const std::string& text) {
    if (kind == SettingInfo::Kind::Toggle) {
        lua_pushboolean(L, text == "true");
        return;
    }
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    const bool number = !text.empty() && end == text.c_str() + text.size();
    if (!number) lua_pushstring(L, text.c_str());
    else if (v == static_cast<double>(static_cast<lua_Integer>(v)) && text.find_first_of(".eE") == std::string::npos) lua_pushinteger(L, static_cast<lua_Integer>(v));
    else lua_pushnumber(L, v);
}

const char* kindName(SettingInfo::Kind kind) {
    switch (kind) {
    case SettingInfo::Kind::Toggle: return "toggle";
    case SettingInfo::Kind::Slider: return "slider";
    case SettingInfo::Kind::Choice: return "choice";
    }
    return "";
}

void pushStrings(lua_State* L, const std::vector<std::string>& list) {
    lua_createtable(L, static_cast<int>(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        lua_pushstring(L, list[i].c_str());
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
}

std::vector<std::string> fieldStrings(lua_State* L, int table, const char* key) {
    std::vector<std::string> out;
    lua_getfield(L, table, key);
    if (lua_istable(L, -1)) {
        const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, -1));
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_type(L, -1) == LUA_TSTRING || lua_type(L, -1) == LUA_TNUMBER) out.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return out;
}

} // namespace

void ScriptModule::bindSettings() {
    ScriptVM& vm = *m_vm;
    Application* app = m_app;
    // The settings in use: the shared menu's, else SettingsModule's; null in a game with neither.
    auto settingsIn = [app]() -> EngineSettings* {
        if (auto* shell = app->getModule<GameShellModule>()) return &shell->engineSettings();
        if (auto* sm = app->getModule<SettingsModule>()) return &sm->settings();
        return nullptr;
    };

    // settings.get(key) -> the value: true/false, a number, or a string ("fsr2", "1920x1080").
    vm.registerFunction("settings", "get", [app, settingsIn](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        if (auto* shell = app->getModule<GameShellModule>()) {
            std::string text;
            if (!shell->settingText(key, text)) return luaL_error(L, "settings.get: there is no setting '%s' (settings.keys() lists them)", key.c_str());
            SettingInfo::Kind kind = SettingInfo::Kind::Choice;
            if (const SettingInfo* info = findSetting(key)) kind = info->kind;
            for (const GameShellModule::GameSetting& g : shell->gameSettings())
                if (g.key == key) kind = g.kind;
            pushValue(L, kind, text);
            return 1;
        }
        const SettingInfo* info = findSetting(key);
        if (!info) return luaL_error(L, "settings.get: there is no setting '%s' (settings.keys() lists them)", key.c_str());
        EngineSettings* s = settingsIn();
        pushValue(L, info->kind, settingValue(*info, s ? *s : EngineSettings{}));
        return 1;
    });

    // settings.set(key, value): changes it at once (and saves it); an error for a key or value it can't take.
    vm.registerFunction("settings", "set", [app](lua_State* L) {
        const std::string key = luaL_checkstring(L, 1);
        const std::string value = valueText(L, 2, "settings.set");
        std::string why;
        if (auto* shell = app->getModule<GameShellModule>()) {
            if (!shell->setSetting(key, value, &why)) return luaL_error(L, "settings.set: %s", why.c_str());
            return 0;
        }
        auto* sm = app->getModule<SettingsModule>();
        const SettingInfo* info = findSetting(key);
        if (!info) return luaL_error(L, "settings.set: there is no setting '%s' (settings.keys() lists them)", key.c_str());
        if (!sm) return luaL_error(L, "settings.set: this game has no settings (add a GameShellModule or a SettingsModule)");
        if (!setSettingValue(*info, sm->settings(), value, &why)) return luaL_error(L, "settings.set: %s", why.c_str());
        sm->apply();
        sm->save();
        return 0;
    });

    // settings.keys([tab]) -> { {key, tab, group, label, hint, kind, min, max, step, options, values, value}, ... }
    vm.registerFunction("settings", "keys", [app, settingsIn](lua_State* L) {
        SettingsTab only = SettingsTab::Display;
        const bool filter = !lua_isnoneornil(L, 1);
        if (filter && !settingsTabFromName(luaL_checkstring(L, 1), only))
            return luaL_error(L, "settings.keys: no tab '%s' (Display, Graphics, Effects, Sound, Controls, Accessibility, Game)", lua_tostring(L, 1));
        auto* shell = app->getModule<GameShellModule>();
        EngineSettings* s = settingsIn();
        const EngineSettings none;
        lua_newtable(L);
        lua_Integer n = 0;
        auto push = [&](const std::string& key, SettingsTab tab, const std::string& group, const std::string& label, const std::string& hint,
                        SettingInfo::Kind kind, float min, float max, float step, const std::vector<std::string>& options,
                        const std::vector<std::string>& values, const std::string& value) {
            if (filter && tab != only) return;
            lua_createtable(L, 0, 12);
            lua_pushstring(L, key.c_str());
            lua_setfield(L, -2, "key");
            lua_pushstring(L, settingsTabName(tab));
            lua_setfield(L, -2, "tab");
            lua_pushstring(L, group.c_str());
            lua_setfield(L, -2, "group");
            lua_pushstring(L, label.c_str());
            lua_setfield(L, -2, "label");
            lua_pushstring(L, hint.c_str());
            lua_setfield(L, -2, "hint");
            lua_pushstring(L, kindName(kind));
            lua_setfield(L, -2, "kind");
            if (kind == SettingInfo::Kind::Slider) {
                lua_pushnumber(L, static_cast<lua_Number>(min));
                lua_setfield(L, -2, "min");
                lua_pushnumber(L, static_cast<lua_Number>(max));
                lua_setfield(L, -2, "max");
                lua_pushnumber(L, static_cast<lua_Number>(step));
                lua_setfield(L, -2, "step");
            }
            if (kind == SettingInfo::Kind::Choice) {
                pushStrings(L, options);
                lua_setfield(L, -2, "options");
                pushStrings(L, values);
                lua_setfield(L, -2, "values");
            }
            pushValue(L, kind, value);
            lua_setfield(L, -2, "value");
            lua_rawseti(L, -2, ++n);
        };
        for (const SettingInfo& i : settingsCatalog()) {
            std::string value;
            if (!shell || !shell->settingText(i.key, value)) value = settingValue(i, s ? *s : none);
            push(i.key, i.tab, i.group, i.label, i.hint, i.kind, i.min, i.max, i.step, i.options, i.values, value);
        }
        if (shell)
            for (const GameShellModule::GameSetting& g : shell->gameSettings()) {
                std::string value;
                shell->settingText(g.key, value);
                push(g.key, g.tab, g.group, g.label, g.hint, g.kind, g.min, g.max, g.step, g.options, g.values, value);
            }
        return 1;
    });

    // settings.add{ key=, label=, hint=, kind="toggle"|"slider"|"choice", tab=, group=, default=,
    //               min=, max=, step=, format=, options={...}, values={...} }: the game's own setting,
    // a row in the shared Settings menu, saved in settings.json ("custom"). settings.get reads it.
    vm.registerFunction("settings", "add", [app](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        auto* shell = app->getModule<GameShellModule>();
        if (!shell) return luaL_error(L, "settings.add: this game has no shared menu (GameShellModule)");
        GameShellModule::GameSetting g;
        g.key = ScriptVM::fieldString(L, 1, "key", "");
        g.label = ScriptVM::fieldString(L, 1, "label", "");
        g.hint = ScriptVM::fieldString(L, 1, "hint", "");
        g.group = ScriptVM::fieldString(L, 1, "group", "");
        const std::string kind = ScriptVM::fieldString(L, 1, "kind", "toggle");
        if (kind == "toggle") g.kind = SettingInfo::Kind::Toggle;
        else if (kind == "slider") g.kind = SettingInfo::Kind::Slider;
        else if (kind == "choice") g.kind = SettingInfo::Kind::Choice;
        else return luaL_error(L, "settings.add: kind is \"toggle\", \"slider\" or \"choice\", not '%s'", kind.c_str());
        const std::string tab = ScriptVM::fieldString(L, 1, "tab", "Game");
        if (!settingsTabFromName(tab, g.tab)) return luaL_error(L, "settings.add: no tab '%s' (Display, Graphics, Effects, Sound, Controls, Accessibility, Game)", tab.c_str());
        g.min = ScriptVM::fieldNumber(L, 1, "min", 0.0f);
        g.max = ScriptVM::fieldNumber(L, 1, "max", 1.0f);
        g.step = ScriptVM::fieldNumber(L, 1, "step", 0.0f);
        g.format = ScriptVM::fieldString(L, 1, "format", "");
        g.options = fieldStrings(L, 1, "options");
        g.values = fieldStrings(L, 1, "values");
        lua_getfield(L, 1, "default");
        if (!lua_isnil(L, -1)) g.defaultValue = valueText(L, -1, "settings.add");
        lua_pop(L, 1);
        std::string why;
        if (!shell->addGameSetting(std::move(g), &why)) return luaL_error(L, "settings.add: %s", why.c_str());
        return 0;
    });

    // settings.hide("graphics.shadowRays", "graphics.cloud*", ...): the menu template (G149). Those rows leave this game's
    // Settings page (a key, or every key starting with what comes before a '*'); the settings still work from scripts.
    // settings.show(...) puts them back. A name that is no setting is an error, so a typo doesn't hide nothing quietly.
    vm.registerFunction("settings", "hide", [app](lua_State* L) {
        auto* shell = app->getModule<GameShellModule>();
        if (!shell) return luaL_error(L, "settings.hide: this game has no shared menu (GameShellModule)");
        for (int i = 1; i <= lua_gettop(L); ++i) {
            std::string why;
            if (!shell->hideSetting(luaL_checkstring(L, i), &why)) return luaL_error(L, "settings.hide: %s", why.c_str());
        }
        return 0;
    });
    vm.registerFunction("settings", "show", [app](lua_State* L) {
        auto* shell = app->getModule<GameShellModule>();
        if (!shell) return luaL_error(L, "settings.show: this game has no shared menu (GameShellModule)");
        for (int i = 1; i <= lua_gettop(L); ++i) shell->showSetting(luaL_checkstring(L, i));
        return 0;
    });

    // settings.open([tab]): the Settings page, on that tab (default Display).
    vm.registerFunction("settings", "open", [app](lua_State* L) {
        auto* shell = app->getModule<GameShellModule>();
        if (!shell) return luaL_error(L, "settings.open: this game has no shared menu (GameShellModule)");
        SettingsTab tab = SettingsTab::Display;
        if (!lua_isnoneornil(L, 1) && !settingsTabFromName(luaL_checkstring(L, 1), tab))
            return luaL_error(L, "settings.open: no tab '%s' (Display, Graphics, Effects, Sound, Controls, Accessibility, Game)", lua_tostring(L, 1));
        shell->openSettings(tab);
        return 0;
    });

    // settings.tabs() -> {"Display", "Graphics", ...}: the tab names settings.add and settings.open take.
    vm.registerFunction("settings", "tabs", [](lua_State* L) {
        lua_createtable(L, kSettingsTabCount, 0);
        for (int k = 0; k < kSettingsTabCount; ++k) {
            lua_pushstring(L, settingsTabName(static_cast<SettingsTab>(k)));
            lua_rawseti(L, -2, k + 1);
        }
        return 1;
    });
}

} // namespace khy
