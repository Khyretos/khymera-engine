# input

Player input - named actions, button prompts, touch gestures and rumble.

Actions (khy/InputMap.h): a script names an action and its default key and pad button, then
asks whether it was pressed this frame, is held, or how far (a trigger, a stick). Players can
rebind every action in the settings, so ask about actions, never keys. Button prompts show the
key or button for an action as the player's current device draws it. Haptics rumble the
player's pads (docs/INPUT.md "Haptics"). Player numbers start at 1; left out, it is player 1.


## input.axis(id, how?) -> x, y

A stick's two ways now, x and y, -1..1 ("move", "look").

A two-way action for player 1: "move" (left stick, WASD) gives x right and y forward; "look" (right
stick, the mouse) its two ways. Task 210: a held door is pushed or pulled with the stick.

- `id` (string): A two-way action
- `how` (string, optional): "raw": without the player's look speed and invert (Settings > Controls), for pointing at something (a ring menu), not turning the camera
- returns `x` (number): -1..1, right
- returns `y` (number): -1..1, forward / up

```lua
local x, y = input.axis("move")
if input.held("interact") and y > 0.3 then print("pushing") end
```

## input.define(id, label?, key?, pad?)

Names an action with its default key and pad button (shown in rebinding).

Adds an action to the game's input map, listed in the rebinding screen under "Scripts".
Defining an action that already exists does nothing (the player's bindings stay). Keys are
SDL key names ("Space", "E", "Left Shift"); pad buttons are a, b, x, y, lb, rb, lt, rt, start,
back, ls, rs, dpad_up, dpad_down, dpad_left, dpad_right.

- `id` (string): The action's name: "jump"
- `label` (string, optional): What the rebinding screen shows (default the id)
- `key` (string, optional): Default key (SDL name)
- `pad` (string, optional): Default pad button or trigger

```lua
input.define("jump", "Jump", "Space", "a")
```

## input.gesture(gesture, action)

Makes a touch gesture press an action for one frame.

Binds a gesture to an action: tap, double_tap, long_press, swipe_up, swipe_down, swipe_left,
swipe_right or two_finger_tap (docs/INPUT.md "Touch screens").

- `gesture` (string): The gesture's name
- `action` (string): The action it presses

```lua
input.gesture("swipe_up", "jump")
```

## input.gestures() -> list

This frame's touch gestures, in order, with where they happened.

Every gesture recognised this frame.
- returns `list` (table[]): {kind = "tap", x = pixels, y = pixels} each

## input.glyph(action, playerOrStyle?) -> path, reason

The image file for an action's button (for your own img), or nil and why.

The path of the picture for the action (or named button) in the player's style, or in a given
style ("xbox", "playstation", "keyboard"...).

- `action` (string): An action, or a button name
- `playerOrStyle` (integer|string, optional): A player number, or a style name
- returns `path` (string|nil): Image path
- returns `reason` (string|nil): Nothing bound for this device, or the button's text

## input.haptic(preset, strength?, player?)

Plays a rumble preset ("impact", "explosion", "footstep"...).

A one-shot from the presets: impact, light, explosion, footstep, heartbeat, alarm, shoot,
brake, engine, rain. One-shots add up and clip at full strength.

- `preset` (string): A preset name
- `strength` (number, optional): Default 1
- `player` (integer, optional): Default 1

```lua
input.haptic("explosion", 0.6)
```

## input.hapticLevel(preset, level, player?)

A steady rumble source (an engine) set as it changes; 0 stops it.

A named source that keeps going at `level` until set to 0, shaped like the preset of the same
name (an "engine" hums). Set it each time the level changes.

- `preset` (string): A preset name; also names the source
- `level` (number): 0..1; 0 stops it
- `player` (integer, optional): Default 1

```lua
input.hapticLevel("engine", rpm / maxRpm)
```

## input.held(id) -> held

True while the action is held down.

Whether player 1 holds the action now.
- `id` (string): An action
- returns `held` (boolean): Down now

## input.offer(action, on?) -> offered

Shows or hides an action's touch button, for when the action means nothing right now.

An action not offered has no touch button on the screen and its place takes no finger; keys and pads still work. A held button let go this way lets its action go. While the player edits the touch layout every button shows. Returns whether it is offered now.
- `action` (string): The action's id (input.define)
- `on` (boolean, optional): true shows its button, false takes it off; left out only reads
- returns `offered` (boolean): Whether its button shows now

```lua
input.offer("cb_detonate", hasC4)
```

## input.pressed(id) -> pressed

True on the frame the action went down.

Whether player 1 pressed the action this frame (once per press).
- `id` (string): An action
- returns `pressed` (boolean): Went down this frame

```lua
if input.pressed("jump") then physics.impulse(ball, Vec(0, 5, 0)) end
```

## input.prompt(action, label?, player?) -> rml

RML with the button picture for an action, as the player sees it now.

Markup for ui.rml showing the key or button bound to an action (or a named button) as the
player's device draws it, with an optional label. In documents, <prompt action="jump"
label="Jump"/> redraws by itself when the device changes.

- `action` (string): An action, or a button name
- `label` (string, optional): Words next to the picture
- `player` (integer, optional): Default 1
- returns `rml` (string): RML markup

## input.promptText(text, player?) -> rml

RML for a sentence with {action} placeholders ("{jump} jump").

Each {action} becomes that action's button picture; the words after a placeholder, up to the
next one, become its label. Redo it in the InputStyle hook when the player switches devices.

- `text` (string): "{move} move  {jump} jump"
- `player` (integer, optional): Default 1
- returns `rml` (string): RML markup

```lua
ui.rml(hud, "hint", input.promptText("{jump} jump, hold {sprint} to run"))
```

## input.rumble(low, high?, seconds?, player?)

Rumbles the pad's two body motors for a moment.

The low (heavy) and high (buzzy) motors at these strengths for `seconds`.
- `low` (number): 0..1
- `high` (number, optional): 0..1 (default the same as low)
- `seconds` (number, optional): Default 0.2
- `player` (integer, optional): Default 1

## input.rumbleTriggers(left, right?, seconds?, player?)

Rumbles the motors in the triggers, on pads that have them.

The left and right trigger motors at these strengths for `seconds`.
- `left` (number): 0..1
- `right` (number, optional): 0..1 (default the same as left)
- `seconds` (number, optional): Default 0.2
- `player` (integer, optional): Default 1

## input.stopHaptics(player?)

Stops every rumble for a player.

Ends every one-shot and level for the player at once.
- `player` (integer, optional): Default 1

## input.style(player?) -> style

Which device the player uses now ("keyboard", "xbox", "touch"...).

"keyboard", "xbox", "playstation", "switch", "steamdeck", "steamcontroller" or "touch": the
device the player touched last. The InputStyle hook runs when it changes.

- `player` (integer, optional): Default 1
- returns `style` (string): The prompt style

## input.touchStick(n?) -> stick

Where an on-screen stick is, in the UI's dp, to line a HUD up with it.

The left (0) or right (1) on-screen stick's middle, from the UI's left edge (x) and up from
its bottom (up), its radius (r) and how far from its middle a finger going down is the
stick's (reach), all in dp. nil while there is no such stick or no UI. The stick is placed
in shares of the safe area's short side, so a fixed dp guess misses it on a phone.

- `n` (integer, optional): 0 the left stick (default), 1 the right
- returns `stick` (table): {x, up, r, reach} in dp, or nil

```lua
local s = input.touchStick()
if s then print(s.x, s.up, s.r, s.reach) end
```

## input.value(id, from?) -> value

How far the action is pushed now, 0..1 (a trigger, a stick).

The action's analogue value for player 1 (a key or button is 0 or 1). With "pad" it is how far the deepest
controller trigger or stick bound to the action is pushed, on its own, even for a button action: read it to
see a trigger let go while another binding (a mouse button) still reads as down.

- `id` (string): An action
- `from` (string, optional): "pad": only the controller's triggers and sticks
- returns `value` (number): 0..1

```lua
if input.value("fire", "pad") < 0.3 then throw() end
```

## input.vibration(scale?, player?) -> scale

The player's rumble strength, 0 (off) to 1.5; returns it.

Scales everything the player's pads do (the setting controls.vibration). Some players can't
use rumble: offer this in your options. Without a number it only reads.

- `scale` (number, optional): 0 off, 1 normal, up to 1.5; omit to read
- `player` (integer, optional): Default 1
- returns `scale` (number): The strength now
