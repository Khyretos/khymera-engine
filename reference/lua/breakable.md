# breakable

Objects that really break - stone, glass, wood, ice and iron boxes and balls.

Breakable objects (docs/BREAKABLES.md). By default they are rigid pieces on Jolt held together by
bonds that break under impacts, with every call here (joints, structures, save and load). A game
that also has FEMFX can make soft-body FEM breakables that bend and dent before they crack: box or
ball with femfx = true, or for every box and ball with Game settings > Breaking > "Script breakables
bend (FEMFX)" (game.json "physics": {"breakables": "femfx"}). Both kinds live side by side and the
calls that take an id serve both; the Jolt-only ones (joints, structure, save, pin...) refuse a FEMFX
id. breakable.femfx() says whether FEMFX is there. The Break hook runs when one breaks. At most 64
per script.


## breakable.atRest(ids) -> atRest, awake

Whether every piece of breakables and their crumbs is at rest, and how many are awake.

G487: a wrecked house may go back to its static stand-in (breakable.save + bakeStatic) once it has settled. Asleep
bodies are at rest; a static (fixed) piece always is. Ids no script made count as at rest.

- `ids` (table): An id from breakable.box or breakable.structure, or a list of them
- returns `atRest` (boolean): True when nothing of them is awake
- returns `awake` (integer): Bodies awake now

```lua
dormancy.rest(houseBuilding, breakable.atRest(houseId))
```

## breakable.bakeStatic(ids?, file, options?) -> triangles, pieces, card, why

Writes breakables as drawn now into one static OBJ, to show a house without its bodies.

G430: the triangles of the breakables given (one id, a list, or nil for all) as they are drawn now, loose pieces
where they lie, in world space, one mesh a colour and picture (a textured piece's bricks and roof tiles keep their
picture, copied beside the OBJ; G430a), written to `file` in the game's folder (.obj added). For a house asleep or far away: breakable.save keeps the pieces, this file is what is shown instead of
them. They must have been drawn once (the frame after they are made).
G487: with `{card = true}` an impostor card of it is written beside the OBJ (<name>.impostor.json and two pictures, by
the engine's CPU baker): the model loaded from the OBJ is drawn as that one card once it fills under `cardAt` of the
view's height (times the detail distance), stepping over the mesh levels under that size, like a pack model's baked card
(docs/LOD.md "Impostors"). A model and its card are loaded once per name: write a wreck baked again under a new name.

- `ids` (table, optional): An id, a list of ids, or nil for every breakable
- `file` (string): A name inside the game's folder (no ..)
- `options` (number|table, optional): The ratio (under 1: simplified to about that share of the triangles, a far stand-in, G487), or {ratio = 1, card = false, cardFrames = 6 (2..16 views a side), cardSize = 64 (16..256 pixels a view), cardAt = 0.12 (0..0.2 of the view's height; 0 = the engine's switch, after the mesh levels)}
- returns `triangles` (integer): Triangles written; nil when none
- returns `pieces` (integer): Pieces they came from (or why not, when triangles is nil)
- returns `card` (boolean): Only when a card was asked: whether it was written
- returns `why` (string): Only when the card could not be written: why

```lua
breakable.save({ house }, "house3_wreck")
local tris = breakable.bakeStatic({ house }, "hlod/house3_wreck")
local far = breakable.bakeStatic({ house }, "hlod/house3_wreck_far", { ratio = 0.3, card = true, cardAt = 0.12 })
```

## breakable.ball(opts) -> id, reason

A thrown ball that can break things and be broken; returns its id, or nil and why.

A ball (iron by default) that can be thrown at breakables. On Jolt it is round pieces that roll; on FEMFX (femfx = true) a soft ball.
- `opts` (table): The ball
- returns `id` (Handle|nil): The breakable's id
- returns `reason` (string|nil): When the FEMFX scene is full

## breakable.blast(pos, radius, impulse?, push?, dir?) -> broken

An explosion at pos that breaks bonds, and with push throws the loose pieces away.

Breaks bonds of rigid breakables within radius, as an explosion would. With push, the pieces that came loose are
thrown away from pos (push m/s at the centre, less towards the edge); other bodies aren't pushed (use
physics.impulse for those). A charge with push that has an object's piece within its reach (0.65 x radius, or
{reach = m} as the 5th argument) bursts that object: its core goes out whole, both ways, even from the ground
a little way off a wall (smaller the further off).

- `pos` (Vec): Centre of the blast
- `radius` (number): Metres, above 0 and at most 100
- `impulse` (number, optional): Strength, newton-seconds
- `push` (number, optional): How fast loose pieces are thrown, m/s at the centre (0..100)
- `dir` (Vec, optional): The way the freed pieces go (a hammer's swing), spread a little round it. Without: out of the object (a charge on a wall's face throws them out the far face; one inside, out of both faces). Or a table {dir = Vec, reach = m}
- returns `broken` (integer): How many bonds broke

```lua
breakable.blast(pos, 3)
for _, b in ipairs(nearby) do physics.impulse(b, (physics.position(b) - pos):normalized() * 50) end
```

## breakable.box(opts) -> id, reason

A box that breaks (stone, glass, wood, ice, iron); returns its id, or nil and why.

A breakable box. The material picks its weight, strength, look and default fracture pattern.
It can't break for the first arm seconds, so it can settle where it was placed.

- `opts` (table): The box
- returns `id` (Handle|nil): The breakable's id
- returns `reason` (string|nil): When the physics world is full

```lua
local wall = breakable.box{pos = Vec(0, 1, -4), size = Vec(2, 2, 0.3), material = "glass"}
```

## breakable.broken(id) -> broken

True once it has broken into more than one piece.

Whether the breakable has broken.
- `id` (Handle): From breakable.box or ball
- returns `broken` (boolean): More than one piece

## breakable.char(id, pos?, radius?, amount?) -> n

Burns a breakable's pieces round a spot, in their colours; breakable.save keeps it.

The pieces whose middles are within radius of pos (world) go darker toward charcoal, up to amount (0..1) at the
spot and less toward the edge; a piece keeps the most it ever had, and a piece broken off it later is as burnt.
It is in the pieces' colours, not a decal, so it shows where decals are off (phones). Call it as a fire spreads
(a little more each time), then breakable.save the wreck: it loads already burnt. With only the id: how many of
its pieces are burnt (0.3 or more).

- `id` (Handle): From breakable.box or breakable.structure
- `pos` (Vec, optional): The fire's middle (world)
- `radius` (number, optional): m round it
- `amount` (number, optional): 0..1 at the middle (default 1, charcoal)
- returns `n` (integer): Pieces darkened now (with only the id: pieces burnt)

```lua
breakable.char(house, Vec(2, 1, 0), 3, 0.8) -- the fire's reach, after a minute
```

## breakable.count() -> n

How many breakables scripts have made.

The number of breakables made by scripts and not removed.
- returns `n` (integer): Breakables

## breakable.crack(settings?) -> settings

How breakable.hit cracks things, each setting with its label, meaning and range.

With a table, changes the settings it names (spot, width, widen, hits, open, tilt, burst, spall, cut, maxThrough;
a value outside its range is an error). Always returns every setting as {value, label, hint, min, max}, to
show in a settings panel with its tooltip.

- `settings` (table, optional): e.g. {hits = 5, burst = 9}
- returns `settings` (table): key -> {value, label, hint, min, max}

```lua
breakable.crack { hits = 5, width = 0.2 }
for key, s in pairs(breakable.crack()) do settings.add { key = "crack." .. key, kind = "slider", min = s.min, max = s.max, default = s.value, label = s.label, hint = s.hint } end
```

## breakable.dented(body) -> depth

How deep a plate is dented at its deepest, in metres.

0 for a body that is no plate.
- `body` (integer): A plate's body (breakable.plate)
- returns `depth` (number): Metres

## breakable.femfx() -> has

True when this game can make FEMFX breakables (box or ball with femfx = true).

Whether the game has FEMFX. Without it every breakable is rigid pieces on Jolt and femfx = true is ignored.
- returns `has` (boolean): FEMFX is there

```lua
if breakable.femfx() then breakable.box { pos = Vec(0, 1, -4), material = "iron", femfx = true } end
```

## breakable.flying(minSpeed?, resting?) -> pieces

The broken pieces flying faster than minSpeed now, for things a flying piece should hit.

Every loose piece of a rigid breakable moving faster than minSpeed m/s: where, how fast and how heavy.
Physics characters get the DebrisHit hook from the engine; use this for what isn't one (an AI walking a
nav mesh, a target). Chaos Buddies knocks people out with it (scripts/slap.lua shared.cb.debrisHit).

- `minSpeed` (number, optional): m/s
- `resting` (boolean, optional): true: every loose piece, lying still ones too (minSpeed is ignored): count a pile in a bin or a truck bed
- returns `pieces` (table): A list of {pos, velocity, speed, mass, radius, breakable}: kg, m (a ball of the piece's volume)

```lua
for _, p in ipairs(breakable.flying(4)) do
  if (p.pos - target):length() < 0.5 + p.radius then print("hit at", p.speed, "m/s") end
end
```

## breakable.gravity(times) -> times

Gravity times this for loose pieces of breakables made from now on.

1 is the world gravity. Above 1 rubble falls and settles faster and reads heavier.

- `times` (number): omit to only read
- returns `times` (number): the value now

## breakable.hanging() -> now, woken

Sleeping loose pieces with nothing under them now, and how many were woken.

Checks every piece: for logs and tests, not each frame. woken counts what breakable.supportedSleep has woken so far.

- returns `now` (integer): pieces asleep in the air now
- returns `woken` (integer): pieces woken so far

## breakable.hit(pos, dir, impulse?, reach?) -> result

A blow that cracks what it hits, deeper on the same spot, and breaks it out once through.

A sledgehammer, a pickaxe, a ram. Each hit cuts the material round it into real pieces (its own fracture
pattern) and opens the crack: the pieces in it are pushed in and tipped, so their broken faces show as dark
splits. Hitting the same spot again (within the crack settings' spot) makes the crack wider and deeper; after
`hits` hits it goes all the way through, and the next hit there breaks its pieces out and throws them along
dir. Nothing comes out before the crack is through. Works with or without fracture on the object. Tune it for
every script with breakable.crack.

- `pos` (Vec): Where it lands, on the surface
- `dir` (Vec): The way of the blow, into what is hit (need not be unit length)
- `impulse` (number, optional): How hard, newton-seconds: harder cuts more round the hit (0..1e9)
- `reach` (number, optional): Metres: how near pos a held piece must be (0..10)
- returns `result` (table|nil): {hits, depth (0..1 through), through, cut, cracked, flew, spalled (of flew, thrown back out of the hit face), breakable}, nil when nothing breakable is in reach

```lua
local r = breakable.hit(wall.pos, wall.normal * -1, 500000)
if r and r.flew > 0 then camera.shake(0.4, 0.3) end
```

## breakable.join_touching(id, parts, opts) -> made, byType, unknown

Ties every two touching parts of a structure with the joints a material map gives them.

Wherever two of the structure's parts touch (within gap m), the map gives the joint types for their two
materials: map["wood|stone"] (either order), else map["*"]. A point type (nail, screw, bracket, rebar) is a row
along the touch, one each spacing[type] m (one when spacing leaves it out); a surface type (plaster, glue, mortar)
is one over the face. The map is data: a game keeps it in a data file or its balance table, and the editor edits it
there. The same parts and map always make the same joints. Rigid structures only (khy/JoinTouching.h, G326).

- `id` (Handle): A breakable.structure
- `parts` (table): The parts list breakable.structure was given (pos, size, right, up, material)
- `opts` (table): {map = {["wood|wood"] = {"nail"}, ["*"] = {"plaster"}}, spacing = {nail = 0.3}, gap = 0.02, origin = Vec}: origin is where the parts' space sits in the world
- returns `made` (integer): How many joints it made
- returns `byType` (table): {type = how many} (a row of 4 nails counts 4)
- returns `unknown` (table): Type names the map gave that breakable.joint_types does not have

```lua
local made, byType = breakable.join_touching(house, parts, { map = { ["wood|wood"] = { "nail" }, ["*"] = { "plaster" } },
                                                             spacing = { nail = 0.3 }, origin = pos })
print(made, byType.nail)
```

## breakable.joint(id, opts) -> joint, reason

Ties two structure parts with a joint type (nail, screw, glue); it strengthens the bond.

One generic joint ties two parts with a strength from its type (breakable.joint_types). A point joint (nail,
screw, bracket, rebar) holds with N per joint at pos, a surface joint (plaster, glue, mortar) with Pa over the
face the parts share. The strength is added to the bond between the parts, so a part marked touching holds by
its joints alone. When the bond is overloaded its joints let go first (JointLetGo, reason "overload"); the bond
only gives if what is left cannot carry the load. A joint also lets go on its type's undo motion
(breakable.unjoint) and when its bond breaks some other way. Rigid structures only. Returns nil and a reason when it cannot (no such structure, part numbers out of range, no shared face still holding).

- `id` (Handle): A breakable.structure
- `opts` (table): The joint
- returns `joint` (integer|nil): The joint's id; nil when the parts share no bond
- returns `reason` (string|nil): Why not, when joint is nil

```lua
local nail = breakable.joint(wall, {type = "nail", a = 4, b = 1, pos = Vec(0.03, 0.6, -0.5)})
breakable.joint(wall, {type = "plaster", a = 4, b = 2})
```

## breakable.joint_get(joint) -> info

One joint's data, nil once it has let go.

The same table breakable.joints lists and the JointLetGo hook gets.
- `joint` (integer): From breakable.joint
- returns `info` (table|nil): {id, type, a, b, pos, count, pull, shear, surface}

```lua
local holding = breakable.joint_get(nail) ~= nil
```

## breakable.joint_type(opts)

Adds a joint type or changes one (only the fields you give change); made joints follow.

Data for the library: a game's own staple, a stronger nail. Strengths are never negative; undo must be pull, twist, pry or cut.
- `opts` (table): The type

```lua
breakable.joint_type{name = "staple", pull = 80, shear = 120, undo = "pry", tool = "pliers"}
```

## breakable.joint_types() -> types

The joint library: every type with its strength, undo motion and tools.

A list of {name, kind, model, pull, shear, undo, tool, tie, tie_tool}. kind is "point" (strength in N per joint)
or "surface" (Pa over the shared face). undo is the motion that lets it go (pull, twist, pry, cut) and tool the
tool that does it best; tie and tie_tool are how a construction mode makes it. Standard: nail, screw, bracket,
rebar, plaster, glue, mortar. The editor edits the same list (Level > Joints).

- returns `types` (table): The types

```lua
for _, t in ipairs(breakable.joint_types()) do print(t.name, t.undo, t.tool) end
```

## breakable.joints(id, part?) -> list

The joints still holding on a structure, or on one of its parts.

A list of {id, type, a, b, pos, count, pull, shear, surface}. pull and shear are what the joint adds (N; a surface joint Pa).
- `id` (Handle): A breakable.structure
- `part` (integer, optional): Only joints on this part (from 1)
- returns `list` (table): The joints

```lua
for _, j in ipairs(breakable.joints(wall, 4)) do print(j.type, j.pull) end
```

## breakable.load(file, pos?) -> ids, ms

Puts a baked wreck back, asleep, piece for piece; much quicker than breaking it again.

Reads a file breakable.save or the editor's Bake wreck wrote and rebuilds every breakable in it as it was:
the same pieces and cuts, the same bonds broken, the joints still holding, all asleep until something
touches them. With pos the first one goes there and the rest keep their places round it; without, they
are where they were baked. Returns their ids in the order they were saved.

- `file` (string): A name (levels/<name>.json) or a path in the game's folder
- `pos` (Vec, optional): Where the first breakable goes (nil: where it was)
- returns `ids` (table): The new ids in the order they were saved; nil when it could not
- returns `ms` (number): How long it took (or why not, when ids is nil)

```lua
local ids, ms = breakable.load("house_aftermath", origin)
house, slab = ids[1], ids[2]
```

## breakable.load_joint_types(path) -> ok, error

Loads a joints.json (rows of joint types) into the library.

Each row adds a type or changes the one with its name. Format {"joints": [{"name", "kind", "model", "pull", "shear", "undo", "tool", "tie", "tieTool"}]}.
- `path` (string): The file
- returns `ok` (boolean): True when it loaded
- returns `error` (string): Why not (empty when ok)

```lua
local ok, err = breakable.load_joint_types("data/joints.json")
```

## breakable.partOf(id, body, pos?) -> part, held

Which part of a structure a body (a piece someone hit or holds) belongs to, from 1.

The index in the structure's parts list of the part a body came from. A body holding pieces of
several parts (a whole wall) gives the part nearest pos. Rigid kind only.

- `id` (Handle): A breakable.structure
- `body` (Handle): One of its bodies (a ray hit, a grabbed piece)
- `pos` (Vec, optional): Where on the body, for a body made of several parts
- returns `part` (integer|nil): The part's index from 1, nil when the body isn't one of its
- returns `held` (boolean): The body is still held up in the structure (static, joined to an anchor, as breakable.standing counts it); false for a loose piece, even one standing on its end

```lua
local part, held = breakable.partOf(hut, hit.body, hit.pos)
```

## breakable.pieces(id) -> n

How many pieces it is in now (1 = whole).

The number of pieces the breakable is in.
- `id` (Handle): From breakable.box or ball
- returns `n` (integer): Pieces

## breakable.pin(pos, normal?, reach?) -> pin

Sticks a point to the breakable piece under it, so it rides that piece (a stuck C4).

Pins pos to the nearest breakable piece within reach (standing or loose). The pin keeps where it sits in that
piece, so breakable.pinned gives where it is now: it falls or flies with the piece when the wall cracks, and a
piece cut again by real fracture hands it to the nearest piece still there (khy/BreakablePin.h,
docs/BREAKABLES.md "Pinned points").

- `pos` (Vec): The point, on or near the piece (world)
- `normal` (Vec, optional): The surface's facing there (turns with the piece)
- `reach` (number, optional): How far from pos a piece may be, metres (0..10)
- returns `pin` (integer|nil): The pin, or nil when no breakable piece is within reach

```lua
bomb.pin = breakable.pin(hit.pos, hit.normal)
```

## breakable.pinned(pin) -> pos, normal, loose, gone

Where a pinned point is now, its facing, and whether its piece broke out or is gone.

Call it each frame for something stuck to a wall. loose: the piece has moved from where it was pinned (more than
2 cm), so the wall around it broke. gone: the piece and all of that breakable are gone; pos is where it was last.

- `pin` (integer): From breakable.pin
- returns `pos` (Vec|nil): Where it is now (nil when unpinned)
- returns `normal` (Vec): The surface's facing now
- returns `loose` (boolean): Its piece broke out
- returns `gone` (boolean): Its piece is gone

```lua
local pos, normal, loose, gone = breakable.pinned(bomb.pin)
if pos then bomb.pos = pos end
```

## breakable.plate(opts) -> body

A plate that dents where things hit it, by its material; returns its body.

A static plate (size.z thick) drawn as a fine mesh that bends where it is hit and stays bent: the dent's depth
and width come from the blow and the material (materials.impact: steel 2 mm takes a 9 cm dent from a cricket ball,
tears from a pistol round). Contacts faster than 1 m/s and bullet.fire hits count.

- `opts` (table): The plate
- returns `body` (integer): Its physics body

## breakable.release(id, part, push?) -> bodies

Frees one part of a structure whole (a plank whose last nail let go); returns its bodies.

Breaks every bond between the part's pieces and the other parts, keeps the part's own bonds, and
makes it move (it stops being held by the world). push is a speed in m/s given to it. Use it when
a fastener lets go (the FastenerLetGo hook) or a script decides a board comes off. Rigid kind only.

- `id` (Handle): A breakable.structure
- `part` (integer): The part's index in its parts list, from 1
- `push` (Vec, optional): Speed given to the freed part, m/s
- returns `bodies` (table): The freed part's bodies (one when it holds together); empty when there is no such part

```lua
hook.Add("FastenerLetGo", "hut.release", function(f) breakable.release(hut, 3, Vec(0, 0, 1)) end)
```

## breakable.remove(id)

Removes a breakable and all its pieces.

Takes the breakable, and every piece of it, out of the world.
- `id` (Handle): From breakable.box or ball

## breakable.save(ids?, file) -> n, error

Bakes breakables as they lie now into a file, for breakable.load to put back.

A baked wreck (G331): every piece of the breakables given (one id, a list, or nil for all the scripts made),
with every cut made since, the bonds still holding, the joints, where each piece lies and the crumbs made
from them, written to `file`. A bare name is levels/<name>.json in the game's folder. The editor's
Bake wreck button (Inspector of a breakable) writes the same file. Rigid kind only (docs/BREAKABLES.md
"A baked wreck").

- `ids` (table, optional): An id, a list of ids, or nil for every breakable
- `file` (string): A name (levels/<name>.json) or a path in the game's folder
- returns `n` (integer): How many breakables were written (crumbs too); nil when none
- returns `error` (string): Why not

```lua
breakable.sleep(house)
breakable.save({ house, slab }, "house_aftermath")
```

## breakable.save_joint_types(path) -> ok, error

Writes the library to a joints.json.

The editor's Level > Joints panel saves the same file.
- `path` (string): The file
- returns `ok` (boolean): True when it was written
- returns `error` (string): Why not (empty when ok)

```lua
breakable.save_joint_types("data/joints.json")
```

## breakable.setLayers(id, layers)

Puts a breakable on collision layers for the camera's see-through (walls it may hide).

Only what is on the see-through's layers (player.seeThrough) may be hidden between the camera and the player. A breakable is on the first layer until this, or breakable.structure{layers = ...}, says otherwise. It changes what may be hidden, not what collides.

- `id` (Handle): From breakable.structure (or breakable.box)
- `layers` (integer): A mask: physics.layer("Walls")

## breakable.sleep(id) -> n

Puts every piece of a breakable to sleep where it lies now (a wreck kept as it settled).

Every body of it, and of the crumbs made from it, stops and sleeps now. Nothing moves until something
touches it: a house smashed by a simulated blow at the start of a level stays as it settled. Rigid kind only.

- `id` (Handle): From breakable.box or breakable.structure
- returns `n` (integer): How many bodies it stopped

```lua
breakable.sleep(house)
```

## breakable.slowestHit(id, mps?) -> mps

Settling rubble no longer wears a structure down.

Touches slower than this many m/s break nothing, however heavy the piece; only real hits do. 0 lets every touch count. Without a speed it only reads the value.
- `id` (Handle): From breakable.structure
- `mps` (number, optional): 0 or more (at most 50)
- returns `mps` (number): The value now in effect

## breakable.standing(id) -> standing, total

How much of a structure still stands, in m^3, and how much it was made with.

The volume of its pieces that are still there and held up (in a static body joined to an anchor; loose pieces
lying still don't count), and the volume of the pieces it was made with. standing / total is how much of a base
or a wall still stands (Chaos Buddies: who has the most of their base left).

- `id` (Handle): From breakable.structure (or breakable.box)
- returns `standing` (number): m^3 still held up
- returns `total` (number): m^3 it was made with

```lua
local left, all = breakable.standing(base)
hud.text("base", string.format("%d%% standing", math.floor(100 * left / all)))
```

## breakable.steadyLoads(kg) -> kg, pieces, most

Heavy bodies resting or leaning on a structure push on it while they touch (kg, 0 off).

G697. A body at least kg heavy (default 100) resting on or leaning on a structural breakable's fixed pieces pushes on them as long as it touches, with what holds it up (a vehicle's wheels, any other body's contacts), and the weight solve carries that like the pieces' own weight: a bond gives when weight + push beats it. 0 turns it off. Set it before the breakable is made: its pieces are watched then. KHY_CONTACT_LOADS=0 turns it off too.

- `kg` (number): omit to only read
- returns `kg` (number): the value now
- returns `pieces` (integer): pieces pushed after the last step
- returns `most` (number): the largest push on one piece after the last step (N)

## breakable.stress(id) -> ratio

How close a structure's worst joint is to giving under weight (1 = gives).

The worst load over limit of any joint still standing (0 for a breakable that doesn't carry weight).
- `id` (Handle): From breakable.structure
- returns `ratio` (number): 0 .. 1, at 1 it gives

## breakable.structure(opts) -> id, reason

Boxes that carry their own weight; knock out a column and what it held comes down.

A structure made of boxes (columns, slabs, beams, walls, a steel frame) bonded wherever two boxes
touch face to face. Boxes with a chunk size are cut into pieces that chip off; boxes without one
stay whole (a steel beam). It carries its own weight down to the ground (or to the parts marked
anchor): a joint that can't take its load gives, and whatever loses its last path to the ground
falls. Stone next to steel holds on harder (grip), so a wall blown out of its frame leaves stone
stuck to it. The standing part is fixed in the world. Rigid kind only (games without FEMFX), and
local: not sent to other players yet (docs/BREAKABLES.md "Weight and supports").

- `opts` (table): The structure
- returns `id` (Handle|nil): The breakable's id
- returns `reason` (string|nil): When the physics world is full

```lua
hall = breakable.structure{parts = {
  {pos = Vec(-1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), chunk = 0.3},
  {pos = Vec(1.5, 1.5, 0), size = Vec(0.5, 3, 0.5), chunk = 0.3},
  {pos = Vec(0, 3.15, 0), size = Vec(4, 0.3, 1.2), material = "concrete", chunk = 0.6}}}
```

## breakable.sturdiness(id, x)

Makes a structure weaker or stronger under weight (a fire, a game's knob).

Sets a structure's weight limits to x times its materials' own. Below 1 it may give under its own weight.
- `id` (Handle): From breakable.structure
- `x` (number): Above 0

## breakable.supportedSleep(on) -> on

Rubble sleeps only with something under it; a piece left in the air falls.

Off by default. On, settling puts a piece to sleep only when something is under it (not only beside it), and a few sleeping pieces are checked each step: one with nothing under it is woken and falls. Every breakable, now.

- `on` (boolean): omit to only read
- returns `on` (boolean): the value now

## breakable.unjoint(joint, motion, force?) -> ok

Lets a joint go with its undo motion (pull a nail, twist a screw, pry a bracket).

The motion must be the one the joint's type names as its undo (breakable.joint_types: undo); any other
does nothing and returns false, unless force is true. The JointLetGo hook runs with reason "undo:<motion>".
What the joint held may now fall: the bond is checked again on the next step.

- `joint` (integer): From breakable.joint
- `motion` (string): pull, twist, pry or cut
- `force` (boolean, optional): Any motion lets go
- returns `ok` (boolean): True when it let go

```lua
if breakable.unjoint(nail, "pull") then audio.play("clink", hand) end
```

## breakable.unpin(pin)

Forgets a pin (the thing stuck there went off or was picked up).

Forgets a pin made with breakable.pin. Unknown pins are ignored.
- `pin` (integer): From breakable.pin

```lua
breakable.unpin(bomb.pin)
```
