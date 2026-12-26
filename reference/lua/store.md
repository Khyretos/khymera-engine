# store

Keep values between sessions - high scores, unlocks, what a player built.

What outlives the session (docs/SCRIPTING.md "Saving", khy/ScriptStore.h). Numbers, text,
booleans and tables of those, under a key. Every game has its own collection, so one game can't
read another's. On a PC it is a file; on a server, the server's database (docs/STORAGE.md).
load never fails a script: a value it can't read gives the default.


## store.add(key, n?) -> count

Counts a number up (from 0) in one transaction; returns the new count.

Adds n to the number saved under key (0 if there is none) in one transaction, so two adds never lose one. Whole numbers stay whole.
- `key` (string): 1-256 characters
- `n` (number, optional): How much to add (may be negative)
- returns `count` (number): The new count

```lua
local coins = store.add("coins", 5)
```

## store.keys(prefix?) -> keys

The keys starting with prefix, in order (at most 1000).

Every saved key that starts with prefix ("" for all), sorted, at most 1000.
- `prefix` (string, optional): Only keys starting with this
- returns `keys` (string[]): Keys, sorted

```lua
for _, key in ipairs(store.keys("level.")) do print(key, store.load(key)) end
```

## store.load(key, fallback?) -> value

The value saved under key, or fallback when there is none (never an error).

Reads a saved value. Nothing saved, or something that can't be read, gives fallback.
- `key` (string): 1-256 characters
- `fallback` (any, optional): What you get when nothing is saved
- returns `value` (any): The saved value or fallback

```lua
local best = store.load("best", 0)
```

## store.remove(key) -> ok, reason

Deletes the value under key; true, or false and why.

Removes what is saved under key. A key that isn't there is fine.
- `key` (string): 1-256 characters
- returns `ok` (boolean): True when done
- returns `reason` (string|nil): Why not

## store.save(key, value) -> ok, reason

Saves a value under key (nil removes it); true, or false and why.

Saves value under key, replacing what was there. Up to 1 MB per value once encoded. Saving nil removes the key.
- `key` (string): 1-256 characters
- `value` (any): A number, string, boolean, or a table of those
- returns `ok` (boolean): True when saved
- returns `reason` (string|nil): Why not (a full disk, the server is down)

```lua
store.save("best", 120)
```
