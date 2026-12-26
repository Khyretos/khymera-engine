# impact

How a hit feels - shake by force, hit-stop, speed lines, a flash, particles and a sound from one call.

One call per hit (khy/ImpactFeedback.h, docs/IMPACT.md; Kees 2026-11-29: "the hits don't sound or feel impactful").
The kind of hit picks the amounts, the force (0..1) scales them: camera shake, a short hit-stop (the game almost
stops for a few hundredths of a second so the blow reads), radial speed lines, a light flash, a particle effect
and a sound event at the hit. Built-in kinds: blunt, slap, bullet, blast, break; impact.define changes them or adds
a game's own. The player's Reduce motion setting turns the shake and the lines off; impact.scale is for a game's
own "screen shake" setting.


## impact.define(kind, settings)

Changes or adds a kind of hit; fields left out keep their value.

Every amount is at force 1. shake 0..1 and shake_seconds; hit_stop (real seconds, 0..0.5) at hit_stop_speed
(the game's speed meanwhile, 0.05) above hit_stop_from (force); lines 0..1 and lines_seconds; flash (a light's
intensity) and flash_range; kick (degrees, 0..15: the view jolts away from the face hit, along impact.hit's
normal, and springs back), kick_seconds and fov_punch (degrees wider at the jolt's peak); fx and sound (names, or
false for none). A new kind starts as blunt.

- `kind` (string): The kind's name
- `settings` (table): Any of the fields above

```lua
impact.define("slap", { shake = 0.5, hit_stop = 0.12, lines = 0.8 })
```

## impact.get(kind) -> settings

A kind's fields, or nil.

The kind's settings as impact.define takes them.
- `kind` (string): The kind
- returns `settings` (table|nil): Its fields

## impact.hit(opts) -> did

One hit at a spot; returns what it did (shake, hit_stop, lines, flash).

Shakes the camera, holds the game a moment, shows speed lines, flashes a light, plays the kind's particle effect
and sound at the hit, each by the kind's amount times force. fx = false or sound = false leaves those out (a
game that plays its own).

- `opts` (table): The hit
- returns `did` (table): {shake, hit_stop, kick, lines, flash}: the amounts used

```lua
impact.hit{ at = hit.pos, normal = hit.normal, force = 0.8, kind = "blunt" }
```

## impact.kinds() -> names

The names of every kind.

The built-in kinds and the ones a game defined.
- returns `names` (string[]): {"blast", "blunt", ...}

## impact.lines(strength, seconds?, viewer?)

Speed lines on their own (a throw, a dash), strength 0..1 for seconds.

Radial lines from the screen's edges, fading out over seconds. Off with Reduce motion.
- `strength` (number): 0..1
- `seconds` (number, optional): How long
- `viewer` (number|number[], optional): Split screen: whose views

## impact.scale(scales?) -> scales

Turns all shake, hit-stop, lines, flash or particles up or down (0..2); returns them.

For a game's own setting. Each scale multiplies every kind's amount; with no table it only reads them.
- `scales` (table, optional): Any of shake, hit_stop, lines, flash, fx (0..2)
- returns `scales` (table): The scales now

```lua
impact.scale{ shake = 0.5 }
```

## impact.speed(player?) -> speed

A player's speed now - 1, or a split-screen hit-stop's speed.

In split screen impact.hit does not slow the game; each player it names gets a short stop instead. A game's player
code multiplies its animation and movement by this (C++: ScriptModule::impactSpeed). With one view it is always 1
(the whole game slows instead).

- `player` (number, optional): 1..4
- returns `speed` (number): 0.05..1

```lua
local dt = dt * impact.speed(2)
```
