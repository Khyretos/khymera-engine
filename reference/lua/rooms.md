# rooms

Fits furniture and other pieces into rooms by their boxes, never into a wall

Every game's shared interior placement (khy/RoomFit.h): a room is its floor from wall face to wall face (what sticks
out of a wall, a window frame, already taken off), with keep-clear areas such as the floor in front of a door. Each
piece is its box seen from above. Pieces go in in the order given, so what one gets depends only on the rooms and the
pieces before it, never on anything else in the level. A piece against a wall turns its back to the wall nearest
where it should go; a free-standing one stays as given and is turned a quarter only when it fits no other way. What
can't fit is left out and the result says why. Ideas from interior layout work (Merrell, Schkufza and Koltun 2011,
"Interactive Furniture Layout Using Interior Design Guidelines": clearance, walkways, pieces facing away from walls;
Yu et al. 2011, "Make It Home"); written anew.


## rooms.fit(spec) -> result

Places pieces in rooms by their boxes; says where each went and why any can't go in.

rooms: a list of {id, min, max (Vecs: the floor's corners, x and z used), keepClear = {{min, max}...}}.
items: a list of {id (the piece's UUID), size (Vec: its box, x and z used), at (Vec: where it should go), room (an
id; left out: the room holding `at`), turns (true: quarter turns may be tried), againstWall (its back to a wall)}.
gap (0.25 m) is kept to the walls where there is room for it, down to tight (0.005 m) for a piece that only just
fits; clearance (0.03 m) between pieces and to a keep-clear area; step (0.05 m) is the grid a free spot is looked
for on. Each placed piece: {id, room, pos (its centre, at `at`'s height), quarter (0..3), yaw (90 x quarter
degrees, +z turning toward +x, as breakable.box{yaw} takes it)}.

- `spec` (table): {rooms, items, gap, tight, clearance, step}
- returns `result` (table): {placed = {{id, room, pos, quarter, yaw}...}, rejected = {{id, why}...}}

```lua
local r = rooms.fit {
  rooms = { { id = "living", min = Vec(-3.6, 0, -2.3), max = Vec(-1.3, 0, 2.3),
              keepClear = { { min = Vec(-2.2, 0, 0.8), max = Vec(-1.3, 0, 1.7) } } } },
  items = { { id = "0981c981-013e-40ae-93cd-539d795a6241", size = Vec(1.83, 1.06, 1.13), at = Vec(-2.9, 0, -1.4), againstWall = true } } }
for _, p in ipairs(r.placed) do print(p.id, p.pos, p.yaw) end
for _, x in ipairs(r.rejected) do print(x.id .. " left out: " .. x.why) end
```

## rooms.useSpot(spec) -> target

Gives the strip a piece is used from (a bed's long sides, a sink's front) as a target.

side "front": the strip `depth` (0.6 m) deep before the side `front` (a Vec, x and z) points to; "long": both long
sides (a bed is got into from either); "any": all round (a table). The target keeps the piece's own box, so
rooms.walk also asks for the piece to be in sight.

- `spec` (table): {id, kind, min, max, side, front, depth}
- returns `target` (table): {id, kind, min, max, piece = {min, max}}

```lua
local sink = rooms.useSpot { id = "sink-uuid", kind = "sink", min = Vec(2.7, 0, 0.05), max = Vec(3.5, 0, 0.55), side = "front", front = Vec(0, 0, 1) }
```

## rooms.walk(spec) -> result

Checks a person can walk from the way in to every room and every piece they use.

The walk check every building's placing runs (khy/WalkReach.h, task 156m; Kees 2026-12-06: "you should be able to get
to all the places walking ... if you put a bed, I should be able to get to the bed and lie on the bed"). The floor is a
grid of `cell` (0.1 m) squares; each solid {id, min, max, fixed} (Vecs, x and z used) is grown by the walker's
`radius` (0.3 m), so a gap narrower than a body is no way through and nobody squeezes past a corner. The walk starts
at each of `entrances` (Vecs: the front door's step, a stair's top) and floods the floor. Each target {id, kind, min,
max, piece = {min, max}} is reached when a square inside it is reached (and, with a piece, the piece is in sight
from it, no wall between). For one that isn't, `blockedBy` names the one solid that alone closes the way: the pieces
first, the nearest first, then the solids marked fixed (the walls). explain = false skips that (faster, for a
placing loop that only counts).

- `spec` (table): {min, max, cell, radius, entrances = {Vec...}, solids = {{id, min, max, fixed}...}, targets = {{id, kind, min, max, piece, group}...}, explain} (targets with the same group count as one: reached when any of them is, as a room of many squares)
- returns `result` (table): {ok, unreached, share (of the free floor reached), targets = {{id, kind, reached, covered (reached, or another of its group is), walk (m), pos | blockedBy}...}} (unreached counts a group once)

```lua
local bed = rooms.useSpot { id = "bed-uuid", kind = "bed", min = Vec(6.4, 0, 0.05), max = Vec(7.9, 0, 2.05), side = "long" }
local r = rooms.walk { min = Vec(-0.5, 0, -0.8), max = Vec(8.3, 0, 6.3), entrances = { Vec(1, 0, -0.6) },
  solids = { { id = "south wall", min = Vec(1.4, 0, -0.05), max = Vec(8.05, 0, 0.05), fixed = true },
             { id = "bed-uuid", min = bed.piece.min, max = bed.piece.max } },
  targets = { { id = "bedroom", kind = "room", min = Vec(5.05, 0, 0.05), max = Vec(7.95, 0, 2.95) }, bed } }
for _, t in ipairs(r.targets) do if not t.reached then print(t.kind .. " blocked by " .. t.blockedBy) end end
```
