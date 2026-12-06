#include "khy/TuneScript.h"
#include "khy/LuaAux.h"

#include "khy/DataFile.h"

#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

namespace {

ApiParam param(std::string name, std::string type, std::string label, std::string fallback = {}) {
    return ApiParam{ std::move(name), std::move(type), std::move(label), std::move(fallback) };
}

ApiFunction fn(std::string name, std::string label, std::string doc, std::vector<ApiParam> params, ApiParam result = {}, bool pure = false) {
    ApiFunction f;
    f.table = "tune";
    f.name = std::move(name);
    f.label = std::move(label);
    f.category = "Game settings";
    f.doc = std::move(doc);
    f.params = std::move(params);
    f.result = std::move(result);
    f.pure = pure;
    return f;
}

double clampTo(const Tunable& t, double v) {
    if (t.kind == Tunable::Kind::Flag) return v != 0.0 ? 1.0 : 0.0;
    if (!std::isfinite(v)) return t.fallback;
    return std::clamp(v, std::min(t.min, t.max), std::max(t.min, t.max));
}

const std::string* fileText(const ScriptTune& tune, const std::string& key) {
    for (const auto& [k, v] : tune.textFile)
        if (k == key) return &v;
    return nullptr;
}

// A text setting's words as allowed: one of its choices when it has them (else the default).
std::string allowedText(const Tunable& t, const std::string& v) {
    if (t.choices.empty() || std::find(t.choices.begin(), t.choices.end(), v) != t.choices.end()) return v;
    return t.fallbackText;
}

const double* fileValue(const ScriptTune& tune, const std::string& key) {
    for (const auto& [k, v] : tune.file)
        if (k == key) return &v;
    return nullptr;
}

} // namespace

Tunable* ScriptTune::find(const std::string& key) {
    for (Tunable& t : list)
        if (t.key == key) return &t;
    return nullptr;
}

Tunable& ScriptTune::declare(Tunable t) {
    if (t.kind == Tunable::Kind::Number && t.min > t.max) std::swap(t.min, t.max);
    if (t.kind == Tunable::Kind::Text) {
        const std::string* stored = fileText(*this, t.key);
        t.saved = stored != nullptr;
        t.text = stored ? allowedText(t, *stored) : t.fallbackText;
    } else {
        t.fallback = clampTo(t, t.fallback);
        const double* stored = fileValue(*this, t.key);
        t.saved = stored != nullptr;
        t.value = stored ? clampTo(t, *stored) : t.fallback;
    }
    if (Tunable* old = find(t.key)) {
        // Declared again (every frame, or after a reload): keep the value set since, take the new label, range and default.
        const bool kept = old->saved && old->kind == t.kind;
        const double now = old->value;
        const std::string nowText = old->text;
        if (t.source.empty()) t.source = old->source;
        *old = t;
        if (kept) {
            old->saved = true;
            if (old->kind == Tunable::Kind::Text) old->text = allowedText(*old, nowText);
            else old->value = clampTo(*old, now);
        }
        return *old;
    }
    list.push_back(std::move(t));
    return list.back();
}

bool ScriptTune::set(const std::string& key, double value, std::string* error) {
    Tunable* t = find(key);
    if (!t) {
        if (error) *error = "no script declares a game setting called '" + key + "'";
        return false;
    }
    t->value = clampTo(*t, value);
    t->saved = true;
    bool stored = false;
    for (auto& [k, v] : file)
        if (k == key) v = t->value, stored = true;
    if (!stored) file.emplace_back(key, t->value);
    return save(error);
}

bool ScriptTune::setText(const std::string& key, const std::string& value, std::string* error) {
    Tunable* t = find(key);
    if (!t || t->kind != Tunable::Kind::Text) {
        if (error) *error = "no script declares a text game setting called '" + key + "'";
        return false;
    }
    t->text = allowedText(*t, value);
    t->saved = true;
    bool stored = false;
    for (auto& [k, v] : textFile)
        if (k == key) v = t->text, stored = true;
    if (!stored) textFile.emplace_back(key, t->text);
    return save(error);
}

bool ScriptTune::reset(const std::string& key, std::string* error) {
    Tunable* t = find(key);
    if (!t) {
        if (error) *error = "no script declares a game setting called '" + key + "'";
        return false;
    }
    t->value = t->fallback;
    t->text = t->fallbackText;
    t->saved = false;
    file.erase(std::remove_if(file.begin(), file.end(), [&](const auto& kv) { return kv.first == key; }), file.end());
    textFile.erase(std::remove_if(textFile.begin(), textFile.end(), [&](const auto& kv) { return kv.first == key; }), textFile.end());
    return save(error);
}

bool ScriptTune::save(std::string* error) const {
    if (folder.empty()) return true; // a test or a script run without a game folder: in memory only
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [k, v] : file) {
        bool flag = false;
        for (const Tunable& t : list)
            if (t.key == k) flag = t.kind == Tunable::Kind::Flag;
        if (flag) j[k] = v != 0.0;
        else if (v == std::floor(v) && std::abs(v) < 1e9) j[k] = static_cast<long long>(v);
        else j[k] = v;
    }
    for (const auto& [k, v] : textFile) j[k] = v;
    return datafile::saveFile(datafile::saveTarget(folder, "tuning"), j, error);
}

int loadTuneFile(ScriptTune& tune, const std::filesystem::path& folder, std::string* error) {
    tune.folder = folder;
    if (folder.empty() || !datafile::exists(folder, "tuning")) return 0;
    datafile::Loaded loaded;
    if (!datafile::load(folder, "tuning", loaded, error)) return -1;
    if (!loaded.data.is_object()) {
        if (error) *error = loaded.file.string() + ": expected { \"key\": value, ... }";
        return -1;
    }
    tune.file.clear();
    tune.textFile.clear();
    for (const auto& [k, v] : loaded.data.items()) {
        if (v.is_boolean()) tune.file.emplace_back(k, v.get<bool>() ? 1.0 : 0.0);
        else if (v.is_number()) tune.file.emplace_back(k, v.get<double>());
        else if (v.is_string()) tune.textFile.emplace_back(k, v.get<std::string>());
    }
    for (Tunable& t : tune.list) {
        if (t.kind == Tunable::Kind::Text) {
            const std::string* stored = fileText(tune, t.key);
            t.saved = stored != nullptr;
            t.text = stored ? allowedText(t, *stored) : t.fallbackText;
            continue;
        }
        const double* stored = fileValue(tune, t.key);
        t.saved = stored != nullptr;
        t.value = stored ? clampTo(t, *stored) : t.fallback;
    }
    return int(tune.file.size() + tune.textFile.size());
}

std::vector<ApiFunction> tuneApiFunctions() {
    using namespace api_type;
    return {
        fn("flag", "Game setting (on/off)",
           "An on/off setting of the game the editor shows as a tick box (Inspector, nothing picked): true or false, "
           "saved in tuning.json",
           { param("key", Text, "Key", "\"weapons.sword\""), param("default", Bool, "Default", "true"), param("label", Text, "Label", "\"Sword\""),
             param("hint", Text, "Hint", "\"The hero can use a sword\"") },
           param("on", Bool, "On?"), true),
        fn("number", "Game setting (number)",
           "A number setting of the game the editor shows as a slider between Low and High (Inspector, nothing picked), "
           "saved in tuning.json",
           { param("key", Text, "Key", "\"jump\""), param("default", Number, "Default", "11"), param("min", Number, "Low", "4"),
             param("max", Number, "High", "20"), param("label", Text, "Label", "\"Jump strength\""),
             param("hint", Text, "Hint", "\"How high the hero jumps\"") },
           param("value", Number, "Value"), true),
        fn("text", "Game setting (text)",
           "A text setting of the game (a model's file, a slot, a clip's name) the editor shows as a box to type in, or a pick "
           "list when choices are given (Inspector, nothing picked), saved in tuning.json",
           { param("key", Text, "Key", "\"tool.model\""), param("default", Text, "Default", "\"hammer.glb\""), param("label", Text, "Label", "\"Model\""),
             param("hint", Text, "Hint", "\"The file the tool is drawn with\""), param("choices", "table", "Choices", "") },
           param("value", Text, "Value"), true),
        fn("get", "", "A game setting's value by key (nil when no script declared it and tuning.json does not hold it)", {}),
    };
}

#if KHY_ENABLE_LUA

namespace {

std::string optText(lua_State* L, int index, const std::string& fallback) {
    return lua_type(L, index) == LUA_TSTRING ? std::string(lua_tostring(L, index)) : fallback;
}

} // namespace

void bindTune(ScriptVM& vm, ScriptTune& tune) {
    ScriptTune* t = &tune;
    ScriptVM* v = &vm;
    for (const ApiFunction& api : tuneApiFunctions()) {
        ScriptVM::Fn f;
        const std::string& n = api.name;
        if (n == "flag") {
            f = [t, v](lua_State* L) {
                Tunable d;
                d.source = v->currentSourceCopy();
                d.key = luaL_checkstring(L, 1);
                d.kind = Tunable::Kind::Flag;
                d.fallback = lua_isnoneornil(L, 2) ? 0.0 : (lua_toboolean(L, 2) ? 1.0 : 0.0);
                d.min = 0.0, d.max = 1.0;
                d.label = optText(L, 3, d.key);
                d.hint = optText(L, 4, "");
                lua_pushboolean(L, t->declare(std::move(d)).value != 0.0);
                return 1;
            };
        } else if (n == "number") {
            f = [t, v](lua_State* L) {
                Tunable d;
                d.source = v->currentSourceCopy();
                d.key = luaL_checkstring(L, 1);
                d.kind = Tunable::Kind::Number;
                d.fallback = luaL_checknumber(L, 2);
                d.min = luaL_optnumber(L, 3, std::min(0.0, d.fallback));
                d.max = luaL_optnumber(L, 4, std::max(1.0, d.fallback * 2.0));
                d.label = optText(L, 5, d.key);
                d.hint = optText(L, 6, "");
                lua_pushnumber(L, t->declare(std::move(d)).value);
                return 1;
            };
        } else if (n == "text") {
            f = [t, v](lua_State* L) {
                Tunable d;
                d.source = v->currentSourceCopy();
                d.key = luaL_checkstring(L, 1);
                d.kind = Tunable::Kind::Text;
                d.fallbackText = luaL_checkstring(L, 2);
                d.label = optText(L, 3, d.key);
                d.hint = optText(L, 4, "");
                if (lua_istable(L, 5)) {
                    const lua_Integer n = luaL_len(L, 5);
                    for (lua_Integer i = 1; i <= n; ++i) {
                        lua_rawgeti(L, 5, i);
                        if (lua_type(L, -1) == LUA_TSTRING) d.choices.emplace_back(lua_tostring(L, -1));
                        lua_pop(L, 1);
                    }
                    if (!d.choices.empty() && std::find(d.choices.begin(), d.choices.end(), d.fallbackText) == d.choices.end())
                        return luaL_error(L, "tune.text: the default '%s' is not one of the choices", d.fallbackText.c_str());
                }
                const std::string now = t->declare(std::move(d)).text;
                lua_pushlstring(L, now.data(), now.size());
                return 1;
            };
        } else if (n == "get") {
            f = [t](lua_State* L) {
                const std::string key = luaL_checkstring(L, 1);
                if (Tunable* d = t->find(key)) {
                    if (d->kind == Tunable::Kind::Text) lua_pushlstring(L, d->text.data(), d->text.size());
                    else if (d->kind == Tunable::Kind::Flag) lua_pushboolean(L, d->value != 0.0);
                    else lua_pushnumber(L, d->value);
                    return 1;
                }
                for (const auto& [k, v] : t->file)
                    if (k == key) {
                        lua_pushnumber(L, v);
                        return 1;
                    }
                for (const auto& [k, v] : t->textFile)
                    if (k == key) {
                        lua_pushlstring(L, v.data(), v.size());
                        return 1;
                    }
                lua_pushnil(L);
                return 1;
            };
        }
        if (f) vm.registerFunction(api, std::move(f));
    }
}

#endif

} // namespace khy
