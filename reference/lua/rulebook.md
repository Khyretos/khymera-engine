# rulebook

Rule books for generated places - a start, an end, a traced way, staged keys, bombs with a fallback.

Rule books (khy/RuleBook.h, docs/RULE_BOOKS.md, task 195): a generated dungeon or building is only
good when it can be finished. Give a map of glyph rows ('#' rock, anything else open) with a start
and a finish: rulebook.plan adds staged keys with a locked door at each narrow place on the way, a
cracked wall a bomb opens with its fallback (a bomb flower, spare bombs or a crawl hole), and
checks every state a player can be in (where they stand, what they opened, what they carry), so a
bomb thrown at the wrong wall never strands them. A map that breaks its book comes back with
ok = false and why: make another (the next seed). Books: static (strict, never stuck), zelda (the
last gate needs an item from outside; you can always walk back out), diggable (digging is the
fallback, dead ends are fine), none. Cells are numbered from 1. Glyphs it writes: 1-9 a door locked
with that key level, K a key, = a cracked wall, b bombs, f a bomb flower, o a crawl hole, % a gate
that needs an item from outside. This is not the rules table (game rules about facts).


## rulebook.books() -> books

Every rule book, with its title, tip and the rules it checks.

The engine's own are static, zelda, diggable and none (khy/RuleBook.h addBook adds more from C++).
- returns `books` (table): {{name, title, tip, rules = {"start-and-end", "end-reachable", ...}}, ...}

```lua
for _, b in ipairs(rulebook.books()) do print(b.name, b.tip) end
```

## rulebook.check(rows, opts) -> result

Checks a map as it is (its own doors, keys and walls) against a rule book.

Reads the glyphs plan writes; keys = {{x, y, level = 2}} says which level each K is (1 when left out).
- `rows` (string[]): The map
- `opts` (table): start, finish, book, keys, bombs (what one b pickup gives, default 2), name (the Problems row, default Lua)
- returns `result` (table): As plan's

```lua
local r = rulebook.check({ "#####", "#S.E#", "#####" }, { start = { 2, 2 }, finish = { 4, 2 } })
print(r.ok, r.report)
```

## rulebook.fix(rows, opts) -> result

Applies the safe fixes one by one and checks the map again.

At most 8 fixes. The result is check's, plus applied, the titles of the fixes made.
- `rows` (string[]): The map
- `opts` (table): start, finish, book, keys, bombs
- returns `result` (table): As check's, plus applied = {title, ...}

```lua
local r = rulebook.fix(rows, { start = { 2, 2 }, finish = { 4, 5 }, bombs = 1 })
print(r.ok, #r.applied)
```

## rulebook.fixedRows(name) -> rows

The map after the editor's Fix button was pressed for that soft lock.

check lists a map that can get a player stuck in the editor's Problems panel under opts.name. When the Fix button there is pressed
this returns the fixed rows; until then nil. A game that checks its level polls it and rebuilds from the rows.

- `name` (string): The name given to check
- returns `rows` (string[]|nil): The fixed map, or nil

```lua
local fixed = rulebook.fixedRows("level")
if fixed then rebuild(fixed) end
```

## rulebook.fixes(rows, opts) -> fixes

Safe fixes for the ways a map can get a player stuck (a bomb flower, a key to put down).

Each fix was tried on a copy of the map: with it the map passes every rule of its book. Empty when nothing can get stuck or
only a design change would cure it (check's report says which). Cells are numbered from 1. See docs/RULE_BOOKS.md "The fix button".

- `rows` (string[]): The map
- `opts` (table): start, finish, book, keys, bombs
- returns `fixes` (table): {{title, x, y, glyph, level, why}, ...}

```lua
for _, f in ipairs(rulebook.fixes(rows, { start = { 2, 2 }, finish = { 4, 5 }, bombs = 1 })) do print(f.title) end
```

## rulebook.plan(rows, opts) -> result

Adds keys, doors, cracked walls and bombs to a map and checks it can be finished.

Same rows, options and seed: the same result. keys, cracked and shortcuts left out take the book's
(3, 1, 1 for static). free lists the glyphs it may put things on (default ".,"); the start and the
finish are never used. The result's rows are the new map; route is the traced walk from the start
through every key, bomb and gate to the finish, one cell a step.

- `rows` (string[]): The map, one string a row ('#' rock)
- `opts` (table): What to add
- returns `result` (table): {ok, why, rows, keys = {{x, y, kind, level}}, gates = {{x, y, kind = door|cracked|outside, level}}, items = {{x, y, kind = bombs|flower|crawl}}, route = {{x, y}}, report, states, notes}

```lua
local p = rulebook.plan(rows, { start = { 5, 20 }, finish = { 5, 2 }, seed = 7 })
if not p.ok then print("make another: " .. p.why) end
```
