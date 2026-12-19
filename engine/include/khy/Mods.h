#pragma once

#include "khy/ContentPacks.h"

#include <filesystem>
#include <string>
#include <vector>

namespace khy {

// The game's packs (ENG-G14, docs/MODDING.md "In a game"): what is in its
// mods/ and dlc/ folders, the player's choices (mods.json next to them) and
// what mounts. ScriptModule runs the mounted packs' scripts; the game
// shell's Mods page lists them and turns them on and off.
struct Mods {
    std::filesystem::path folder;            // the game's folder: mods/, dlc/ and mods.json live here
    std::vector<packs::PackManifest> found;  // every pack seen
    std::vector<packs::Problem> problems;    // broken pack.json files and the like
    packs::ModList list;                     // the player's choices
    packs::ResolveOptions options;
    packs::MountPlan plan;                   // what mounts, in order, and what doesn't and why
    packs::Mount packFiles;                  // the mounted packs' files, layered (no base data)

    // Looks in `folder`/mods and `folder`/dlc and reads mods.json.
    void scan(const std::filesystem::path& gameFolder);
    // Works the plan out again (after a change to the list).
    void resolve();
    // Writes mods.json.
    [[nodiscard]] bool save(std::string* error = nullptr) const;
    // Why a pack isn't mounted ("" when it is).
    std::string whyNot(const std::string& id) const;
    [[nodiscard]] bool mounted(const std::string& id) const; // the pack is in the load order
    // A data file ("scripts/game.lua", any case) from the highest mounted
    // pack that has it, else empty.
    std::filesystem::path packFile(const std::string& dataPath) const { return packFiles.resolve(dataPath); }
};

} // namespace khy
