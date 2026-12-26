# The in-game code editor [theory]

Task 230, first version. Edit a running game's Lua from inside the game, with a keyboard, the mouse, a finger or a controller.
Run so far (headless, Xvfb, software rendering, 2026-11-25; frames looked at): the text buffer has unit tests (`tests/test_code_buffer.cpp`). In the starter game (`KHY_CODE_EDIT=game.lua`, `KHY_MAIN_MENU=0`): real X key events (xdotool) moved the cursor and typed text; Ctrl+S wrote the file and the game hot-reloaded it a second later (a script error says `reload failed` and the editor says `Saved game.lua (1 problem(s))`); the pad's A opened the keyboard and a script, B closed the keyboard, then went to the list, then closed the editor, X saved, Y undid one typed character, LB and RB paged, D-pad moved, Back closed the editor and gave the game its controls back. Mouse clicks on the on-screen keys typed into the editor. Not run yet: a real controller, a touch screen, undo of a whole typed word (one Y undoes one typed character).

```cpp
app.addModule<khy::UiModule>();
app.addModule<khy::VirtualInputModule>();             // the on-screen keyboard, for a controller or a finger
auto& code = app.addModule<khy::InGameCodeModule>();  // khy/modules/InGameCodeModule.h
code.show(true);                                       // Lua: codeedit.show(true), codeedit.open("player.lua")
```

## What it does

* **A script list** on the left (the `.lua` files of the game's scripts folder) and the open script on the right, with line
  numbers and Lua colours.
* **Typing.** A keyboard types as usual. With a controller, **A** in the text shows or hides the on-screen keyboard
  (`khy::VirtualInputModule`), whose keys arrive as real key presses and text, so the editor needs no code for it.
* **Controller.** D-pad moves (it repeats when held), A opens a script or shows the keyboard, B goes back (keyboard, then list,
  then closes), X saves, Y undoes, the shoulders page up and down, Back closes. Keyboard: arrows, Home, End, PgUp, PgDn, Tab,
  Ctrl+S, Ctrl+Z, Ctrl+Y, Esc. The mouse clicks a script or a line.
* **Save** writes the script's own file in the project (next to it and moved over it) and the game reloads it the way it does
  for any edit on disk. The title says "(not saved)" until then.
* **Errors on their lines.** The built-in checker (`khy/CodeCheck.h`: Lua syntax, engine functions, luacheck) runs on open, on
  save and a moment after typing stops; for four seconds after a save the runtime errors the reload logs for this file are added.
  Lines with a problem are red; the status line says the problem of the line the cursor is on.
* While it is open the game's controls are off (the `game` input context) and the touch controls hide.

## Node graphs

The game's node graphs (`graphs/*.graph.json`, what the editor's Node Graph tab saves and the game runs as scripts) are in
the same list under **Node graphs**. A opens one in the node editor (`khy::ui::GraphEditor`, the sandbox's Look editor):
read it, add blocks, wire them, change values. Its problems show on the blocks as you change it.

| Action | Mouse / keyboard | Controller |
|---|---|---|
| Point | the mouse | left stick (a ring shows where; slow near the middle, fast at full tilt) |
| Press, drag a wire or a block | left button | A, held to drag |
| Move the view | drag the empty canvas | right stick (with the ring on the graph) |
| Zoom | wheel | LT out, RT in, about the ring (on the graph) |
| Show everything | Fit | Y |
| Remove the picked block or wire | Delete, the round x | point at the x, A |
| Save (the game runs it again) | Ctrl+S | X |
| Back to the list | Esc, Done | B |

The on-screen keyboard stays closed while a graph is open (it would take the pad's buttons); values change with the blocks'
- / + buttons and by pressing through their choices. The pad's pointer moves the real mouse and A presses its button (`khy/PadPointer.h`), so every control on the page works the
same with either. Saving writes the file next to itself and moves it over, as a script's save does; a development build picks it
up within half a second (the scripts' poll).

## Pieces

| Piece | Where |
|---|---|
| Text buffer: lines, cursor, typing, auto-indent, undo | `khy/CodeBuffer.h`, `engine/src/CodeBuffer.cpp` |
| The module: list, page, input, save, problems, Lua | `khy/modules/InGameCodeModule.h`, `engine/src/modules/InGameCodeModule.cpp` |
| The pad's pointer | `khy/PadPointer.h` (tests `tests/test_pad_pointer.cpp`) |
| Lua | `docs/api/lua/codeedit.yaml` |

## Not in this version

Selections, copy and paste, find, autocomplete, other file types than `.lua` and `.graph.json`, scripts in
subfolders, a setting to pause the game while editing, and a reload of just the saved script (it relies on the hot reload that
polls the scripts folder twice a second; a shipped build does not poll, so a saved graph runs from the next start).
