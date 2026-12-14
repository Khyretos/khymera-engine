#pragma once

#include "khy/Prefab.h"

#include <filesystem>
#include <string>

namespace khy::prefab {

// G102: when a prefab's Script component goes (taken off in the editor, or the prefab file changed or went), what its
// script started stops at once and a camera shot it held is given back, so the Follow camera goes to the next player
// without a reload. ScriptModule (ScriptPrefabs.cpp) asks these three questions; the tests ask them too.

// Whether a prefab.behaviour{} given from file `source` is the prefab's own Script component (its file is the one the
// component names), not one a game script gave by hand.
inline bool behaviourIsTheScriptComponent(const std::string& source, const std::string& componentScript) {
    return !componentScript.empty() && !source.empty() &&
           std::filesystem::path(source).filename() == std::filesystem::path(componentScript).filename();
}

// Whether that behaviour stops now: it came from the Script component and the prefab (`now`, null when it is gone) no
// longer has one. A behaviour a game script gave by hand stays.
inline bool behaviourStopsWithItsScript(bool fromComponent, const Prefab* now) {
    return fromComponent && (now == nullptr || now->script.empty());
}

// Whether the shot the camera holds is given back with it: the stopped script is the one that held it.
inline bool heldShotGoesWithIt(const std::string& source, const std::string& shotOwner) {
    return !source.empty() && source == shotOwner;
}

} // namespace khy::prefab
