# nav

Pathfinding - a navmesh from the level, paths, area costs, links and moving obstacles.

Navigation (Recast/Detour, khy/ai/NavMesh.h, docs/AI.md "Navigation"). nav.build makes a
navmesh from every static body in the level (scenes, terrain, physics.box{static = true});
then paths go round walls, climb steps, take jumps and ladders you link, and avoid
obstacles you add while the game runs. Ground can cost more (mud, water) so paths prefer
roads. Everything but nav.build and nav.cost needs a navmesh.


## nav.build(opts?) -> ok, info

Builds the navmesh from the level's static bodies; returns true and info, or nil and why.

The agent's size decides where it fits. info is {polygons, triangles, tiles, ms, links}.
Building again replaces the mesh (and the crowd on it). areas give ground a name for
nav.cost; links are jumps, ladders and drops.

- `opts` (table, optional): The agent and the mesh
- returns `ok` (boolean|nil): true when built
- returns `info` (table|string): {polygons, triangles, tiles, ms, links}, or why not

```lua
local ok, info = nav.build{radius = 0.4, links = {{from = Vec(0, 0, 5), to = Vec(0, 2, 7), kind = "jump"}}}
print(ok, info.polygons, info.ms)
```

## nav.cost(area, cost)

What a metre of an area costs a path (1 plain ground, 3 mud, 50 only as a last resort).

Areas are named in nav.build's areas. Can be set before or after building.
- `area` (string): The area's name
- `cost` (number): 0.01..10000

```lua
nav.cost("mud", 3)
```

## nav.debris(opts?) -> in, waiting

Resting rubble goes into the navmesh as obstacles; out again when it moves or goes.

The navmesh is built from static bodies, so loose pieces (a wall's slabs after a blast) are not in it and
paths run into them. With a table it turns on: every `every` seconds the moving bodies at rest inside from..to
whose wider side is at least `size` and that stand at least `step` high go in as box obstacles (biggest first,
up to `count`); a piece that moves more than `moved` or goes comes out (one only bumped awake stays in).
false turns it off and takes them out. With nothing it returns how many are in and how many wait (count
reached or the navmesh's queue full).
Needs a dynamic navmesh; the obstacles count towards its 256. Kept across nav.build (they go into the new mesh).

- `opts` (table|boolean, optional): The look (on), false (off), or nothing (the counts)
- returns `in` (integer|nil): Pieces in the navmesh now (only with no argument)
- returns `waiting` (integer|nil): Pieces that pass but are not in (only with no argument)

```lua
nav.debris{size = 0.6, step = 0.35, count = 96}
local inMesh, waiting = nav.debris()
```

## nav.move(from, to) -> pos

Where sliding along the ground from one point towards another ends.

Like walking into a wall at an angle; for moving a character by hand.
- `from` (Vec): On the mesh
- `to` (Vec): Where it wants to be
- returns `pos` (Vec): Where it ends up

## nav.nearest(pos, reach?) -> point

The closest point on the mesh, within reach (2 m), or nil.

For snapping a click or a spawn point onto walkable ground.
- `pos` (Vec): A point
- `reach` (number, optional): Metres to look (default 2)
- returns `point` (Vec|nil): On the mesh, or nil

## nav.obstacle(opts) -> id, reason

Adds a box or post paths go round from the next frame; returns its id, or nil and why.

A box {pos (its middle), size, yaw degrees} or a post {pos (its foot), radius, height}. Needs
a dynamic navmesh. 256 per script (ScriptModule::maxNavObstaclesPerScript).

- `opts` (table): The obstacle
- returns `id` (integer|nil): For nav.remove
- returns `reason` (string|nil): Why it was refused

```lua
local cart = nav.obstacle{pos = Vec(3, 0, 2), size = Vec(2, 1.5, 1), yaw = 30}
```

## nav.path(from, to) -> points, partial, links

The way from one point to another as corner points, or nil when either is off the mesh.

The second result is true when it only gets close (the goal can't be reached); the third
lists the corners where a link (jump, ladder) starts, which ends at the next corner.

- `from` (Vec): Start
- `to` (Vec): Goal
- returns `points` (Vec[]|nil): Corners, start to goal
- returns `partial` (boolean|string): Only gets close (or why there's no path)
- returns `links` (integer[]): Corner numbers where links start

```lua
local points = nav.path(models.position(guard), Vec(10, 0, 4))
```

## nav.random(centre, radius) -> point

A reachable point about that far from a centre, or nil (for wandering).

The same points every run (seeded), so replays and bots stay the same.
- `centre` (Vec): Around here
- `radius` (number): Metres, 0.1..500
- returns `point` (Vec|nil): A point, or nil

```lua
crowd.go(sheep, nav.random(Vec(0, 0, 0), 20) or Vec(0, 0, 0))
```

## nav.ready() -> ready

True when there is a navmesh.

After a nav.build that worked.
- returns `ready` (boolean): A navmesh exists

## nav.remove(id)

Removes an obstacle this script added.

Paths can go through again from the next frame.
- `id` (integer): From nav.obstacle

## nav.stuck(key, pos, trying?, opts?) -> stuck, times

True on the frame a walker trying to move got under 1 m in the last second (it is stuck).

One watch per key and script. Call it every frame with where the walker's body is and whether it is trying to
move (it has a path). After it says true it starts over, so a walker that stays stuck is told again a window
later, not every frame. Then ask for a new path (nav.debris may have put the heap in by now), hop or give up.
nav.stuck(key, false) forgets the key.

- `key` (any): The walker: a number or a string
- `pos` (Vec|boolean): Where its body is now; false forgets the key
- `trying` (boolean, optional): It wants to move (it has a path or a goal)
- `opts` (table, optional): The window
- returns `stuck` (boolean): True on the frame it counts as stuck
- returns `times` (integer): How often it was stuck since the key was new

```lua
if nav.stuck(npc.id, npc.pos, npc.path ~= nil) then npc.path = nav.path(npc.pos, npc.goal) end
```

## nav.walkable(from, to) -> clear, fraction

Whether a straight walk from one point to another stays on the mesh, and how far it gets.

The fraction is 0..1 of the way.
- `from` (Vec): Start
- `to` (Vec): End
- returns `clear` (boolean): The whole way
- returns `fraction` (number): How far it gets, 0..1
