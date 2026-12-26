# khy/TuneScript.h

Game settings a script declares and the editor shows as tick boxes and sliders (docs/SCRIPTING.md "Game settings", gap G6 in docs/lessons/EDITOR-GAPS.md: "give the player a sword, a bow and jump-on-an-enemy" without code).

- `struct Tunable`: The values live in the game's tuning.json (or .yml), next to game.json; a key it does not hold has its default. The script asks where it uses the value (every frame is fine), so a change in the editor shows at once, with no reload.
- `enum class Kind`: What a tunable holds: an on/off flag, a number or a text.
- `struct ScriptTune`: The game settings scripts declared (tune.flag, tune.number) and their values, kept in tuning.json.
- `Tunable* find(const std::string& key)`: The setting with that key, or nullptr.
- `Tunable& declare(Tunable t)`: Declares (or updates the label, range and default of) a setting and returns it with its current value.
- `bool set(const std::string& key, double value, std::string* error = nullptr)`: Sets a value (clamped to a number's range) and saves tuning.json; false with `error` when the file can't be written.
- `bool setText(const std::string& key, const std::string& value, std::string* error = nullptr)`: Sets a text setting's words (one of its choices when it has them) and saves tuning.json.
- `bool reset(const std::string& key, std::string* error = nullptr)`: Back to the script's default: the key leaves tuning.json.
- `[[nodiscard]] bool save(std::string* error = nullptr) const`: 
- `std::function<void(const Tunable&)> changed`: Called after set() and reset() change a number or flag (tune.table writes the value back into its Lua table).
- `void fromData(const std::string& name, const nlohmann::json& doc)`: A data file changed on disk (the editor's Game data, a text editor): the settings that live in it take its values. `doc` is the file as data.load gives it (likes filled).
- `int loadTuneFile(ScriptTune& tune, const std::filesystem::path& folder, std::string* error = nullptr)`: Reads <folder>/tuning.json (or .yml): 0 when there is none, -1 with `error` when it can't be read, else how many values.
- `std::vector<ApiFunction> tuneApiFunctions()`: The tune functions scripts can call.
- `void bindTune(ScriptVM& vm, ScriptTune& tune)`: Binds tune.* on `vm` over `tune`, which must outlive it.
