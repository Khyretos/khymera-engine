# kidsmenu

The kids' goal menu - pick a goal with a gamepad, get a game process.

The kids' build menu (khy/KidsMenu.h, docs/PROCESS.md): pick a goal (race, collect, break things, break the city, beat the enemies, just play), change a few numbers and names with left and right, and the game's process diagram is made. A gamepad's six inputs in, a table to draw out; no text entry. The diagram it makes is a normal one: process.load it, or open it in the Game process window.

## kidsmenu.done() -> done

True once the kid chose to play a game that can be finished.

True once the kid chose to play a game that can be finished.
- returns `done` (boolean): Chosen

## kidsmenu.input(name) -> changed

One press of the pad: up, down, left, right, accept or back; true when the screen changed.

Accept on a row steps it on, so one button is enough; back goes one screen back.
- `name` (string): "up", "down", "left", "right", "accept" or "back"
- returns `changed` (boolean): The screen changed

## kidsmenu.names(kind, names)

Sets the names a kid can pick from for a kind: zone, item, set or group.

Kinds with no list offer the goal's default name (goal, coin, things, enemies).
- `kind` (string): "zone", "item", "set" or "group"
- `names` (string[]): The names, in the order to show

## kidsmenu.open()

Starts the menu again from the goals.

Starts the menu again from the goals.

## kidsmenu.save(file) -> ok, reason

Writes the game the kid made into the game's folder; true, or nil and why.

Then process.load it.
- `file` (string): "process.gpmn.json"
- returns `ok` (boolean|nil): Written
- returns `reason` (string|nil): Why not

## kidsmenu.view() -> view

What to draw now: title, hint, message, focus, rows, finishable, done.

What to draw now: title, hint, message, focus, rows (text, value, focus, changes), finishable, done.
- returns `view` (table): The screen
