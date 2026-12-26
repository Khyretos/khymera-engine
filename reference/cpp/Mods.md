# khy/Mods.h

The game's packs (ENG-G14, docs/MODDING.md "In a game"): what is in its mods/ and dlc/ folders, the player's choices (mods.json next to them) and what mounts. ScriptModule runs the mounted packs' scripts; the game shell's Mods page lists them and turns them on and off.

- `struct Mods`: The game's packs (ENG-G14, docs/MODDING.md "In a game"): what is in its mods/ and dlc/ folders, the player's choices (mods.json next to them) and what mounts. ScriptModule runs the mounted packs' scripts; the game shell's Mods page lists them and turns them on and off.
- `void scan(const std::filesystem::path& gameFolder)`: Looks in `folder`/mods and `folder`/dlc and reads mods.json.
- `void resolve()`: Works the plan out again (after a change to the list).
- `[[nodiscard]] bool save(std::string* error = nullptr) const`: Writes mods.json.
- `std::string whyNot(const std::string& id) const`: Why a pack isn't mounted ("" when it is).
- `[[nodiscard]] bool mounted(const std::string& id) const`: the pack is in the load order
- `std::filesystem::path packFile(const std::string& dataPath) const`: A data file ("scripts/game.lua", any case) from the highest mounted pack that has it, else empty.
