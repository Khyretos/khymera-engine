# khy/MissionGrammar.h

The mission grammar (task 213, docs/DEPENDENCY_GRAPHS.md "Mission grammar"): a dungeon's mission, the graph of what the player must do and get (khy/DepGraph.h), written by rewrite rules that are data, not code. After Dormans 2010 ("Adventures in Level Design: Generating Missions and Spaces for Action Adventure Games", PCGames 2010): the mission is made apart from the space, from a start symbol by replacing symbols with small graphs until only terminals are left; written anew.

- `struct Terminal`: What a terminal symbol becomes in the dep graph.
- `struct RhsNode`: One node of a rule's right side.
- `struct RhsEdge`: One edge of a rule's right side (indices into its nodes).
- `struct Rule`: A rewrite rule.
- `struct Grammar`: A grammar: the start symbol, the terminals, the rules and the pool of skill names.
- `bool nonTerminal(const std::string& symbol) const`: Whether the symbol has a rule (a non-terminal).
- `[[nodiscard]] bool fromJson(const nlohmann::json& data, Grammar& out, std::string* error = nullptr)`: Reads the format above. False with `error` naming the rule at fault.
- `nlohmann::json toJson(const Grammar& grammar)`: The grammar as JSON (to save or edit).
- `const Grammar& defaultGrammar()`: The built-in grammar: three acts, a threshold guardian, a mid-boss with an item the boss needs, key-lock rules, and the teach-repeat-combine-test chain (also data/docs: docs/DEPENDENCY_GRAPHS.md).
- `std::vector<std::string> validate(const Grammar& grammar)`: What is wrong with a grammar: a symbol with no rule and no terminal, a non-terminal that cannot end (every rule of it grows, or a loop of rules without `grow`), a bad entry or edge, an unknown terminal kind.
- `struct Options`: What to make.
- `struct Mission`: The result.
- `int targetFor(const std::string& tier, int players)`: How many mission nodes a tier asks for with this many players.
- `Mission generate(const Grammar& grammar, const Options& options = {})`: Makes a mission. The same grammar, options and seed give the same mission.
