# codeedit

The in-game code editor - open a script of the running game and edit it.

The in-game code editor (docs/IN_GAME_CODE.md). Needs a khy::InGameCodeModule in the game. It lists the game's scripts, edits one with a keyboard, the mouse, a finger or a controller (with the on-screen keyboard), saves it to its own file and shows the problems on their lines.

## codeedit.open(file) -> ok

Opens a script of the game in the editor, by its file name.

The name is the file in the game's scripts folder ("player.lua"). The editor opens if it was closed.
- `file` (string): The script's file name
- returns `ok` (boolean): Found and opened

## codeedit.save() -> ok

Saves the open script to its file; the game reloads it as for any edit on disk.

Written next to the file and moved over it, so a crash leaves the old script whole.
- returns `ok` (boolean): Saved

## codeedit.show(on?) -> shown

Opens or closes the editor over the game; returns whether it is open.

While it is open the game's own controls are off. Leaving the argument out only reads.
- `on` (boolean, optional): Open (true) or close (false)
- returns `shown` (boolean): Open now

## codeedit.shown() -> shown

Whether the editor is open.

True while it is over the game.
- returns `shown` (boolean): Open now

## codeedit.toggle() -> shown

Opens the editor when it is closed and closes it when it is open.

The same as show with the opposite of what shown says.
- returns `shown` (boolean): Open now
