# tune

Game settings - tick boxes, sliders and text the editor shows for the game (weapons, jump, speed, a tool's model), kept in tuning.json.

Game settings (khy/TuneScript.h, docs/SCRIPTING.md "Game settings"). A script declares a
setting where it uses the value, and gets what it is now. The editor's Inspector shows every
declared setting when the game's own row of the scene tree is clicked: a flag as a tick box,
a number as a slider. A change is saved in tuning.json (or .yml) next to game.json and the
game uses it the same frame.


## tune.data(key, name, pointer, label) -> count, why

Every number, true/false and text in a data file becomes a setting kept in that file.

Each value in data/<name>.json from `pointer` down is a setting "<key>.<path>" (a list item by its "id" or
"name"). Its value is the file's: a change in Game settings is written into the file, so data.load's table
and the editor's Game data show it too, and nothing in tuning.json can put an old value back. A value
tuning.json still holds for one of these keys (tuned before the table moved to a data file) is moved into
the file once and leaves tuning.json. "id" is not a setting; "like" entries show what they take. There is
no reset arrow: the file is the default. KHY_OPTION_TUNE_DATA=off gives nil, why.

- `key` (string): The settings' prefix (as the table had in tuning.json)
- `name` (string): The data file's name in data/, without .json
- `pointer` (string|nil): Where in the file to start (JSON pointer, "/carry"); nil the whole file
- `label` (string|nil): The group's name in the hints
- returns `count` (integer|nil): How many settings it made (nil when the file can't be read)
- returns `why` (string|nil): Why not (only when count is nil)

```lua
tune.data("carry", "balance", "/carry", "Carry")
```

## tune.flag(key, default, label, hint) -> on

An on/off game setting, a tick box in the editor; returns whether it is on.

The same key declared again keeps the value set in the editor and takes the new label and default.
- `key` (string): The setting's name in tuning.json
- `default` (boolean): On or off until someone changes it
- `label` (string|nil): What the editor shows next to the tick box
- `hint` (string|nil): The tooltip: what it changes in the game
- returns `on` (boolean): Whether it is on now

```lua
tune.flag("weapons.sword", true, "Sword", "The hero can swing a sword")
```

## tune.get(key) -> value

A game setting's value by key (nil when nothing declared or saved it).

It does not declare the setting, so the editor does not list it.
- `key` (string): The setting's name
- returns `value` (boolean|number|string|nil): Its value

```lua
local speed = tune.get("speed") or 5
```

## tune.number(key, default, min, max, label, hint) -> value

A number game setting between low and high, a slider in the editor; returns it.

A value outside the range (in tuning.json) is clamped to it.
- `key` (string): The setting's name in tuning.json
- `default` (number): The value until someone changes it
- `min` (number|nil): The slider's low end
- `max` (number|nil): The slider's high end
- `label` (string|nil): What the editor shows next to the slider
- `hint` (string|nil): The tooltip: what it changes in the game
- returns `value` (number): The value now

```lua
tune.number("jump", 11, 4, 20, "Jump strength", "How high the hero jumps")
```

## tune.table(key, table, label) -> table

Every number and true/false in a table becomes a game setting, grouped by sub-table.

Each value is a setting "<key>.<path>" (a slider from 0 to 4 times the value, or a tick box). The saved values are written into the table now, and each change in the editor at once, so the script keeps reading its own table. Call it once, where the table is made.
- `key` (string): The settings' prefix in tuning.json
- `table` (table): The table of numbers and true/false (nested tables and arrays too)
- `label` (string|nil): The group's name in the editor
- returns `table` (table): The same table, with the saved values in it

```lua
local B = tune.table("balance", { speed = 5, jump = 7, friendlyFire = false }, "Balance")
```

## tune.text(key, default, label, hint, choices) -> value

A text game setting (a file, a slot, a clip's name), a box or pick list in the editor.

With choices the editor offers them as a pick list and a saved value that is not one of them gives the default. The words typed reach the game on Enter or leaving the box.
- `key` (string): The setting's name in tuning.json
- `default` (string): The words until someone changes them (one of the choices when given)
- `label` (string|nil): What the editor shows next to the box
- `hint` (string|nil): The tooltip: what it changes in the game
- `choices` (table|nil): The words to pick from; nil: any words
- returns `value` (string): The words now

```lua
tune.text("hammer.holster", "hip_right", "Holster", "Where it hangs", { "hip_right", "hip_left", "back" })
```
