#pragma once

#include "khy/LuaApi.h"

#include <nlohmann/json_fwd.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class GameData;
class ScriptVM;

// Game settings a script declares and the editor shows as tick boxes and sliders (docs/SCRIPTING.md "Game settings",
// gap G6 in docs/lessons/EDITOR-GAPS.md: "give the player a sword, a bow and jump-on-an-enemy" without code).
//
//   tune.flag(key, default, label, hint) -> true/false      "weapons.sword", true, "Sword", "The hero can use a sword"
//   tune.number(key, default, min, max, label, hint) -> n   "jump", 11, 4, 20, "Jump strength", "How high a jump goes"
//   tune.text(key, default, label, hint, choices) -> s  "tool.model", "hammer.glb", "Model", ..., {"a", "b"} (a pick list)
//   tune.get(key) -> the value, or nil when nothing declared or saved it
//   tune.table(key, t, label) -> t  every number and true/false in table t (and the tables in it) a setting
//                                    "<key>.<path>", its value written back into t now and whenever the editor changes it
//   tune.data(key, name, pointer, label) -> n  every number, true/false and text in data/<name>.json (from `pointer`
//                                    down) a setting "<key>.<path>" whose value LIVES IN THAT FILE: a change is written
//                                    there (data.load's table takes it, Game data shows it), never into tuning.json, so
//                                    the file and Game settings can't disagree. A value tuning.json still holds for such a
//                                    key (tuned before the table moved to a data file) is moved into the file once.
//
// The values live in the game's tuning.json (or .yml), next to game.json; a key it does not hold has its default. The
// script asks where it uses the value (every frame is fine), so a change in the editor shows at once, with no reload.
struct Tunable {
    // What a tunable holds: an on/off flag, a number or a text.
    enum class Kind { Flag, Number, Text };
    std::string key;
    Kind kind = Kind::Flag;
    std::string label, hint;
    double fallback = 0.0; // the default the script gave (a flag: 1 or 0)
    double min = 0.0, max = 1.0;
    double value = 0.0;    // what the game uses now
    bool saved = false;    // the value came from tuning.json (else it is the default)
    std::string source;    // the script that declared it (its path): the editor shows it on that script's Inspector too (G140)
    // Text (tune.text, KD 2026-12-06: a tool's model, its holster slot, a clip's name): the words, the default, and the
    // choices when the editor offers a pick list instead of a box to type in.
    std::string text, fallbackText;
    std::vector<std::string> choices;
    // tune.data (19 Dec 2026): the value lives in a data file, not in tuning.json. Never "saved" (no reset arrow: the
    // file is where its default is too).
    std::string dataName;    // the data file ("balance" for data/balance.json); "" = tuning.json
    std::string dataPointer; // its place in that file ("/carry/hang/x")
    bool dataWhole = false;  // the file held a whole number there: it is written back as one
};

// The game settings scripts declared (tune.flag, tune.number) and their values, kept in tuning.json.
struct ScriptTune {
    std::filesystem::path folder; // where tuning.json is read from and saved to ("" : nowhere, values stay in memory)
    std::vector<Tunable> list;    // in the order the scripts declared them
    std::vector<std::pair<std::string, double>> file; // what tuning.json held, by key (also keys no script declares yet)
    std::vector<std::pair<std::string, std::string>> textFile; // the same for words (tune.text)

    // The setting with that key, or nullptr.
    Tunable* find(const std::string& key);
    // Declares (or updates the label, range and default of) a setting and returns it with its current value.
    Tunable& declare(Tunable t);
    // Sets a value (clamped to a number's range) and saves tuning.json; false with `error` when the file can't be written.
    bool set(const std::string& key, double value, std::string* error = nullptr);
    // Sets a text setting's words (one of its choices when it has them) and saves tuning.json.
    bool setText(const std::string& key, const std::string& value, std::string* error = nullptr);
    // Back to the script's default: the key leaves tuning.json.
    bool reset(const std::string& key, std::string* error = nullptr);
    [[nodiscard]] bool save(std::string* error = nullptr) const;
    // Called after set() and reset() change a number or flag (tune.table writes the value back into its Lua table).
    std::function<void(const Tunable&)> changed;

    // tune.data: the game's data files (ScriptModule's; nullptr: tune.data says there are none).
    GameData* data = nullptr;
    // A data file changed on disk (the editor's Game data, a text editor): the settings that live in it take its values.
    // `doc` is the file as data.load gives it (likes filled).
    void fromData(const std::string& name, const nlohmann::json& doc);
};

// Reads <folder>/tuning.json (or .yml): 0 when there is none, -1 with `error` when it can't be read, else how many values.
int loadTuneFile(ScriptTune& tune, const std::filesystem::path& folder, std::string* error = nullptr);

// The tune functions scripts can call.
std::vector<ApiFunction> tuneApiFunctions();

#if KHY_ENABLE_LUA
// Binds tune.* on `vm` over `tune`, which must outlive it.
void bindTune(ScriptVM& vm, ScriptTune& tune);
#endif

} // namespace khy
