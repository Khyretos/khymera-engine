# khy/RulesScript.h

A game's rules (khy/GameRules.h, docs/ANTI_CHEAT.md "Game rules") in all three play-to-make tiers (docs/PLAY_TO_MAKE.md, issue #59): Lua scripts, node-graph blocks (every labelled function below is one), and Simple blocks made of those. The same rules a server checks.

- `struct ScriptRules`: Rules a script adds go when it is unloaded or reloaded (like what it spawns), so a graph edited while playing doesn't pile up old ones.
- `std::vector<ApiFunction> rulesApiFunctions()`: The rules functions that scripts can call.
- `int loadGameRulesFile(ScriptRules& rules, const std::string& folder, std::string* error = nullptr)`: <folder>/game_rules.json (or .yml): the game's own rules, the same JSON as rules.json(). 0 when there is no such file; -1 with `error` when it can't be used (the rules are left as they were); else how many rules.
- `void bindGameRules(ScriptVM& vm, ScriptRules& rules)`: Binds rules.* on `vm` over `rules`, which must outlive it.
