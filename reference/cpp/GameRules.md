# khy/GameRules.h

Credit: original (no outside source): a table of plain comparisons of named numbers that a server checks a client's claims against (docs/ANTI_CHEAT.md "Game rules"); our own design.

- `enum class RuleOp : uint8_t`: How a fact is compared: less, equal, greater and so on.
- `struct Condition`: One test of a fact against a number or another fact.
- `bool test(const Facts& facts) const`: True when the condition holds for the facts.
- `std::string toString() const`: "fuel > 0", "damage <= max_damage"
- `[[nodiscard]] static bool parse(const std::string& text, Condition& out, std::string* error = nullptr)`: Parses "fact op number" or "fact op fact", op one of < <= == != >= >.
- `struct Rule`: A rule: when its conditions hold, its requirements must hold too.
- `struct RuleViolation`: A rule that was broken and what was seen.
- `class GameRules`: A game's rules: what cannot happen in this game.
- `bool add(const Rule& rule)`: Adds a rule; false when it has no name or requirements.
- `bool limit(const std::string& name, const std::string& fact, double min, double max)`: Shorthand: min <= fact <= max, always.
- `bool rule(const std::string& name, const std::vector<std::string>& when, const std::vector<std::string>& require, std::string* error = nullptr)`: Shorthand from text: rule("fly needs a plane", {"flying == 1"}, {"in_plane == 1", "fuel > 0"}).
- `bool check(const Facts& facts, std::vector<RuleViolation>* violations = nullptr)`: True when every rule holds; the broken ones go to `violations`.
- `const std::vector<Rule>& rules() const`: The rules.
- `size_t violations(const std::string& rule) const`: broken so far
- `size_t checks() const`: times check() ran so far
- `bool remove(const std::string& name)`: Takes away the rule(s) with this name; false if there were none.
- `void clear()`: 
- `std::string toJson() const`: {"rules": [{"name": "...", "when": ["flying == 1"], "require": ["fuel > 0"]}]}
- `[[nodiscard]] bool loadJson(const std::string& json, std::string* error = nullptr)`: Replaces the rules; false (rules unchanged) with `error` on any bad rule.
