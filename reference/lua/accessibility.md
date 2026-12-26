# accessibility

What the player turned on in Accessibility settings, for the game to respect.

Read the player's accessibility choices so a game's own effects follow them (docs/ACCESSIBILITY.md). The engine's own effects already do.

## accessibility.announce(text, interrupt?) -> said

Says text aloud when a screen reader is on; true when it was said.

Sends text to the screen reader (when the player has one on). Text is translated like any other ("@key", or English with a translation).
- `text` (string): What to say
- `interrupt` (boolean, optional): Cut off what is being said now
- returns `said` (boolean): True if a screen reader took it

```lua
accessibility.announce("Door unlocked")
```

## accessibility.colorBlind() -> mode

The colour-blind filter in use - "off", "protanopia", "deuteranopia" or "tritanopia".

Which colour-blind correction the player chose. Pick colours for your own markers that stay apart under it.
- returns `mode` (string): off, protanopia, deuteranopia or tritanopia

## accessibility.highContrast() -> on

True when the player wants high contrast.

True when high contrast is on: make outlines and HUD text stand out more.
- returns `on` (boolean): High contrast on

## accessibility.reduceMotion() -> on

True when the player asked for less motion (no shake, no flashing).

True when the player turned on reduced motion. Leave out camera shake, flashes and big swoops.
- returns `on` (boolean): Reduced motion on

## accessibility.screenReader() -> on

True when a screen reader is on.

True when the player uses a screen reader; accessibility.announce reaches it.
- returns `on` (boolean): A screen reader is on
