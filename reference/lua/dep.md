# dep

Dependency graphs - can a game be finished? Soft locks, keys behind their doors, acts and diamonds.

Dependency graphs (khy/DepGraph.h, docs/DEPENDENCY_GRAPHS.md, task 211): what a player must do, get
and reach before the end. Nodes are start, goal, task, puzzle, item, key, lock, area, event, beat,
and, or, slay (amount = how many enemies) and button (amount = the weight it needs); a node with
minPlayers > 1 is a co-op step, a bonus that is never allowed to be required. Edges point from what
comes first: needs, uses (needs and uses up: a small key, a bomb), unlocks (a key opens a lock) and
leads-to (walking; two-way unless oneWay). A generator builds one per layout (room names where each
node stands) and keeps the layout only when dep.check says ok. Ideas from Ron Gilbert's puzzle
dependency charts and Dormans' missions and spaces; written anew. This is not rulebook.* (which
checks the cells of a generated grid).


## dep.check(graph, opts?) -> report

Can the graph be finished? Problems in plain words, the critical path and the acts.

The graph is a table or its JSON/YAML text: {name, goal, players, nodes = {{id, kind, label, need,
optional, refill, count, minutes, room, amount, minPlayers, needs = {ids}, uses = {ids}}},
edges = {{from, to, kind, oneWay, label}}}. Problems come errors first: cycle, goal-unreached,
key-behind-lock, used-up-twice and needed-after-use (a soft lock: the order that gets stuck is
named), coop-required; warnings: never-reached, no-use, lock-no-key, linear, too-wide; notes:
needs-players, tangled. Node references in the result are ids.

- `graph` (table|string): The graph, or its JSON/YAML text
- `opts` (table, optional): Options
- returns `report` (table): {ok, errors, warnings, problems = {{severity, code, message, fix, nodes}}, critical = {nodes, steps, minutes}, layers = {id = n}, widths, order, chokes, acts = {{opens, closes, nodes, widths, diamond, shape}}, subGoals, shared, coupling, text}

```lua
local r = dep.check({
  goal = "boss",
  nodes = {
    { id = "start", kind = "start" },
    { id = "key", kind = "key", label = "Small key", needs = { "start" } },
    { id = "door", kind = "lock", label = "Iron door", uses = { "key" } },
    { id = "boss", kind = "goal", needs = { "door" } },
  },
})
if not r.ok then print(r.problems[1].message) end
```

## dep.choose(graph, slot, style?, opts?) -> choice

A room picks its obstacle or reward from how the player plays, finishable choices only.

The slot is a node of the graph (usually a plain task standing in a room). Every option is tried in a copy of
the graph and kept only when dep.check passes; the rest are scored 1 - load per tag (a player who fights a lot is
offered a puzzle), a hurt player is pushed to relief = "heal" and away from "fight"; ties go to the seed. The
answer carries the graph with the slot made real: keep it and pass it to the next call. "empty" means nothing fit and
the graph is unchanged. See docs/DEPENDENCY_GRAPHS.md "Rooms that choose".

- `graph` (table|string): The graph (it should pass dep.check already)
- `slot` (table): The slot
- `style` (table, optional): How the player has been playing
- `opts` (table, optional): Options
- returns `choice` (table): {option, score, changed, rejected = {{option, why}}, graph}

```lua
local c = dep.choose(graph, {
  node = "room4",
  options = {
    { name = "guards", kind = "slay", amount = 3, tags = { "fight" } },
    { name = "torches", kind = "puzzle", tags = { "puzzle" } },
  },
}, { health = 0.9, load = { fight = 0.8 } })
print(c.option) -- torches
graph = c.graph
```

## dep.dot(graph, opts?) -> text

The graph as Graphviz text, coloured by the check (problems red, critical path bold).

Text only (no Graphviz inside the engine); `dot -Tsvg` or any Graphviz viewer draws it.
- `graph` (table|string): The graph, or its JSON/YAML text
- `opts` (table, optional): players
- returns `text` (string): digraph ... { ... }

```lua
local text = dep.dot(graph)
```

## dep.json(graph) -> text

The graph as tidy JSON text, ready to save.

Every edge in the edges list (needs/uses shorthands written out), defaults left out.
- `graph` (table|string): The graph, or its JSON/YAML text
- returns `text` (string): JSON

```lua
print(dep.json(graph))
```

## dep.kinds() -> kinds

The node and edge kinds a graph can use.

For editors and menus.
- returns `kinds` (table): {nodes = {"start", "goal", ...}, edges = {"needs", "uses", "unlocks", "leads-to"}}

```lua
for _, k in ipairs(dep.kinds().nodes) do print(k) end
```

## dep.mission(opts?) -> mission

Makes a whole dungeon mission from rewrite rules (acts, keys, lessons, a boss).

A mission grammar (khy/MissionGrammar.h, after Dormans 2010) makes the graph of what the player must do and
get, from rules kept as data. The built-in grammar lays three acts (a one-act dungeon for the easy tier), a
threshold guardian, a mid-boss whose tool the boss needs, key and lock rules (the key sits behind a test) and a
learn, repeat, combine, test chain for each skill. Foes grow with the act and with the players; from two players each
act gets an optional co-op chest. A mission is kept only when dep.check passes, else the next seed is tried.
`tight` lists the edges whose child must stand behind its parent in the space. Give `grammar` (a table or
JSON/YAML text, see docs/DEPENDENCY_GRAPHS.md) to use your own rules.

- `opts` (table, optional): Options
- returns `mission` (table): {ok, error, attempts, levels, graph, tight = {{from, to}}, log = {rule names}, text, space = {ok, rooms, doors, findings, boss}, ascii} (space and ascii with space = true)

```lua
local m = dep.mission({ tier = "hard", players = 2, seed = 7 })
if m.ok then print(#m.graph.nodes .. " steps in " .. m.levels .. " acts") end
```
