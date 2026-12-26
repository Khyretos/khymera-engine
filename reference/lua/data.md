# data

Game data - a game's tools, vehicles, prices and other content in data/<name>.json, read as tables and kept up to date.

Game data (khy/GameData.h). A game's structured content lives in files, not in its code: data/<name>.json
(or .yml) in the game's folder. data.load gives it as a Lua table; the script keeps only behaviour. When the
file changes (the editor, a text editor, a merge) the table takes the new contents in place, so a script that
kept the table, or a table inside it, reads the new values, and DataChanged(name) runs so the game can rebuild
what it built from them. {"x": 1, "y": 2, "z": 3} (those three numbers and nothing else) is a Vec; a list is a
Lua list. Keys starting with "//" are notes for people: they are not in the table, and data.save keeps them in
the file. A new round (khy.restart, every script loading again) reads the files afresh. tune.* stays for single numbers a script declares; data.* is for lists, text, Vecs, tables in tables.
"like": in a list of tables (or a table of tables), {"id": "hammer", "like": "claw", "price": 0} takes every
field it does not set from its sibling "claw" (found by "id", else "name", else its key); tables inside merge
field by field, lists and Vecs are taken whole, a like of a like works. data.load and the editor show the entry
filled; data.save writes back only what differs. KHY_OPTION_DATA_LIKE=off: "like" is a plain field.
<name>.schema.json next to a file is for the editor and is not listed.


## data.exists(name) -> yes

Is there a data file by that name?

True when data/<name>.json (or .yml) is there.
- `name` (string): The file's name in data/
- returns `yes` (boolean): True when it exists

```lua
if data.exists("balance") then B = data.load("balance") end
```

## data.list() -> names

Every data file's name, sorted.

The names data.load takes, for every .json, .yml and .yaml under data/ (schema files and dot folders left out).
- returns `names` (table): A list of names

```lua
for _, n in ipairs(data.list()) do print(n) end
```

## data.load(name) -> t, why

A data file as a table (the same one every call, kept up to date), or nil, why.

Reads data/<name>.json (or .yml or .yaml: the newest when there are several). The first call in a round reads
the file; later calls give the same table. A name is letters, digits, _ and -, in parts split by / ("balance",
"kd/tools"). A missing or broken file, or one that is not an object or a list, gives nil and why.

- `name` (string): The file's name in data/, without .json
- returns `t` (table): Its contents (nil when it cannot be read)
- returns `why` (string): Why not (only when t is nil)

```lua
local B = assert(data.load("balance"))
for _, tool in ipairs(B.tools) do print(tool.id, tool.price) end
```

## data.save(name, t?) -> ok, why

Writes a table (or the one data.load gave) to data/<name>.json.

Writes `t`, or the table data.load gave for that name, to the file data.load reads (data/<name>.json when
there is none yet). Vecs are written as {"x", "y", "z"}; functions are left out; the file's "//" notes stay. A table given for a name
already loaded is copied into the loaded table too, so there is one table per name.

- `name` (string): The file's name in data/
- `t` (table, optional): What to write (left out: the loaded table)
- returns `ok` (boolean): True when written
- returns `why` (string): Why not (only when ok is nil)

```lua
local S = data.load("scores")
S.best = 1200
data.save("scores")
```
