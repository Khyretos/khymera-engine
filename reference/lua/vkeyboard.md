# vkeyboard

An on-screen keyboard - show it, switch its layer, press keys from code.

The on-screen keyboard (docs/VIRTUAL_INPUT.md). Its keys go out as real key events and typed text, so games and text fields hear them like a keyboard's. Needs a khy::VirtualInputModule in the game.

## vkeyboard.layer(name?) -> layer

Switches the keys to letters, symbols or game (Esc, F-keys, arrows); returns it.

Shift, Ctrl and Alt that are on stay on across layers.
- `name` (string, optional): letters, symbols or game
- returns `layer` (string): The layer shown now

## vkeyboard.show(on?) -> shown

Shows or hides the keyboard along the bottom of the screen; returns whether it is shown.

Leaving the argument out only reads. Hiding lets go of every key it holds.
- `on` (boolean, optional): Show (true) or hide (false)
- returns `shown` (boolean): Shown now

## vkeyboard.shown() -> shown

Whether the keyboard is on screen.

True while it is shown.
- returns `shown` (boolean): Shown now

## vkeyboard.tap(key, text?)

Presses a key for one frame, as a tap would, with the text it types (none by default).

The key is named as in input.* ("A", "Space", "F5", "Left Shift"). A game reading the key held sees it for one frame.
- `key` (string): The key's name
- `text` (string, optional): The text to type with it

## vkeyboard.toggle() -> shown

Shows the keyboard when it is hidden and hides it when it is shown.

The same as show with the opposite of what shown says.
- returns `shown` (boolean): Shown now

## vkeyboard.type(text)

Types text, one tap per character.

Letters, digits and spaces also press their key; every other character is typed as text only. A newline presses Return.
- `text` (string): What to type
