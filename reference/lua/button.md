# button

Buttons in the world - walk up to one and press E (Y on a controller) to start or stop something.

Buttons placed in the world (khy/WorldButtons.h), for starting and stopping things in the game
instead of with a key. While the player is within a button's reach the prompt "E label" shows low
in the middle of the screen; a press of its action runs its press function. Reach is measured from
the player's feet when the game says where they are (C++ ScriptModule::setPlayerFeet), else from
the camera's target. The button has no look of its own: build one (a physics.box post). A script's
buttons go when it is reloaded or unloaded; at most 32 per script.


## button.add(opts) -> id

Places a button; returns its id.

A new button at pos. Give a running game a way out on the same button (change its label with button.label).
- `opts` (table): The button
- returns `id` (integer): For label, enabled, move and remove

```lua
local start = button.add{pos = Vec(3, 0, 4), label = "Start target practice", press = function(id) button.label(id, "Stop target practice") end}
```

## button.count() -> n

How many buttons this script has placed.

The number of this script's buttons still in the world.
- returns `n` (integer): Its buttons

## button.enabled(id, on?) -> enabled

Turns a button on or off, or says whether it is on.

A button that is off shows no prompt and can't be pressed. Without on, only reads it.
- `id` (integer): From button.add
- `on` (boolean, optional): On or off
- returns `enabled` (boolean): Whether it is on now

## button.label(id, text)

Changes what the button's prompt says.

Say what pressing it does now ("Stop target practice").
- `id` (integer): From button.add
- `text` (string): The new label

## button.move(id, pos)

Moves a button.

Puts the button at pos (with the thing it is on, say).
- `id` (integer): From button.add
- `pos` (Vec): Where it goes

## button.near() -> id

The button in reach now (any script's), or nil.

The enabled button nearest the player within its reach, whichever script placed it.
- returns `id` (integer|nil): The button in reach, or nil

## button.prompt(id, on?) -> shown

Shows or hides a button's "E ..." line; the button works the same.

For a game that says it itself, with the pickup callout (callout.show): the line goes, pressing the button
still works. Without on, only reads it.

- `id` (integer): From button.add
- `on` (boolean, optional): Show the line or not
- returns `shown` (boolean): Whether the line shows

```lua
if callout then button.prompt(id, false) end
```

## button.remove(id)

Removes one of this script's buttons.

Takes the button away; its press function is let go.
- `id` (integer): From button.add
