# light

Lamps a script places - point and spot lights, with or without shadows.

Point lights (khy/ScriptLights.h). The first 16 lights (key lights, the sun among them) can cast
shadows; lights without shadows go into a much larger pool (up to 1024). A script's lights are taken
away when it reloads. Lights placed by a script can be moved in the editor; the saved edit wins.


## light.count() -> n

How many lights this script has placed.

The number of lights the calling script placed and has not removed.
- returns `n` (integer): This script's lights

## light.flash(opts) -> light, reason

A light that flashes up and fades out by itself (an explosion, a muzzle flash).

Bright at once, then dimming quickly (the square of the time left) until it goes after `seconds`.
- `opts` (table): The flash
- returns `light` (Handle|nil): Its slot while it lasts
- returns `reason` (string|nil): When the slots are full

```lua
light.flash{pos = hit, color = Vec(1, 0.8, 0.5), intensity = 12, range = 15, seconds = 0.35}
```

## light.move(light, pos)

Moves one of this script's lights.

Puts the light at a new position.
- `light` (Handle): From light.point
- `pos` (Vec): Where it goes

## light.point(opts) -> light, reason

Places a point light; returns its id, or nil and why when every slot is full.

A light shining every way from a point, fading out by range.
- `opts` (table): The light
- returns `light` (Handle|nil): For move, set and remove
- returns `reason` (string|nil): When the slots are full

```lua
local lamp = light.point{pos = Vec(0, 3, 0), color = Vec(1, 0.8, 0.6), intensity = 4, range = 8}
```

## light.remove(light)

Removes one of this script's lights.

Takes the light away and frees its slot.
- `light` (Handle): From light.point

## light.set(light, opts)

Changes a light's colour, intensity, range, shadows or on/off.

Changes the fields given; the rest stay.
- `light` (Handle): From light.point
- `opts` (table): What to change

```lua
light.set(lamp, {on = false})
```

## light.spot(opts) -> light, reason

Places a spot light (a cone); returns its id, or nil and why when every slot is full.

G837: light.point with a cone round `dir`: full light within `inner` degrees of the axis, fading to nothing at `outer` (both from the axis, at most 89). A street lamp's pool, a headlamp, a stage light. Range, inverseSquare, shadows, group and the editor's saved edits work as for light.point; light.set changes the cone (outer 0 makes it a point light again).
- `opts` (table): The light: every field of light.point, and the cone
- returns `light` (Handle|nil): For move, set and remove
- returns `reason` (string|nil): When the slots are full

```lua
local lamp = light.spot{pos = Vec(0, 6, 0), dir = Vec(0, -1, 0.2), inner = 30, outer = 45, color = Vec(1, 0.85, 0.6), intensity = 6, range = 14, inverseSquare = true}
```
