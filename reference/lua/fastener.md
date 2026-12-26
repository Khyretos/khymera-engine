# fastener

Nails, screws, bolts, straps and glue that hold breakable pieces and give.

A fastener holds the breakable piece it sits on to the piece behind it, or to the world (khy/Fasteners.h). While
the object is whole its bonds hold it; once the piece breaks loose it hangs on its fasteners: one nail is a pivot it
swings on, a strap a short band, a bolt or glue holds it fixed. Each step the pull on it is measured: along its axis
a nail or screw creeps out bit by bit past its strength, across it shears; bolts, straps and glue give at once. The
FastenerLetGo(id, f) hook says when one lets go. Defaults from timber design tables: a nail 600 N out, 900 N across.


## fastener.add(desc) -> id

Drives a fastener in there; returns its id, or nil when no breakable piece is there.

pos is on the held piece's face, axis the way it goes in (from that piece into what holds it). What it goes into
is the piece its shank reaches, of any breakable, or the world.

- `desc` (table): The fastener
- returns `id` (integer|nil): The fastener, or nil

```lua
local nail = fastener.add({ kind = "nail", pos = Vec(0, 1.2, 0.07), axis = Vec(0, 0, -1) })
```

## fastener.get(id) -> f

A fastener's kind, place, how far out and how loaded it is.

load is this step's pull over what it holds (past 1 it gives); holding is false once it let go.
- `id` (integer): The fastener
- returns `f` (table|nil): {kind, pos, axis, pull, load, strength, shear, holding, into_world}

```lua
local f = fastener.get(nail)
```

## fastener.near(pos, radius?) -> ids

The fasteners still holding within radius of a point, nearest first.

For a claw hammer, a crowbar or a pair of cutters looking for one to work on.
- `pos` (Vec): Where to look
- `radius` (number, optional): m
- returns `ids` (table): {id, ...}

```lua
local ids = fastener.near(player.hand(1), 0.1)
```

## fastener.pull(id, amount) -> out

Pulls a fastener out by an amount; true when that let it go.

A claw hammer's tug pulls 0.2 to 0.3 of a nail; at 1 it is out and the FastenerLetGo hook runs.
- `id` (integer): The fastener
- `amount` (number): 0..1
- returns `out` (boolean): true when it came out

```lua
if fastener.pull(nail, 0.25) then audio.play(clink) end
```

## fastener.release(id) -> ok

Lets a fastener go now (a cut strap); true when it was holding.

The FastenerLetGo hook runs.
- `id` (integer): The fastener
- returns `ok` (boolean): true when it was holding

```lua
fastener.release(strap)
```

## fastener.remove(id)

Takes a fastener away without the FastenerLetGo hook.

For tidying up a level.
- `id` (integer): The fastener

```lua
fastener.remove(nail)
```
