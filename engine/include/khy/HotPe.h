#pragma once
// Fixes a copy of a Windows hot module before it is loaded (khy/HotModule.h, task 74c, docs/HOT_RELOAD.md).
// Plain byte work on the PE file, so it builds and is tested on every platform.
//
// Two names inside the copy are changed in place:
// - The import of the program: hot modules link against the game's exported engine under a long stand-in name
//   (kHotHostStandIn). It is replaced by the running program's file name, so Windows binds the imports to the game
//   that is already loaded instead of looking for a file.
// - The debug file (CodeView "RSDS" record): it points at the copied .pdb, so the debugger reads the copy and the
//   linker can write the original .pdb again while the old build is still loaded.
// A new name must not be longer than the old one; the rest of the old string is filled with zeros.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace khy {

/// The program name hot modules import the engine from on Windows: long, so any game's file name fits in its place.
inline constexpr std::string_view kHotHostStandIn = "khy_hot_host_stand_in_name_long_enough_for_the_file_name_of_any_game_program.exe";

/// What fixHotModuleCopy found and changed.
struct HotPeFix {
    bool hostImport = false;  ///< the stand-in import was there and now names the program
    bool pdbFound = false;    ///< the file names a .pdb (a CodeView record)
    bool pdbChanged = false;  ///< and that name now points at the copy
    std::string pdbBefore;    ///< the .pdb name the file had
};

/// Changes the stand-in import to `hostName` (when not empty) and the CodeView .pdb name to `pdbName` (when not
/// empty) in a PE image held in memory. Returns false, with the reason in `error`, when the bytes are not a PE
/// file or a new name is longer than the room for it; nothing is changed then.
bool fixHotModuleCopy(std::vector<uint8_t>& image, std::string_view hostName, std::string_view pdbName, HotPeFix* fix = nullptr,
                      std::string* error = nullptr);

} // namespace khy
