# surf

A surf spot's breaking waves - sets, peel, whitewater - the same for every player.

A surf spot (docs/SURF.md, khy/SurfWave.h): the open sea's swell plus breaking waves that come in sets,
stand up and peel along their crest. Everything is computed from the session's shared clock (net.time),
so every player sees the same waves and nothing about them is sent. The spot is a data file,
<game>/surf/<name>.surf.json, made and edited in the editor's View > Surf spot (live while the game runs).


## surf.board(name) -> ok, error

Loads surf/<name>.board.json, the board every surfer rides; returns true, or nil and why.

The board's feel (paddling, catching, pop-up, carving, falling off, the leash) is a data file the editor's
Surf spot view edits under Surfboard, live while the game runs. Surfers already in the water switch to it.

- `name` (string): The board's name (or a path ending in .json)
- returns `ok` (boolean|nil): True when it loaded
- returns `error` (string): Why not

```lua
surf.board("shortboard")
```

## surf.control(id, control)

Steers a surfer - paddle, turn or lean, pop up, bail.

Fields left out keep their value. popUp and bail are presses, used once by the next step; popUp only works with the wave caught (riderState.caught).
- `id` (number): From surf.rider
- `control` (table): {paddle = 0..1, turn = -1..1 (+ right), popUp = bool, bail = bool}

```lua
surf.control(me, {paddle = input.axis("move_y"), turn = input.axis("move_x"), popUp = input.pressed("jump")})
```

## surf.crests(t?) -> list

The breaking waves on their way in, seaward first.

index is the wave's number in the schedule (the same on every machine); travelled is metres from where it rose; along is where its crest is now, metres from the peak along the waves' travel (+ towards the beach); breaksAt the clock time its peel starts.
- `t` (number, optional): Seconds on the shared clock (default now)
- returns `list` (table): {{index, height, travelled, along, breaksAt}, ...}

```lua
for _, c in ipairs(surf.crests()) do print(c.index, c.height) end
```

## surf.face(pos, t?) -> face

What the water does at a point - height, slope, flow, which wave, broken or not, the lip.

stage: 0 rising, 1 pitching at the break line, above 1 broken there. toPeel: metres along the crest to
the peel, + still unbroken (the shoulder), - already broken. lip 0..1: how far the lip is thrown out.

- `pos` (Vec): Where
- `t` (number, optional): Seconds on the shared clock (default now)
- returns `face` (table): {height, normal, flow, wave, waveHeight, steepness, stage, toPeel, onFace, broken, lip}

```lua
local f = surf.face(board.pos)
if f.onFace and not f.broken then print("riding, " .. f.toPeel .. " m ahead of the peel") end
```

## surf.height(pos, t?) -> height

The water's height at a point, swell and breakers, at the shared clock or a given time.

Also surf.height(x, z [, t]). 0 before surf.load.
- `pos` (Vec): Where (x and z count)
- `t` (number, optional): Seconds on the shared clock (default now)
- returns `height` (number): Metres

```lua
local y = surf.height(board.pos)
```

## surf.load(name) -> ok, error

Loads surf/<name>.surf.json and uses it; returns true, or nil and why.

The game's written folder is looked in first (the editor saves there), then the game's own.
- `name` (string): The spot's name (or a path ending in .json)
- returns `ok` (boolean|nil): True when it loaded
- returns `error` (string): Why not

```lua
assert(surf.load("reef"))
```

## surf.removeRider(id)

Takes a surfer out of the water.

The id is no longer valid afterwards (surf.riderState gives nil). A player leaving the beach.
- `id` (number): From surf.rider

## surf.rider(pos, heading?) -> id

Puts a surfer lying on their board on the water; returns its id.

The surfer is stepped every frame on the shared clock's waves: paddling, catching a wave, popping up,
riding and carving, wiping out with the board on its leash (docs/SURF.md). Steer it with surf.control.

- `pos` (Vec): Where (x and z count; it floats on the water)
- `heading` (number, optional): Degrees, from +x towards +z
- returns `id` (number): For surf.control, surf.riderState, surf.removeRider

```lua
local me = surf.rider(Vec(0, 0, 20), 0)
```

## surf.riderState(id) -> state

Where a surfer is and what they are doing, and what happened since the last call.

state: "paddling", "popping up", "riding" or "wipeout". events: "caught", "popup", "ride", "wipeout",
"surfaced", "recovered", "kickout" since the last call. rider is where the surfer is (away from the
board in a wipeout, at most the leash's length); under is the seconds left held under water.

- `id` (number): From surf.rider
- returns `state` (table|nil): {state, position, velocity, heading, speed, up, rider, caught, wave, rideTime, under, events}

```lua
local s = surf.riderState(me)
for _, e in ipairs(s.events) do if e == "wipeout" then audio.play("splash", s.rider) end end
```

## surf.time() -> t

The shared clock the waves follow (net.time).

The same number net.time gives; offline the game's own time.
- returns `t` (number): Seconds
