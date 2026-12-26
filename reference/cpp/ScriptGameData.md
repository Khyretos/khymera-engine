# khy/ScriptGameData.h

data.* for Lua (khy/GameData.h, docs/api/lua/data.yaml): a game's structured content from its data/ files.

- `class ScriptGameData`: The Lua side of a game's data files.
- `void bind(ScriptVM& vm)`: Adds data.load, data.save, data.list and data.exists to `vm`, which must outlive this.
- `std::vector<std::string> sync()`: Files that changed on disk: their tables take the new contents, then DataChanged(name) runs for each. Returns the names it updated.
- `void forget()`: A new round (every script loads again): the tables are let go, so data.load reads the files afresh.
- `std::function<void(const std::string& name, const nlohmann::json& doc)> onFile`: Every file sync() read again, with its contents as data.load gives them (likes filled), table or not: the game settings that live in data files (tune.data) take the new values.
- `static void push(lua_State* L, const nlohmann::json& j)`: JSON <-> Lua as data.* does it ({"x","y","z"} numbers only <-> Vec; [..] <-> a list; {..} <-> a table; "//" notes left out): ScriptVM::pushJson with Vecs.
- `static nlohmann::json toJson(lua_State* L, int index)`: / The Lua value at `index` as data.save writes it (a Vec as {"x","y","z"}, functions left out).
- `static void apply(lua_State* L, int index, const nlohmann::json& j)`: Makes the table at `index` hold `j` (an object or array), changing it in place: tables inside it that stay tables are updated in place too, keys `j` lacks go.
