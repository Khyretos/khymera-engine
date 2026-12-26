# khy/ClothEdits.h

ClothEdits: what the editor's Cloth panel changes about a game's cloth (docs/EDITOR.md "The Cloth panel"), kept next to the game's scripts in editor_cloth.json and used by the game whether the editor is open or not, as editor_animation.json is for clips (khy/AnimEdits.h).

- `struct ClothTune`: One cloth's tune: its fabric numbers and how strongly gravity and wind pull it.
- `ClothTune clothTuneOf(const ClothDesc& desc)`: A description's tune, and a tune laid over a description.
- `void applyClothTune(ClothDesc& desc, const ClothTune& tune)`: the tune's values into desc
- `struct ClothEdits`: The Cloth panel's saved tunes, one per named cloth (editor_cloth.json in the game's scripts folder).
- `static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir)`: Where the edits live for a game: <scriptsDir>/editor_cloth.json.
- `[[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr)`: load: a missing file is no edits and not an error.
- `[[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const`: 
- `std::string toJson() const`: 
- `[[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr)`: 
- `bool apply(ClothDesc& desc) const`: The edit for this description's name over it; false when there is none (or it has no name).
- `std::string clothTuneCpp(const ClothTune& tune, const std::string& desc = "")`: The tune as C++ a game can paste where it makes the cloth: only what differs from the fabric preset of the same name (clothFabric()), and from ClothDesc's defaults. `desc` is the variable's name ("d").
