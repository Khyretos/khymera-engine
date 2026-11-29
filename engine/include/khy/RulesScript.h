#pragma once

#include "khy/GameRules.h"
#include "khy/LuaApi.h"

#include <map>
#include <string>
#include <vector>

namespace khy {

class ScriptVM;

// A game's rules (khy/GameRules.h, docs/ANTI_CHEAT.md "Game rules") in all
// three play-to-make tiers (docs/PLAY_TO_MAKE.md, issue #59): Lua scripts,
// node-graph blocks (every labelled function below is one), and Simple
// blocks made of those. The same rules a server checks.
//
//   rules.add(name, when, need)   "flying == 1", "in_plane == 1, fuel > 0"
//                                 (text with commas, or a list of texts);
//                                 a rule of the same name is replaced
//   rules.limit(name, fact, min, max)
//   rules.set(fact, value)        a fact for rules.ok (true/false = 1/0)
//   rules.fact(fact) -> number
//   rules.ok() -> bool            every rule holds for the facts set so far
//   rules.broken() -> text        the first broken rule and why ("" if none)
//   rules.check(facts) -> ok, { {rule=, detail=}, ... }   facts: a table
//   rules.remove(name) / rules.clear() / rules.json() / rules.load(text)
//
// Rules a script adds go when it is unloaded or reloaded (like what it
// spawns), so a graph edited while playing doesn't pile up old ones.
struct ScriptRules {
    GameRules rules;
    Facts facts;                              // rules.set / rules.ok
    std::map<std::string, std::string> owner; // rule name -> the script that added it
};

// The rules functions that scripts can call.
std::vector<ApiFunction> rulesApiFunctions();

// <folder>/game_rules.json (or .yml): the game's own rules, the same JSON
// as rules.json(). 0 when there is no such file; -1 with `error` when it
// can't be used (the rules are left as they were); else how many rules.
int loadGameRulesFile(ScriptRules& rules, const std::string& folder, std::string* error = nullptr);

#if KHY_ENABLE_LUA
// Binds rules.* on `vm` over `rules`, which must outlive it.
void bindGameRules(ScriptVM& vm, ScriptRules& rules);
#endif

} // namespace khy
