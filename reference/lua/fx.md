# fx

Particle effects by name - sparks, smoke, rain, dust; one-shots or running ones.

Particle effects from the effect library (docs/PARTICLE_EFFECTS.md lists them; recipe
effects.lua). One-shot bursts with fx.play, running effects with fx.start/move/stop. A script's
running effects stop when it reloads. Every function that takes a spot also takes options:
normal, velocity, scale and floor.


## fx.count() -> n

How many running effects this script has.

The number of effects this script started (fx.start) and has not stopped.
- returns `n` (integer): Running effects

## fx.define(name, effect) -> ok, reason

Adds an effect of your own (a Lua table shaped like the YAML); true, or nil and why.

Adds (or replaces) an effect in the library from a Lua table with the same fields as an effect in the YAML files (docs/PARTICLE_EFFECTS.md).
- `name` (string): The effect's name
- `effect` (table): Its emitters and settings
- returns `ok` (boolean|nil): True when added
- returns `reason` (string|nil): What is wrong with it

## fx.flames(look) -> now

How every flame looks (core, edges, noise, flicker, heat haze); returns the look now.

Sets how every flame looks (glow layers with `flame`, such as the built-in fire, campfire and
torch; docs/PARTICLE_EFFECTS.md "Flames"). Fields left out keep their value; with no table it
only returns the look. noise 0..1 (how torn and flickery the outline is, 0.65), core 0..1 (how
white-hot the core is, 0.75), edge 0..1 (how deep red the edges go, 0.7), flicker (x how fast the
noise rises, 1), haze 0..1 (the heat haze, 0.6; the player's Heat haze setting scales it),
hazeSize (x the flame, how far the haze reaches, 1.6).

- `look` (table|nil): Any of noise, core, edge, flicker, haze, hazeSize
- returns `now` (table): The look now, every field

## fx.move(id, pos, opts?)

Moves a running effect (and changes its options).

Moves an effect started with fx.start, for a torch carried about or sparks off a moving car.
- `id` (Handle): From fx.start
- `pos` (Vec): Where it is now
- `opts` (table, optional): normal, velocity, scale, floor (as fx.play)

## fx.names() -> names

The names of every effect in the library.

Every effect name fx.play and fx.start know, the game's own fx.define ones too.
- returns `names` (string[]): Effect names

## fx.play(name, pos, opts?) -> ok, reason

Plays a one-shot effect at pos; true, or nil and why (an unknown name).

Fires an effect once (an explosion, a puff). It finishes by itself.
- `name` (string): An effect (fx.names())
- `pos` (Vec): Where
- `opts` (table, optional): Where and how big
- returns `ok` (boolean|nil): True when played
- returns `reason` (string|nil): When there is no such effect

```lua
fx.play("sparks", hit.pos, {normal = hit.normal, scale = 1.5})
```

## fx.prepare(...) -> known

Makes the effects now (while loading), not on the first fx call in play.

The particle pool and the effect library are made by the first fx.* call; that frame pays for it. Call it at the start; the names you pass are checked.
- `...` (string): Effects the game will use (fx.names())
- returns `known` (integer): How many of the names are effects

```lua
fx.prepare("torch", "campfire")
```

## fx.start(name, pos, opts?) -> id, reason

Starts a running effect at pos; returns its id, or nil and why.

Starts an effect that keeps going (smoke, a fire, rain) until fx.stop.
- `name` (string): An effect (fx.names())
- `pos` (Vec): Where
- `opts` (table, optional): normal, velocity, scale, floor (as fx.play)
- returns `id` (Handle|nil): For fx.move and fx.stop
- returns `reason` (string|nil): When there is no such effect

```lua
local smoke = fx.start("smoke", Vec(0, 0, -5))
```

## fx.stop(id)

Stops a running effect; what is already in the air finishes.

Stops emitting; particles already out finish their lives.
- `id` (Handle): From fx.start

## fx.wind(wind)

Sets the wind that drifts smoke and flakes, in m/s.

The wind the effects feel. The weather (weather.*) sets it too when its wind changes; the last one set wins.
- `wind` (Vec): Metres per second
