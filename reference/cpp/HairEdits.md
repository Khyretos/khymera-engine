# khy/HairEdits.h

HairEdits: what the editor's Hair panel changes about a game's hair (docs/EDITOR.md "The Hair panel"), kept next to the game's scripts in editor_hair.json and used by the game whether the editor is open or not, as editor_cloth.json is for cloth (khy/ClothEdits.h).

- `struct HairTune`: One head of hair's tune: how stiff, soft and heavy its strands are, and how the wind takes them.
- `HairTune hairTuneOf(const HairDesc& desc)`: A description's tune, and a tune laid over a description.
- `void applyHairTune(HairDesc& desc, const HairTune& tune)`: (see hairTuneOf)
- `struct HairEdits`: The Hair panel's saved tunes, one per named hair (editor_hair.json in the project folder).
- `static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir)`: Where the edits live for a game folder: <folder>/editor_hair.json.
- `[[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr)`: load: a missing file is no edits and not an error.
- `[[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const`: Writes the file (false and why when it can't).
- `std::string toJson() const`: the file's text
- `[[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr)`: Reads the file's text; false and why for a damaged one.
- `bool apply(HairDesc& desc) const`: The edit for this description's name over it; false when there is none (or it has no name).
- `std::string hairTuneCpp(const HairTune& tune, const std::string& desc = "")`: The tune as C++ a game can paste where it makes the hair: only what differs from HairStyle's defaults. `desc` is the variable's name ("d").
