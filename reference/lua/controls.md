# controls

A Lua demo's buttons on the shared controls bar, and its presses.

The controls bar every demo shares (khy/DemoControls.h, docs/INPUT.md "Demo controls") shows the
buttons for what the player can do now. A demo written in Lua puts its own there: the shared
actions ("fire", "use", "interact", "item.next", ...) with words for what they do in this demo,
lit while pressed. Only in games with the DemoControls module.


## controls.note(text)

A line under the buttons; {action} placeholders become button pictures; nil hides it.

The bar's text line for this demo, such as what the current tool does.
- `text` (string|nil): "Hold {use} near a lamp to light it"

## controls.pressed(action) -> pressed

Whether player 1 pressed the action this frame, not while a menu has the controls.

As input.pressed, but false while the pause menu or the settings panel has the controls, and for a click that landed on a menu.
- `action` (string): A shared action: fire, use, interact, item.next, ...
- returns `pressed` (boolean): Went down this frame

## controls.prompts(list)

Replaces the script's buttons on the bar; {} or nil shows none.

Each entry is {action, label}: the action's button picture as the player's device draws it, then
the words. Call it again whenever what the player can do changes (near a lamp, torch in hand);
the same list again costs nothing.

- `list` (table|nil): {{"use", "light the torch"}, {"interact", "light the lamp"}}

```lua
controls.prompts({ { "use", "take the torch" } })
```
