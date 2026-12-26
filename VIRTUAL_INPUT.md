# Virtual input: the on-screen keyboard and controller [theory]

Task 231. For phones, kiosks, streaming and players without a keyboard or pad. Run so far (headless, Xvfb, software rendering, 2026-11-25): the key logic has
unit tests; the keyboard drew five labelled rows in the starter game (`KHY_VKEYBOARD=1`) and, opened with the pad's A over the
code editor, mouse clicks on its keys typed `hi` and a new line into the editor. Frames were looked at: the letters, symbols (`123`) and Game (Esc, F1-F12, Tab, Home, End, arrows, Ctrl, Alt) layers all draw, and a tap on Shift lights it, types one capital and lets go by itself. Run later, with mouse clicks and held button on Xvfb (frames looked at): holding `<-` erased ten typed letters by repeat (a few at first, all by two seconds, stopping on release); `Caps` then two taps on `a` typed `AA`, `Caps` off typed `a`; `Game` layer, `Ctrl` (lights yellow), back to letters, `s` saved the file (title lost "not saved") and typed no `s`, and `Ctrl` let go by itself. Not run: a real touch screen (the keys read the UI's pointer, so a touch screen works through SDL's mouse emulation, one finger at a time: two fingers at once, such as Shift while pressing a letter, is now handled through touch events; unit-tested and run with scripted fingers on Xvfb, not yet on a real touch screen), a real controller, Alt with a key.

Second game (2026-11-25, Xvfb, software rendering): the Duel game adds the same module (`KHY_VKEYBOARD=1` opens the keyboard). The keyboard drew over the ring, and a mouse click on its Esc key opened Duel's Paused menu, so the key reaches a second game as a real key press. Frames looked at.

Task 231, rest (2026-11-25, headless tests only [theory]): the switches are data in each game's `game.json`, so two games and the starter kits share one
module and none has its own copy (`tests/test_virtual_input.cpp`); and a test presses keys on the module's keyboard by pointer, as a mouse does, and
reads the text in the in-game code editor's field: `hi` typed, `<-` erased the `i`, Shift then `a` gave `A`, Enter a new line, Ctrl then `s` saved the file
and typed no `s`. Not run: a phone (the checklist has it, from b55 on).

## In a game

The switches come from the game's own `game.json`, so a game needs one line and a block:

```cpp
auto& virt = app.addModule<khy::VirtualInputModule>();
virt.useGameSettings(gameFolder);   // reads game.json "virtualInput"; KHY_PROJECT_DIR (a project run by this program) wins
```

```json
"virtualInput": { "keyboard": false, "pad": false, "autoShow": false, "padTyping": true, "height": 0.4 }
```

`keyboard` opens it at start, `pad` forces the touch controls, `autoShow` opens it when a text field takes the keyboard, `padTyping` lets a controller type (below), `height` is its share of the
window (0.2 to 0.7). A game with no block keeps the defaults (all off). Duel, the template and the kits (3D base, 2D base, 2D top-down, Blank) carry the block.
The same in code:

```cpp
app.addModule<khy::InputModule>("input.json");
app.addModule<khy::UiModule>();
auto& virt = app.addModule<khy::VirtualInputModule>();   // khy/modules/VirtualInputModule.h
virt.showKeyboard(true);   // a keyboard along the bottom (40% of the window; setKeyboardHeight)
virt.showPad(true);        // the touch controls, even with a keyboard and mouse
virt.setAutoShow(true);    // the keyboard opens when a text field takes the keyboard (touch games)
```

From Lua (docs/api/lua/vkeyboard.yaml, vpad.yaml): `vkeyboard.show(true)`, `vkeyboard.layer("game")`, `vkeyboard.tap("F5")`,
`vkeyboard.type("hello")`, `vpad.show(true)`.

## What it does

* **Real keys.** Every key goes out through `Window::injectKey` and `injectText`, so a game reading `W` held, a text field typing
  and a shortcut with Ctrl all work without change. A key is held as long as the pointer is on it; a tap from code holds one frame.
* **Layers.** `letters` (QWERTY, digits, Shift, Caps, Enter, Backspace, space, Esc), `symbols` (the punctuation), `game` (Esc,
  F1-F12, Tab, Ins/Home/PgUp/Del/End/PgDn, Ctrl, Alt, Shift, the arrows). Switching a layer keeps Shift, Ctrl and Alt on.
* **Sticky modifiers.** One tap on Shift, Ctrl or Alt holds it for the next key; a second quick tap on Shift locks it; a tap on a
  lit one turns it off. With Ctrl or Alt on, a letter sends its key and no text. Caps changes the case of letters only.
* **A controller types.** When a text field takes the keyboard and the player's last press was on a pad, the keyboard opens
  with a cursor on its keys (`padTyping`, on by default). The d-pad or the left stick moves the cursor (round a row, up and down to
  the nearest key), A (south) presses the key under it, B (east) is Backspace, X (west) a space, Y (north) Shift, Start Enter,
  Back closes it for that field. While it is open the pads reach no game action (`InputModule::setPadsTyping`); when the field
  lets go they are the game's again. The game must have the module (`app.addModule<khy::VirtualInputModule>()`). [theory]
* **Repeat.** Backspace and the arrows repeat after 0.4 s, every 0.05 s.
* **Pointers.** The mouse is pointer 0 and each finger is its own pointer (finger id + 1), read from the touch events, so several
  fingers can press keys at once. A finger on the keyboard never also presses as SDL's emulated mouse. Shift, Ctrl and Alt held by
  one finger stay on while another finger types and let go when that finger lifts; a quick tap is still sticky for one key. The
  touch controls (stick, buttons) give up the area under an open keyboard (`InputModule::setTouchControlsAbove`). A finger that
  slides off a key does not press the next one, except that a held modifier is kept.
* **The controller.** The touch controls already exist (docs/TOUCH.md: a stick, a look drag, buttons from the game's actions,
  pause). `showPad(true)` / `vpad.show(true)` forces them on whatever the player uses; `VirtualPad` (khy/VirtualPad.h) is the other
  thing, a fake SDL pad for tests.

## Pieces

| Piece | Where |
|---|---|
| Key logic, layers, layout, hit test | `khy/VirtualKeyboard.h`, `engine/src/VirtualKeyboard.cpp` (no UI, no SDL) |
| Module, drawing (markup in the engine's UI facade), Lua | `khy/modules/VirtualInputModule.h`, `engine/src/modules/VirtualInputModule.cpp` |
| Tests | `tests/test_virtual_keyboard.cpp` |

## Not done

A hardware-style key click or haptics, other layouts than QWERTY, swipe typing, and showing it from the
editor's Play. A game that wants it hidden under a text field should move its field up: the keyboard covers the bottom 40%.
