# The in-game code editor [theory]

Task 230, first version. Edit a running game's Lua from inside the game, with a keyboard, the mouse, a finger or a controller.
Not run yet: the text buffer has unit tests (`tests/test_code_buffer.cpp`); the page, the input and the save are untested.

```cpp
app.addModule<kke::UiModule>();
app.addModule<kke::VirtualInputModule>();             // the on-screen keyboard, for a controller or a finger
auto& code = app.addModule<kke::InGameCodeModule>();  // kke/modules/InGameCodeModule.h
code.show(true);                                       // Lua: codeedit.show(true), codeedit.open("player.lua")
```

## What it does

* **A script list** on the left (the `.lua` files of the game's scripts folder) and the open script on the right, with line
  numbers and Lua colours.
* **Typing.** A keyboard types as usual. With a controller, **A** in the text shows or hides the on-screen keyboard
  (`kke::VirtualInputModule`), whose keys arrive as real key presses and text, so the editor needs no code for it.
* **Controller.** D-pad moves (it repeats when held), A opens a script or shows the keyboard, B goes back (keyboard, then list,
  then closes), X saves, Y undoes, the shoulders page up and down, Back closes. Keyboard: arrows, Home, End, PgUp, PgDn, Tab,
  Ctrl+S, Ctrl+Z, Ctrl+Y, Esc. The mouse clicks a script or a line.
* **Save** writes the script's own file in the project (next to it and moved over it) and the game reloads it the way it does
  for any edit on disk. The title says "(not saved)" until then.
* **Errors on their lines.** The built-in checker (`kke/CodeCheck.h`: Lua syntax, engine functions, luacheck) runs on open, on
  save and a moment after typing stops; for four seconds after a save the runtime errors the reload logs for this file are added.
  Lines with a problem are red; the status line says the problem of the line the cursor is on.
* While it is open the game's controls are off (the `game` input context) and the touch controls hide.

## Pieces

| Piece | Where |
|---|---|
| Text buffer: lines, cursor, typing, auto-indent, undo | `kke/CodeBuffer.h`, `engine/src/CodeBuffer.cpp` |
| The module: list, page, input, save, problems, Lua | `kke/modules/InGameCodeModule.h`, `engine/src/modules/InGameCodeModule.cpp` |
| Lua | `docs/api/lua/codeedit.yaml` |

## Not in this version

Node graphs (the Graph tab's blocks), selections, copy and paste, find, autocomplete, other file types than `.lua`, scripts in
subfolders, a setting to pause the game while editing, and a reload of just the saved script (it relies on the hot reload that
polls the scripts folder twice a second).
