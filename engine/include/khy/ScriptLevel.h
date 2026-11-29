#pragma once
// blockout.* in Lua (task 78, khy/Level.h, docs/LEVEL.md): read a blockout level, list its problems, import a TrenchBroom .map.
#include <functional>
#include <string>

namespace khy {

class ScriptVM;

// `gameFolder` says where the game's folder is; a level called "arena" is <game>/levels/arena.level.json, a path with a
// slash or an extension is taken from the game's folder. `read` (optional) hears every level file a script reads, so a
// level saved in the editor reloads the scripts that built from it.
void bindLevelLua(ScriptVM& vm, const std::function<std::string()>& gameFolder, const std::function<void(const std::string&)>& read = {});
// The file a level name or path means (also used by the editor).
std::string levelFile(const std::string& gameFolder, const std::string& nameOrPath);

} // namespace khy
