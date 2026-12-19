// Panels a project adds to the editor (G497): see khy/EditorPanels.h. Tests: tests/test_editor_panels.cpp.
#include "khy/EditorPanels.h"

#include "khy/GameManifest.h"

#if KHY_ENABLE_LUA
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <algorithm>
#include <utility>

namespace khy {

namespace {
// One list for the program: a game's module registers into the same editor whichever library its code sits in (one engine
// copy per program, G876).
std::vector<std::unique_ptr<EditorPanel>>& registeredPanels() {
    static std::vector<std::unique_ptr<EditorPanel>> panels;
    return panels;
}
} // namespace

bool registerEditorPanel(std::unique_ptr<EditorPanel> panel) {
    if (!panel) return false;
    const std::string id = panel->id();
    if (id.empty()) return false;
    auto& all = registeredPanels();
    for (auto& p : all)
        if (p->id() == id) {
            p = std::move(panel);
            return true;
        }
    all.push_back(std::move(panel));
    return true;
}

bool unregisterEditorPanel(const std::string& id) {
    auto& all = registeredPanels();
    const auto gone = std::remove_if(all.begin(), all.end(), [&](const std::unique_ptr<EditorPanel>& p) { return p->id() == id; });
    const bool had = gone != all.end();
    all.erase(gone, all.end());
    return had;
}

std::vector<EditorPanel*> editorPanels() {
    std::vector<EditorPanel*> out;
    for (const auto& p : registeredPanels()) out.push_back(p.get());
    return out;
}

bool ScriptPanels::declare(ScriptPanel p) {
    if (p.id.empty()) return false;
    if (p.title.empty()) p.title = p.id;
    for (ScriptPanel& was : list)
        if (was.id == p.id) {
            was = std::move(p);
            return true;
        }
    list.push_back(std::move(p));
    return true;
}

bool ScriptPanels::remove(const std::string& id) {
    const auto gone = std::remove_if(list.begin(), list.end(), [&](const ScriptPanel& p) { return p.id == id; });
    const bool had = gone != list.end();
    list.erase(gone, list.end());
    return had;
}

const ScriptPanel* ScriptPanels::find(const std::string& id) const {
    for (const ScriptPanel& p : list)
        if (p.id == id) return &p;
    return nullptr;
}

bool tuneKeyInPanel(const std::string& key, const std::string& prefix) {
    if (prefix.empty() || key.size() < prefix.size() || key.compare(0, prefix.size(), prefix) != 0) return false;
    return key.size() == prefix.size() || key[prefix.size()] == '.';
}

const std::vector<OptInPanel>& optInEditorPanels() {
    static const std::vector<OptInPanel> panels = {
        { "weaponStyles", "Weapon Styles", "Fighting games whose fighters hold a weapon style (combat.wield and combat/<style>.form.json)." },
    };
    return panels;
}

bool editorPanelListed(const GameManifest& manifest, const std::string& name) {
    return std::find(manifest.editorPanels.begin(), manifest.editorPanels.end(), name) != manifest.editorPanels.end();
}

#if KHY_ENABLE_LUA
namespace {
// t[field] as words, "" when it is not a string.
std::string panelField(lua_State* L, int table, const char* field) {
    lua_getfield(L, table, field);
    std::string out = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    return out;
}
// t[field] as a list of words: a string alone is a list of one.
std::vector<std::string> panelLines(lua_State* L, int table, const char* field) {
    std::vector<std::string> out;
    lua_getfield(L, table, field);
    if (lua_type(L, -1) == LUA_TSTRING) {
        out.emplace_back(lua_tostring(L, -1));
    } else if (lua_istable(L, -1)) {
        const auto n = static_cast<lua_Integer>(lua_rawlen(L, -1));
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_type(L, -1) == LUA_TSTRING) out.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return out;
}
} // namespace

void bindEditorPanels(ScriptVM& vm, ScriptPanels& panels) {
    ScriptPanels* list = &panels;
    ScriptVM* v = &vm;
    // editor.panel{id=, title=, tip=, settings=, notes=, buttons=} -> true, or false and why
    vm.registerFunction("editor", "panel", [list, v](lua_State* L) {
        if (!lua_istable(L, 1)) return luaL_error(L, "editor.panel: give a table, {id = \"weaponArts\", title = \"Weapon arts\", settings = \"arts\"}");
        ScriptPanel p;
        p.id = panelField(L, 1, "id");
        p.title = panelField(L, 1, "title");
        p.tip = panelField(L, 1, "tip");
        p.settings = panelField(L, 1, "settings");
        p.notes = panelLines(L, 1, "notes");
        p.buttons = panelLines(L, 1, "buttons");
        p.source = v->currentSourceCopy();
        if (!list->declare(std::move(p))) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "editor.panel: it needs an id");
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // editor.removePanel(id) -> whether there was one
    vm.registerFunction("editor", "removePanel", [list](lua_State* L) {
        lua_pushboolean(L, list->remove(luaL_checkstring(L, 1)) ? 1 : 0);
        return 1;
    });
}
#endif

} // namespace khy
