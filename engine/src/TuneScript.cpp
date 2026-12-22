#include "khy/TuneScript.h"
#include "khy/LuaAux.h"

#include "khy/DataFile.h"
#include "khy/GameData.h"
#include "khy/Log.h"

#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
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

// tune.data: a setting's value as its data file keeps it (a flag true/false, a number whole when it was, words).
nlohmann::json dataValue(const Tunable& t) {
    if (t.kind == Tunable::Kind::Text) return t.text;
    if (t.kind == Tunable::Kind::Flag) return t.value != 0.0;
    if (t.dataWhole && t.value == std::floor(t.value) && std::abs(t.value) < 9e15) return static_cast<long long>(t.value);
    return t.value;
}

bool writeData(const ScriptTune& tune, const Tunable& t, std::string* error) {
    if (!tune.data) {
        if (error) *error = "no game data files";
        return false;
    }
    return tune.data->set(t.dataName, t.dataPointer, dataValue(t), error); // (not noted: the game's watch takes it in)
}

} // namespace

void ScriptTune::fromData(const std::string& name, const nlohmann::json& doc) {
    for (Tunable& t : list) {
        if (t.dataName != name) continue;
        const nlohmann::json::json_pointer p(t.dataPointer);
        if (!doc.contains(p)) continue; // gone from the file: keeps what it showed
        const nlohmann::json& v = doc.at(p);
        if (t.kind == Tunable::Kind::Text && v.is_string()) t.text = v.get<std::string>();
        else if (t.kind == Tunable::Kind::Flag && v.is_boolean()) t.value = v.get<bool>() ? 1.0 : 0.0;
        else if (t.kind == Tunable::Kind::Number && v.is_number()) t.value = v.get<double>();
    }
}

Tunable* ScriptTune::find(const std::string& key) {
    for (Tunable& t : list)
        if (t.key == key) return &t;
    return nullptr;
}

Tunable& ScriptTune::declare(Tunable t) {
    if (t.kind == Tunable::Kind::Number && t.min > t.max) std::swap(t.min, t.max);
    if (!t.dataName.empty()) {
        // tune.data: the value is the file's (given in t), never tuning.json's, never "saved".
        t.saved = false;
        if (Tunable* old = find(t.key)) {
            if (t.source.empty()) t.source = old->source;
            *old = std::move(t);
            return *old;
        }
        list.push_back(std::move(t));
        return list.back();
    }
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
        *old = std::move(t);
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
    if (!t->dataName.empty()) {
        t->value = t->kind == Tunable::Kind::Flag ? (value != 0.0 ? 1.0 : 0.0) : (std::isfinite(value) ? value : t->value);
        return writeData(*this, *t, error); // data.load's table takes it when the watch sees the file (no `changed`)
    }
    t->value = clampTo(*t, value);
    t->saved = true;
    bool stored = false;
    for (auto& [k, v] : file)
        if (k == key) { v = t->value; stored = true; }
    if (!stored) file.emplace_back(key, t->value);
    if (changed) changed(*t);
    return save(error);
}

bool ScriptTune::setText(const std::string& key, const std::string& value, std::string* error) {
    Tunable* t = find(key);
    if (!t || t->kind != Tunable::Kind::Text) {
        if (error) *error = "no script declares a text game setting called '" + key + "'";
        return false;
    }
    if (!t->dataName.empty()) {
        t->text = value;
        return writeData(*this, *t, error);
    }
    t->text = allowedText(*t, value);
    t->saved = true;
    bool stored = false;
    for (auto& [k, v] : textFile)
        if (k == key) { v = t->text; stored = true; }
    if (!stored) textFile.emplace_back(key, t->text);
    return save(error);
}

bool ScriptTune::reset(const std::string& key, std::string* error) {
    Tunable* t = find(key);
    if (!t) {
        if (error) *error = "no script declares a game setting called '" + key + "'";
        return false;
    }
    if (!t->dataName.empty()) return true; // its default is the file's value: nothing to go back to
    t->value = t->fallback;
    t->text = t->fallbackText;
    t->saved = false;
    file.erase(std::remove_if(file.begin(), file.end(), [&](const auto& kv) { return kv.first == key; }), file.end());
    textFile.erase(std::remove_if(textFile.begin(), textFile.end(), [&](const auto& kv) { return kv.first == key; }), textFile.end());
    if (changed && t->kind != Tunable::Kind::Text) changed(*t);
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
        fn("table", "Game settings (a whole table)",
           "Every number and true/false in a table (and the tables in it) becomes a game setting \"<key>.<path>\" the editor "
           "shows (slider 0 to 4 times the value, or a tick box); the table gets the saved values now and each change at once. "
           "Call it once, where the table is made",
           { param("key", Text, "Key", "\"balance\""), param("table", "table", "Table", ""), param("label", Text, "Label", "\"Balance\"") },
           param("table", "table", "Table")),
        fn("data", "Game settings (from a data file)",
           "Every number, true/false and text in a data file (data/<name>.json, from a JSON pointer down) becomes a game "
           "setting \"<key>.<path>\" whose value lives in that file: a change is written there, so the file, data.load's "
           "table and Game data always agree. A value tuning.json still holds for such a key is moved into the file once",
           { param("key", Text, "Key", "\"carry\""), param("name", Text, "Data file", "\"balance\""),
             param("pointer", Text, "From", "\"/carry\""), param("label", Text, "Label", "\"Carry\"") },
           param("count", Number, "Settings")),
    };
}

#if KHY_ENABLE_LUA

namespace {

std::string optText(lua_State* L, int index, const std::string& fallback) {
    return lua_type(L, index) == LUA_TSTRING ? std::string(lua_tostring(L, index)) : fallback;
}

// tune.table's link from a setting back to the Lua table field it came from (KD/CB editor-first audit, Kees 2026-12-06:
// every tunable editable in the editor, the game's whole balance table included).
struct TableField {
    int table = LUA_NOREF; // a registry reference to the table holding the field
    std::string name;      // its name, or empty for an array slot
    lua_Integer index = 0; // its array slot
};
struct BoundTables {
    lua_State* L = nullptr;
    std::vector<std::pair<std::string, TableField>> fields; // by setting key
    std::vector<std::pair<std::string, int>> refs;          // every table reference, by the tune.table key that made it
    // No unref when it goes: the VM closes its Lua state (and every reference with it) before it drops its functions.
    void forget(const std::string& prefix) {
        fields.erase(std::remove_if(fields.begin(), fields.end(), [&](const auto& f) { return f.first.rfind(prefix + ".", 0) == 0; }), fields.end());
        for (const auto& [p, ref] : refs)
            if (p == prefix) luaL_unref(L, LUA_REGISTRYINDEX, ref);
        refs.erase(std::remove_if(refs.begin(), refs.end(), [&](const auto& r) { return r.first == prefix; }), refs.end());
    }
    void write(const Tunable& t) const {
        for (const auto& [key, f] : fields) {
            if (key != t.key) continue;
            lua_rawgeti(L, LUA_REGISTRYINDEX, f.table);
            if (t.kind == Tunable::Kind::Flag) lua_pushboolean(L, t.value != 0.0);
            else if (t.value == std::floor(t.value) && std::abs(t.value) < 9e15) lua_pushinteger(L, static_cast<lua_Integer>(t.value));
            else lua_pushnumber(L, t.value);
            if (f.name.empty()) lua_rawseti(L, -2, f.index);
            else lua_setfield(L, -2, f.name.c_str());
            lua_pop(L, 1);
        }
    }
};

// A number's slider: 0 to 4 times it (its sign kept), 0 to 1 for a 0.
void tableRange(double v, double& lo, double& hi) {
    if (v > 0.0) { lo = 0.0; hi = v * 4.0; }
    else if (v < 0.0) { lo = v * 4.0; hi = 0.0; }
    else { lo = 0.0; hi = 1.0; }
}

// "~" and "/" in a key as a JSON pointer writes them.
std::string pointerPart(const std::string& key) {
    std::string out;
    for (char c : key) {
        if (c == '~') out += "~0";
        else if (c == '/') out += "~1";
        else out += c;
    }
    return out;
}

// tune.data(key, name [, pointer [, label]]) -> count | nil, why
int tuneData(lua_State* L, ScriptTune& tune, const std::string& source) {
    const std::string prefix = luaL_checkstring(L, 1);
    const std::string name = luaL_checkstring(L, 2);
    const std::string from = optText(L, 3, "");
    const std::string label = optText(L, 4, prefix);
    auto fail = [L](const std::string& why) {
        lua_pushnil(L);
        lua_pushlstring(L, why.data(), why.size());
        return 2;
    };
    if (const char* off = std::getenv("KHY_OPTION_TUNE_DATA"); off && std::string(off) == "off") return fail("KHY_OPTION_TUNE_DATA=off");
    if (!tune.data) return fail("no game data files");
    if (!GameData::validName(name)) return fail("'" + name + "' is not a data name");
    // Read without noting the file's time when data.load already watches it (a change the game has not taken in yet
    // must stay a change); else through the store, so its watch reports later edits (ScriptModule -> fromData).
    nlohmann::json raw;
    std::string why;
    const std::vector<std::string> watched = tune.data->loaded();
    const bool seen = std::find(watched.begin(), watched.end(), name) != watched.end();
    if (seen ? !datafile::loadFile(tune.data->fileOf(name), raw, &why) : !tune.data->load(name, raw, &why))
        return fail(why.empty() ? "data/" + name + " can't be read" : why);
    nlohmann::json doc = raw;
    if (GameData::likesOn()) GameData::fillLikes(doc);
    nlohmann::json::json_pointer at;
    try {
        at = nlohmann::json::json_pointer(from);
    } catch (const std::exception& e) {
        return fail(std::string("'") + from + "' is not a JSON pointer: " + e.what());
    }
    if (!doc.contains(at)) return fail("data/" + name + " has nothing at " + from);

    int count = 0, moved = 0;
    bool dropped = false; // keys left tuning.json
    // A value: a setting. Tuned in tuning.json before its table moved to the file, that value wins once: it goes into
    // the file and leaves tuning.json.
    auto leaf = [&](const std::string& key, const std::string& rowLabel, const std::string& pointer, const nlohmann::json& value,
                    const std::string& note) {
        Tunable d;
        d.source = source;
        d.key = key;
        d.label = rowLabel;
        std::replace(d.label.begin(), d.label.end(), '_', ' ');
        d.dataName = name;
        d.dataPointer = pointer;
        d.hint = (note.empty() ? std::string() : note + " ") + "In " + label + " (data/" + name + ".json at " + pointer + ").";
        if (value.is_boolean()) {
            d.kind = Tunable::Kind::Flag;
            d.value = d.fallback = value.get<bool>() ? 1.0 : 0.0;
        } else if (value.is_number()) {
            d.kind = Tunable::Kind::Number;
            d.value = d.fallback = value.get<double>();
            d.dataWhole = value.is_number_integer();
            tableRange(d.fallback, d.min, d.max);
        } else {
            d.kind = Tunable::Kind::Text;
            d.text = d.fallbackText = value.get<std::string>();
        }
        if (d.kind == Tunable::Kind::Text) {
            if (const std::string* old = fileText(tune, key)) {
                if (*old != d.text) {
                    d.text = *old;
                    raw[nlohmann::json::json_pointer(pointer)] = d.text;
                    ++moved;
                }
                tune.textFile.erase(std::remove_if(tune.textFile.begin(), tune.textFile.end(), [&](const auto& kv) { return kv.first == key; }),
                                    tune.textFile.end());
                dropped = true;
            }
        } else if (const double* old = fileValue(tune, key)) {
            if (*old != d.value) {
                d.value = d.kind == Tunable::Kind::Flag ? (*old != 0.0 ? 1.0 : 0.0) : *old;
                raw[nlohmann::json::json_pointer(pointer)] = dataValue(d);
                ++moved;
            }
            tune.file.erase(std::remove_if(tune.file.begin(), tune.file.end(), [&](const auto& kv) { return kv.first == key; }), tune.file.end());
            dropped = true;
        }
        tune.declare(std::move(d));
        ++count;
    };
    // Depth first; object keys A to Z (the file's own order once saved); a list item by its "id" or "name" (dots as _),
    // else its place from 1, as tune.table names them.
    std::function<void(const nlohmann::json&, const std::string&, const std::string&, int)> walk =
        [&](const nlohmann::json& node, const std::string& key, const std::string& pointer, int depth) {
            if (depth > 8) return;
            auto visit = [&](const nlohmann::json& val, const std::string& sub, const std::string& rowLabel, const std::string& ptr,
                             const std::string& note) {
                if (val.is_object() || val.is_array()) walk(val, sub, ptr, depth + 1);
                else if (val.is_boolean() || val.is_number() || val.is_string()) leaf(sub, rowLabel, ptr, val, note);
            };
            if (node.is_object()) {
                for (const auto& [k, val] : node.items()) {
                    if (k.rfind("//", 0) == 0 || k == "id") continue; // a note for people; what others call the entry by
                    const auto n = node.find("// " + k);
                    visit(val, key + "." + k, k, pointer + "/" + pointerPart(k), n != node.end() && n->is_string() ? n->get<std::string>() : std::string());
                }
            } else if (node.is_array()) {
                for (size_t i = 0; i < node.size(); ++i) {
                    const nlohmann::json& val = node[i];
                    std::string item = std::to_string(i + 1);
                    if (val.is_object())
                        for (const char* field : { "id", "name" })
                            if (const auto it = val.find(field); it != val.end() && it->is_string()) {
                                item = it->get<std::string>();
                                break;
                            }
                    std::replace(item.begin(), item.end(), '.', '_');
                    visit(val, key + "." + item, item, pointer + "/" + std::to_string(i), std::string());
                }
            }
        };
    walk(doc.at(at), prefix, from, 0);
    std::string err;
    if (moved > 0) {
        if (!datafile::saveFile(tune.data->fileOf(name), raw, &err)) return fail("moving " + std::to_string(moved) + " tuned value(s) into data/" + name + ": " + err);
        log::get("Scripts")->info("tune.data: {} value(s) tuned in tuning.json moved into data/{}.json ({})", moved, name, prefix);
    }
    if (dropped && !tune.save(&err)) log::get("Scripts")->warn("tune.data: tuning.json not saved: {}", err);
    lua_pushinteger(L, count);
    return 1;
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
                d.min = 0.0; d.max = 1.0;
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
                    const lua_Integer nHere = luaL_len(L, 5);
                    for (lua_Integer i = 1; i <= nHere; ++i) {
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
        } else if (n == "table") {
            auto bound = std::make_shared<BoundTables>();
            bound->L = vm.state();
            std::weak_ptr<BoundTables> weak = bound;
            t->changed = [weak](const Tunable& d) {
                if (auto b = weak.lock()) b->write(d);
            };
            f = [t, v, bound](lua_State* L) {
                const std::string prefix = luaL_checkstring(L, 1);
                luaL_checktype(L, 2, LUA_TTABLE);
                const std::string label = optText(L, 3, prefix);
                const std::string source = v->currentSourceCopy();
                bound->forget(prefix); // a reload makes the table again
                std::vector<const void*> seen;
                // Depth first, keys sorted (pairs has no order) so the editor lists them the same each run.
                std::function<void(int, const std::string&, int)> walk = [&](int at, const std::string& path, int depth) {
                    if (depth > 8) return;
                    const void* id = lua_topointer(L, at);
                    if (std::find(seen.begin(), seen.end(), id) != seen.end()) return;
                    seen.push_back(id);
                    lua_pushvalue(L, at);
                    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
                    bound->refs.emplace_back(prefix, ref);
                    struct Key {
                        std::string name;
                        lua_Integer index = 0;
                    };
                    std::vector<Key> keys;
                    lua_pushnil(L);
                    while (lua_next(L, at) != 0) {
                        if (lua_type(L, -2) == LUA_TSTRING) keys.push_back({ lua_tostring(L, -2), 0 });
                        else if (lua_isinteger(L, -2)) keys.push_back({ {}, lua_tointeger(L, -2) });
                        lua_pop(L, 1);
                    }
                    std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) {
                        return a.name.empty() != b.name.empty() ? a.name.empty() : (a.name.empty() ? a.index < b.index : a.name < b.name);
                    });
                    for (const Key& k : keys) {
                        if (k.name.empty()) lua_rawgeti(L, at, k.index);
                        else lua_getfield(L, at, k.name.c_str());
                        std::string name = k.name.empty() ? std::to_string(k.index) : k.name;
                        const int type = lua_type(L, -1);
                        // A list of things with an id or a name (KD's tools): "balance.tools.claw", not "balance.tools.1",
                        // so a key stays with its tool when the list is reordered, and the group reads as the tool.
                        if (k.name.empty() && type == LUA_TTABLE) {
                            for (const char* field : { "id", "name" }) {
                                lua_getfield(L, -1, field);
                                const bool words = lua_type(L, -1) == LUA_TSTRING;
                                if (words) name = lua_tostring(L, -1);
                                lua_pop(L, 1);
                                if (words) break;
                            }
                            std::replace(name.begin(), name.end(), '.', '_');
                        }
                        const std::string key = path + "." + name;
                        if (type == LUA_TTABLE) {
                            walk(lua_gettop(L), key, depth + 1);
                        } else if (type == LUA_TNUMBER || type == LUA_TBOOLEAN) {
                            Tunable d;
                            d.source = source;
                            d.key = key;
                            d.label = name;
                            std::replace(d.label.begin(), d.label.end(), '_', ' ');
                            d.hint = "In " + label + " (" + key.substr(prefix.size() + 1) + ").";
                            if (type == LUA_TBOOLEAN) {
                                d.kind = Tunable::Kind::Flag;
                                d.fallback = lua_toboolean(L, -1) ? 1.0 : 0.0;
                            } else {
                                d.kind = Tunable::Kind::Number;
                                d.fallback = lua_tonumber(L, -1);
                                tableRange(d.fallback, d.min, d.max);
                            }
                            bound->fields.emplace_back(key, TableField{ ref, k.name, k.index });
                            bound->write(t->declare(std::move(d)));
                        }
                        lua_pop(L, 1);
                    }
                };
                walk(2, prefix, 0);
                lua_pushvalue(L, 2);
                return 1;
            };
        } else if (n == "data") {
            f = [t, v](lua_State* L) { return tuneData(L, *t, v->currentSourceCopy()); };
        } else if (n == "get") {
            f = [t](lua_State* L) {
                const std::string key = luaL_checkstring(L, 1);
                if (Tunable* d = t->find(key)) {
                    if (d->kind == Tunable::Kind::Text) lua_pushlstring(L, d->text.data(), d->text.size());
                    else if (d->kind == Tunable::Kind::Flag) lua_pushboolean(L, d->value != 0.0);
                    else lua_pushnumber(L, d->value);
                    return 1;
                }
                for (const auto& [k, vHere] : t->file)
                    if (k == key) {
                        lua_pushnumber(L, vHere);
                        return 1;
                    }
                for (const auto& [k, vHere] : t->textFile)
                    if (k == key) {
                        lua_pushlstring(L, vHere.data(), vHere.size());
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
