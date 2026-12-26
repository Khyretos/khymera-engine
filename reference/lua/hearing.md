# hearing

Noise that travels only through open ways - who hears a sound, how loud, and how alert they get.

Hearing (khy/Hearing.h, docs/DUNGEON_RULES.md "Noise and stealth", task 210). A level is cut into
zones joined by portals (doorways): open, closed (a door: 35 dB off), window (6 dB off) or sealed
(nothing through). A sound has a level in dB at 1 m; it reaches a listener along the quietest way
through the portals, losing 20 log10(distance) and a little to the air on the way. A listener hears
it when it is over its threshold (from a listening radius: 60 - 20 log10(radius)). The sound engine's
own path (AudioModule::soundPath) is used too when it knows the rooms. One hearing world is shared by
every script of the game.


## hearing.alert(id, heard, dt?) -> state, level, lastHeard

A listener's alert after what it heard this frame (calm, curious, alerted).

Pass the entry hearing.noise gave for it (or nil when it heard nothing) every frame: the alert rises
with how far over its threshold the sound was and falls slowly with time.

- `id` (integer): The listener
- `heard` (table|nil): Its entry from hearing.noise, or nil
- `dt` (number, optional): Seconds since the last call
- returns `state` (string): calm, curious or alerted
- returns `level` (number): 0..1
- returns `lastHeard` (Vec): Where the last sound seemed to come from

```lua
local state, level, from = hearing.alert(7, heard[7], dt)
```

## hearing.clear()

Removes every zone, portal, listener and alert.

A new level.

```lua
hearing.clear()
```

## hearing.forget(id)

Removes a listener (and its alert).

A foe that is down.
- `id` (integer): The listener

```lua
hearing.forget(7)
```

## hearing.grid(rows, cell?, opts?) -> zones, portals

Builds the zones and portals from a map of letters (a generated layout's map).

Every open cell belongs to a zone; '#' is rock; the letters named become portals between zones.
Replaces what was there. Defaults: open "+", closed "123456789&", window "w!", sealed "$=".

- `rows` (string[]): The map's rows (gen.run's r.map)
- `cell` (number, optional): Metres a cell (> 0)
- `opts` (table, optional): Which letters are which portal
- returns `zones` (integer): How many zones
- returns `portals` (integer): How many portals

```lua
local r = gen.run("dungeon", {seed = 42, tier = "hard"})
hearing.grid(r.map, 4)
```

## hearing.listen(id, pos, opts?)

Places (or moves) a listener - a guard, a foe.

Call again each time it moves; the threshold stays.
- `id` (integer): Your number for it
- `pos` (Vec): Its ears
- `opts` (table, optional): How well it hears

```lua
hearing.listen(7, guardPos + Vec(0, 1.6, 0), {radius = 14})
```

## hearing.noise(pos, dB, opts?) -> heard

A sound now - who hears it, loudest first.

Each entry: id (the listener), level (dB where it is), over (dB over its threshold), from (where it
seems to come from: the last portal on the way), path (metres), portals (how many on the way),
direct (in the same zone). Only listeners that hear it are listed.

- `pos` (Vec): Where the sound is
- `dB` (number): Its level at 1 m (a knock 80, a bomb 110)
- `opts` (table, optional): Options
- returns `heard` (table): {{id, level, over, from, path, portals, direct}}

```lua
for _, h in ipairs(hearing.noise(doorPos, 80)) do print(h.id, h.over) end
```

## hearing.portal(opts) -> portal

Joins two zones with a doorway.

A doorway, door or window between zones a and b at pos.
- `opts` (table): The portal
- returns `portal` (integer): Its number

```lua
local door = hearing.portal{a = hall, b = cellar, pos = Vec(5, 0, 0), state = "closed"}
```

## hearing.portals() -> portals

Every portal and its state.

For debug drawing and the log.
- returns `portals` (table): {{pos, state, a, b}}

```lua
for _, p in ipairs(hearing.portals()) do print(p.state) end
```

## hearing.set(portal, state) -> portal

A door opened, closed or broken - by number or the portal nearest a position.

Changes one portal's state.
- `portal` (integer|Vec): Its number, or a position (the nearest portal)
- `state` (string): open, closed, window or sealed
- returns `portal` (integer): The portal changed

```lua
hearing.set(doorPos, "open")
```

## hearing.zone(opts) -> zone

Adds a box zone (a hand-made level).

A room as a box; zones are numbered from 0 in the order added.
- `opts` (table): The box
- returns `zone` (integer): Its number

```lua
local hall = hearing.zone{lo = Vec(-5, 0, -5), hi = Vec(5, 4, 5), name = "hall"}
```

## hearing.zoneAt(pos) -> zone

The zone a position is in, or nil.

In a grid world the cell's zone; else the first box that holds it.
- `pos` (Vec): A position
- returns `zone` (integer|nil): Its number

```lua
local z = hearing.zoneAt(player.position())
```
