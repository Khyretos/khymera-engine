# zone

Trigger areas - boxes, spheres and capsules that tell when something goes in, stays in and comes out.

Trigger areas (khy/Zones.h, docs/ZONES.md). A zone watches the player, the physics bodies and the crowd's agents
(kinds "player", "body" and "agent") and calls your functions when one goes in (onEnter), stays in (inside, every
frame) and comes out (onLeave); the ZoneEnter and ZoneLeave hooks fire too. No per-frame test in your script. A thing
that moves further than the zone is wide in one frame still gets its Enter and Leave. The editor's Zones panel draws
every zone and lets you move and resize them (saved in zones.json).


## zone.add(opts) -> id, reason

Makes a trigger area; returns its id, or nil and why.

Makes a zone and starts watching. A box is size wide, tall and deep (turned by yaw); a sphere has a radius; a capsule is upright, radius wide and height tall with round ends. who limits which kinds count ("player body"). The editor can move or resize a zone with this name (zones.json) and that takes the place of pos, size and the rest.
- `opts` (table): The zone
- returns `id` (integer|nil): For the other zone functions
- returns `reason` (string|nil): When there are too many zones (4096)

```lua
local door = zone.add{name = "door", pos = Vec(0, 1, 2), size = Vec(2, 2, 2), who = "player",
  onEnter = function(e) print("open") end,
  onLeave = function(e) print("shut") end}
```

## zone.count(id) -> n

How many things are inside a zone.

The number of things inside the zone now.
- `id` (integer): The zone
- returns `n` (integer): How many

## zone.find(name) -> id

The id of the zone with that name, or nil.

Finds the first zone with that name (the editor's too).
- `name` (string): The zone's name
- returns `id` (integer|nil): The zone, or nil

## zone.has(id, kind, thing?) -> inside

Is that thing inside the zone?

True when the thing of that kind and id is inside the zone.
- `id` (integer): The zone
- `kind` (string): player, body or agent
- `thing` (integer, optional): Its id (the player is 1)
- returns `inside` (boolean): Whether it is inside

## zone.inside(id) -> things

What is inside a zone now, as a list of {kind, id}.

Everything inside the zone this frame. Each entry has zone, name, kind and id like the events.
- `id` (integer): The zone
- returns `things` (table): A list of tables with kind and id

## zone.list() -> ids

Every zone's id, oldest first.

The ids of all the zones there are.
- returns `ids` (table): A list of ids

## zone.remove(id)

Removes a zone this script made.

Takes a zone away. Things inside it just stop being inside, with no Leave.
- `id` (integer): From zone.add

## zone.set(id, opts)

Changes a zone's place, size or shape; fields you leave out stay.

Moves, resizes or reshapes a zone. A thing that is no longer inside gets its Leave at the next frame.
- `id` (integer): From zone.add
- `opts` (table): The same fields as zone.add (pos, size, radius, height, yaw, shape, who, name)

## zone.track(kind, id, where)

Lets zones watch a thing of yours: a function that says where it is, asked every frame.

A C++ game hands the zones its player; a Lua-only game says where its player (or an enemy) is with this. kind is any word ("player" is the usual one); a zone's who filter names kinds. Tracking the same kind and id again replaces the function. At most 1024 things.
- `kind` (string): player, or any word you like
- `id` (integer): Its id (1 for the player)
- `where` (function): function() return Vec end: where it is now

## zone.untrack(kind, id)

Stops watching a thing you tracked.

Stops asking where the thing is. If it was inside a zone it gets its Leave at the next frame.
- `kind` (string): As given to zone.track
- `id` (integer): As given to zone.track
