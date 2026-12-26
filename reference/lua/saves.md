# saves

Save slots for a "Load game" menu, with versions and migrations (docs/SAVING.md).

Save slots (docs/SAVING.md) in the same store as store.*. Each save has a slot name, a title,
the time it was saved, a play time and the game's save version. Older saves are brought up to
date on read by saves.migrate steps; a save from a newer version is refused.


## saves.exists(slot) -> exists

True when the slot has a save.

Whether there is a save in the slot.
- `slot` (string|integer): Slot name (1-64 letters, digits, spaces, _ - .); a number means that slot
- returns `exists` (boolean): A save is there

## saves.list() -> infos

Every slot's info, newest first.

The info of every save, newest first, for a Load menu.
- returns `infos` (table[]): Each {slot, title, time (seconds since 1970), version, playtime (seconds), bytes}

```lua
for _, s in ipairs(saves.list()) do print(s.slot, s.title, math.floor(s.playtime / 60) .. " min played") end
```

## saves.migrate(from, fn)

Registers how a version-from save becomes version from + 1.

fn(data) brings data saved at version from up to from + 1; it returns the new data, or changes the table and returns nothing. saves.read runs every step needed in order.
- `from` (integer): The version it starts from (1 or more)
- `fn` (function): fn(data) -> data or nothing

```lua
saves.migrate(1, function(d) d.hp = d.health; d.health = nil end)
```

## saves.read(slot) -> data, info

The data and info in a slot, migrated to now; or nil and why.

Reads a save. An older version is migrated; a newer one, a missing migration step or a damaged file gives nil and the reason.
- `slot` (string|integer): Slot name
- returns `data` (any): What was saved, or nil
- returns `info` (table|string): Its info {slot, title, time, version, playtime, bytes}, or why it can't be read

```lua
local state, info = saves.read("slot 1")
if not state then print("can't load:", info) end
```

## saves.remove(slot) -> ok, reason

Deletes a slot; true, or false and why (an empty slot is fine).

Removes the save in the slot.
- `slot` (string|integer): Slot name
- returns `ok` (boolean): True when done
- returns `reason` (string|nil): Why not

## saves.version(n?) -> version

The save version saves.write stamps; give n to set it.

The game's current save version (1 by default). Raise it when the shape of the saved data changes, and add a saves.migrate step.
- `n` (integer, optional): 1..1000000
- returns `version` (integer): The version now

## saves.write(slot, data, info?) -> ok, reason

Saves data in a slot with a title and play time; true, or false and why.

Writes data to the slot, stamped with the save version and the time.
- `slot` (string|integer): Slot name
- `data` (any): What to save (not nil: saves.remove clears a slot)
- `info` (table, optional): Shown in a Load menu
- returns `ok` (boolean): True when saved
- returns `reason` (string|nil): Why not

```lua
saves.write("slot 1", state, {title = "The docks", playtime = 3600})
```
