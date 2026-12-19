#pragma once

// data.* for Lua (khy/GameData.h, docs/api/lua/data.yaml): a game's structured content from its data/ files.
//
//   local B = assert(data.load("balance"))  -- data/balance.json as a table (the same table on every call), or nil, why
//   for _, t in ipairs(B.tools) do ... end
//   hook.Add("DataChanged", "me", function(name) if name == "balance" then rebuild() end end)
//
// When a loaded file changes on disk (the editor's Data panel, a text editor, a merge), its table is updated in
// place, so code that kept the table, or a table inside it, reads the new values; then DataChanged(name) runs.
// Keys starting with "//" are notes for people: never in the tables, and data.save keeps them in the file.

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

struct lua_State;

namespace khy {

class GameData;
class ScriptVM;

// The Lua side of a game's data files.
class ScriptGameData {
public:
    /// Over `store`, which must outlive this.
    explicit ScriptGameData(GameData& store) : m_store(store) {}
    ScriptGameData(const ScriptGameData&) = delete;
    ScriptGameData& operator=(const ScriptGameData&) = delete;

    // Adds data.load, data.save, data.list and data.exists to `vm`, which must outlive this.
    void bind(ScriptVM& vm);
    // Files that changed on disk: their tables take the new contents, then DataChanged(name) runs for each.
    // Returns the names it updated.
    std::vector<std::string> sync();
    // A new round (every script loads again): the tables are let go, so data.load reads the files afresh.
    void forget();
    // Every file sync() read again, with its contents as data.load gives them (likes filled), table or not: the game
    // settings that live in data files (tune.data) take the new values.
    std::function<void(const std::string& name, const nlohmann::json& doc)> onFile;

    // JSON <-> Lua as data.* does it ({"x","y","z"} numbers only <-> Vec; [..] <-> a list; {..} <-> a table; "//"
    // notes left out): ScriptVM::pushJson with Vecs.
    static void push(lua_State* L, const nlohmann::json& j);
    /// The Lua value at `index` as data.save writes it (a Vec as {"x","y","z"}, functions left out).
    static nlohmann::json toJson(lua_State* L, int index);
    // Makes the table at `index` hold `j` (an object or array), changing it in place: tables inside it that stay
    // tables are updated in place too, keys `j` lacks go.
    static void apply(lua_State* L, int index, const nlohmann::json& j);

private:
    GameData& m_store;
    ScriptVM* m_vm = nullptr;
    std::map<std::string, int> m_refs; // name -> registry ref of its table
};

} // namespace khy
