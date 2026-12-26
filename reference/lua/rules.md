# rules

Game rules - facts and the rules they must keep (flying needs fuel), checked anywhere.

Game rules (khy/RulesScript.h, docs/SCRIPTING.md "Game rules", docs/ANTI_CHEAT.md). A rule
says: when these conditions hold (or always), these must hold too. Facts are numbers by name
(true and "yes" are 1, false and "no" 0, unset facts 0). The same rules run in every game's
scripts, on the dedicated server (to refuse a client's claim in net.handle) and as node graph
blocks. A game_rules.json (or .yml) next to the scripts is loaded first. A script's own rules
go when it unloads.


## rules.add(name, when, need)

A rule - when these hold (blank, always), these must too; the same name replaces it.

Conditions are text with commas ("in_plane == 1, fuel > 0") or lists of texts, comparing a
fact with ==, !=, <, <=, >, >=. A bad condition is an error and changes nothing.

- `name` (string): The rule's name
- `when` (string|string[]|nil): When it applies (empty: always)
- `need` (string|string[]): What must hold then

```lua
rules.add("flying needs fuel", "flying == 1", "in_plane == 1, fuel > 0")
```

## rules.broken() -> text

The first rule that doesn't hold and why ("" if they all do).

"rule name: detail".
- returns `text` (string): The broken rule, or ""

## rules.check(facts) -> ok, broken

Checks a table of facts against the rules; returns ok and the broken ones.

For a client's claim in a net.handle handler: return nil, why to refuse it. Only number and
boolean values count. The facts set with rules.set are not used.

- `facts` (table): {flying = 1, fuel = 0}
- returns `ok` (boolean): Every rule holds
- returns `broken` (table[]): {rule, detail} each

```lua
local ok, broken = rules.check({flying = 1, fuel = 0})
if not ok then print(broken[1].rule, broken[1].detail) end
```

## rules.clear()

Forgets every rule and fact.

The game's own rules too.

## rules.fact(fact) -> value

What a fact is now (0 if it was never set).

As a number.
- `fact` (string): The fact
- returns `value` (number): Its value

## rules.json() -> text

The rules as JSON text (what game_rules.json holds).

For saving rules made in the editor.
- returns `text` (string): JSON

## rules.limit(name, fact, min, max)

A rule that a fact stays between a low and a high value.

The same name replaces the rule.
- `name` (string): The rule's name
- `fact` (string): The fact (letters, digits, _)
- `min` (number): Low
- `max` (number): High

```lua
rules.limit("speed limit", "speed", 0, 12)
```

## rules.load(text) -> ok, reason

Replaces the rules with JSON or YAML text; true, or false and why.

{"rules": [...]}. Loaded rules belong to the game, not to a script.
- `text` (string): JSON or YAML
- returns `ok` (boolean): Loaded
- returns `reason` (string|nil): What is wrong with it

## rules.ok() -> ok

True if every rule holds for the facts as they are now.

rules.broken says which one doesn't.
- returns `ok` (boolean): Every rule holds

## rules.remove(name) -> removed

Takes a rule away; true if there was one.

Also a rule the game's file made.
- `name` (string): The rule's name
- returns `removed` (boolean): There was one

## rules.set(fact, value?)

Says how a fact is now (true and "yes" are 1, false and "no" 0; no value is 1).

rules.ok and rules.broken check the facts as set.
- `fact` (string): The fact
- `value` (number|boolean|string, optional): Default 1

```lua
rules.set("flying", true)
```
