#pragma once
// blockout.* in Lua (task 78, kke/Level.h, docs/LEVEL.md): read a blockout level, list its problems, import a TrenchBroom .map.
#include <functional>
#include <string>

namespace kke {

class ScriptVM;

// `gameFolder` says where the game's folder is; a level called "arena" is <game>/levels/arena.level.json, a path with a
// slash or an extension is taken from the game's folder.
void bindLevelLua(ScriptVM& vm, const std::function<std::string()>& gameFolder);
// The file a level name or path means (also used by the editor).
std::string levelFile(const std::string& gameFolder, const std::string& nameOrPath);

} // namespace kke
