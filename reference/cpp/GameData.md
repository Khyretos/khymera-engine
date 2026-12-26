# khy/GameData.h

Game data (docs/api/lua/data.yaml): a game's structured content kept in files, not in its code (Kees 19 Dec 2026: "level content in level files, everything editable in the editor"). A game's tools, vehicles, prices, signs and the like live in <game>/data/<name>.json (or .yml): scripts read them with data.load and keep only behaviour; the editor shows and edits the same files; a change on disk reaches the running game at once (ScriptModule's file watch).

- `class GameData`: The data files of one game folder: reading, writing, listing and noticing changes. No Lua here (ScriptGameData binds data.* over it) so the editor and tests use it directly.
- `void setFolder(const std::filesystem::path& folder)`: The game's (or open project's) folder; its data/ folder holds the files. "" = no files (in memory only).
- `const std::filesystem::path& folder() const`: / The folder setFolder gave.
- `std::filesystem::path dataFolder() const`: / <folder>/data, where the files are ("" when there is no folder).
- `static bool validName(const std::string& name)`: A data name: letters, digits, _ and -, in parts split by / ("balance", "kd/tools"); never "..", never empty.
- `std::filesystem::path fileOf(const std::string& name) const`: The file a name reads from (.json, .yml or .yaml: the one datafile::load would use), "" when there is none.
- `bool exists(const std::string& name) const`: / True when the name has a file (fileOf is not "").
- `[[nodiscard]] bool load(const std::string& name, nlohmann::json& out, std::string* error = nullptr)`: Reads a data file; false with `error` when it is missing or not valid. Notes its time, for changed().
- `[[nodiscard]] bool save(const std::string& name, const nlohmann::json& data, std::string* error = nullptr)`: Writes a data file (where load would read it; data/<name>.json when new) and notes its time, so the writer's own save is not reported back by changed().
- `[[nodiscard]] bool set(const std::string& name, const std::string& pointer, const nlohmann::json& value, std::string* error = nullptr)`: The editor: one value, by JSON pointer ("/tools/2/price"), written to the file. Its time is NOT noted: changed() reports it, so the running game takes it in like any other edit on disk.
- `std::vector<std::string> list() const`: Every data file's name, sorted ("balance", "kd/tools"); schema files and dot folders are left out.
- `std::vector<std::string> changed()`: The names loaded so far whose file was written since (by hand, the editor, another tool); notes the new times.
- `std::vector<std::string> loaded() const`: The names loaded so far.
- `static void fillLikes(nlohmann::json& doc)`: "like" (docs/api/lua/data.yaml): in a list of tables, or a table of tables, an entry {"like": "claw", ...} takes every field it does not set itself from its sibling called "claw" (its "id", else its "name"; in a table of tables its key). Tables inside are merged the same way, field by field; lists and Vecs are taken whole. A like of a like works; a like with no such sibling, or a loop, leaves the entry as written. "id", "like" and "//" notes are never copied. data.load and the editor's Game data panel show entries filled; the file keeps only what differs.
- `static void dropLikes(nlohmann::json& doc)`: Before a save, the other way: every field a like entry holds with the same value as its sibling's goes, so the file keeps only what differs (fillLikes of the result gives `doc` back).
- `static bool likesOn()`: False when KHY_OPTION_DATA_LIKE=off: data.load, data.save and the editor leave "like" alone (a plain field).
