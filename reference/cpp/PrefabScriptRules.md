# khy/PrefabScriptRules.h

G102: when a prefab's Script component goes (taken off in the editor, or the prefab file changed or went), what its script started stops at once and a camera shot it held is given back, so the Follow camera goes to the next player without a reload. ScriptModule (ScriptPrefabs.cpp) asks these three questions; the tests ask them too.

- `inline bool behaviourIsTheScriptComponent(const std::string& source, const std::string& componentScript)`: Whether a prefab.behaviour{} given from file `source` is the prefab's own Script component (its file is the one the component names), not one a game script gave by hand.
- `inline bool behaviourStopsWithItsScript(bool fromComponent, const Prefab* now)`: Whether that behaviour stops now: it came from the Script component and the prefab (`now`, null when it is gone) no longer has one. A behaviour a game script gave by hand stays.
- `inline bool heldShotGoesWithIt(const std::string& source, const std::string& shotOwner)`: Whether the shot the camera holds is given back with it: the stopped script is the one that held it.
