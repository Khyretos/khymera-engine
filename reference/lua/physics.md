# physics

Rigid bodies a script makes - boxes, balls, capsules, wedges and hulls that fall, bounce and join.

Rigid bodies (Jolt Physics, khy/RigidWorld.h) made by scripts: boxes, spheres, capsules, wedges
and convex hulls (any shape with no dents, from its corners) that fall,
collide, bounce and can be held together with joints. Bodies and joints belong to the script
that made them and go when it reloads; a script can only move, push or remove its own, but it
can read the position and speed of any body (contacts report level bodies too). Each script
can have up to 2,000 bodies and 2,000 joints (ScriptModule::maxBodiesPerScript and
maxJointsPerScript). In multiplayer, an sv_ script's bodies are built on every player's machine.


## physics.box(opts) -> body

Makes a box that falls and collides; returns its id.

A box-shaped rigid body. Every field is optional. It is drawn in `color` unless `visible`
is false (an invisible wall: it still collides) or `glass` is true (see-through, tinted by
`color`); how it looks reaches every player.

- `opts` (table): The body
- returns `body` (BodyId): For the other physics functions

```lua
local crate = physics.box{pos = Vec(0, 3, 0), size = Vec(1, 1, 1), color = Vec(0.6, 0.4, 0.2)}
```

## physics.capsule(opts) -> body

Makes a capsule (a pill shape) that falls, rolls and stands; returns its id.

A capsule-shaped rigid body: a cylinder with a half ball on each end, standing along up until
it is turned (rot, quat or yaw). `height` is end to end, the round caps included; at least a
little more than twice the radius. Good for a log, a pillar that topples, a barrel on its side
or a stand-in body. Takes the same fields as physics.box, with radius and height in place of size.

- `opts` (table): The body
- returns `body` (BodyId): For the other physics functions

```lua
-- a log lying along x (rolled 90 degrees about z)
local log = physics.capsule{pos = Vec(0, 1, 0), radius = 0.2, height = 2, rot = Vec(0, 0, 90), color = Vec(0.45, 0.3, 0.15)}
```

## physics.count() -> n

How many bodies scripts have made, all scripts together.

The number of script-made bodies in the world now, every script's.
- returns `n` (integer): Bodies

## physics.crumbsTouchCrumbs() -> on

Whether rubble touches rubble now.

What physics.setCrumbsTouchCrumbs, the game's game.json or KHY_CRUMBS_TOUCH_CRUMBS set; true when none did.
- returns `on` (boolean): True: rubble touches rubble

```lua
print(physics.crumbsTouchCrumbs())
```

## physics.ground(opts?) -> body

A static floor that sits a little under the pieces placed on it, so they never flicker.

A static box for the ground under kit pieces (road and floor tiles, paving): its top goes a
small gap under `top`, so a piece lying at `top` doesn't fight it in depth (striped,
crawling triangles). The gap grows with `viewDistance`, because depth is coarser far from
the camera: 0.02 m up to about 60 m, about 0.06 m at 110 m (khy/Ground.h). The player
stands on it that much lower; pieces that should be walked on at exactly `top` can have an
invisible physics.box floor of their own. Takes physics.box's other fields (color,
visible, material, friction, group).

- `opts` (table, optional): Where and how big
- returns `body` (BodyId): For the other physics functions

```lua
-- Grass under a town block seen from up to 120 m away; road tiles are placed at y = 0.
physics.ground{width = 140, viewDistance = 120, color = Vec(0.25, 0.3, 0.2)}
```

## physics.hull(opts) -> body

Makes a body of any shape with no dents, from its corner points; returns its id.

A convex hull: the tightest shape with no dents around `points` (like wrapping them in
cling film), from 4 to 64 corners around `pos`. Corners inside the shape are left out. Points
all on one plane make no shape and are an error. Use it for a rock, a gem, a roof piece or a
rough stand-in for a model; drawn with flat faces in `color`. Takes the same fields as
physics.box, with points in place of size.

- `opts` (table): The body
- returns `body` (BodyId): For the other physics functions

```lua
-- a tetrahedron resting on its flat face
local gem = physics.hull{pos = Vec(0, 1, 0), points = {Vec(0, 0, 0), Vec(1, 0, 0), Vec(0, 0, 1), Vec(0, 1, 0)}, color = Vec(0.3, 0.8, 0.9)}
```

## physics.impulse(body, v, point?)

Gives one of this script's bodies a push (N·s), at its centre or a point.

Adds an impulse: the body's speed changes by v divided by its mass. At its centre it only
moves; at another point it also starts to spin.

- `body` (BodyId): A body this script made
- `v` (Vec): The push, N·s (kg·m/s)
- `point` (Vec, optional): Where to push, world position (default its centre)

```lua
physics.impulse(ball, Vec(0, 4, 0))
```

## physics.joint(opts) -> joint, reason

Holds two bodies together (hinge, slider, spring, rope, ball, fixed).

Joins body a to body b, or to the world when b is left out. Points and axes are in world
space, as the bodies stand when it is made. See docs/SCRIPTING.md "Joints" for each type's
fields. Returns nil and a reason when the joint can't be made.

- `opts` (table): The joint
- returns `joint` (Handle|nil): For motor, jointValue and removeJoint
- returns `reason` (string|nil): Why it couldn't be made

```lua
local door = physics.box{pos = Vec(0.5, 1.05, 0), size = Vec(1, 2, 0.1)}
local hinge = physics.joint{type = "hinge", a = door, pos = Vec(0, 1.05, 0), axis = Vec(0, 1, 0), min = 0, max = 100}
```

## physics.jointValue(joint) -> value

A hinge's angle, a slider's travel or a spring's length now.

Degrees for a hinge, metres along the axis for a slider, metres for a spring or rope.
- `joint` (Handle): From physics.joint
- returns `value` (number): Degrees or metres

## physics.layer(name) -> bit

The bit of a named collision layer, for physics.box layers and collidesWith.

Collision layers are named in game.json "collisionLayers" (Game settings > Collision layers in the editor): the first is 1, the second 2, then 4, 8... Add bits to put a body on several layers. A name that is not there gives 0.
- `name` (string): A layer name from game.json
- returns `bit` (integer): Its bit, 0 when there is no such layer

## physics.layers() -> names

The game's collision layer names, in order.

game.json "collisionLayers" (at most 32). Layer i (from 1) has the bit 2^(i-1).
- returns `names` (table): The names

## physics.layersOf(body) -> layers, collidesWith

The masks of the layers a body is on and the layers it bumps into.

Bits as physics.layer gives them; a body that never had layers of its own is on 1 and bumps into everything.
- `body` (integer): The body
- returns `layers` (integer): The layers it is on
- returns `collidesWith` (integer): The layers it bumps into

```lua
local on, with = physics.layersOf(b)
if on & physics.layer("Player") ~= 0 then print("a player's") end
```

## physics.load(body, pieces, opts?) -> taken, kg

Carries loose pieces lying on one of this script's bodies as one load, a static body too.

The pieces (as carry.inside lists them, or body ids) leave the physics and ride where they lay on the body, as
vehicle.load's do: a static body moved by physics.setPosition and physics.setRotation carries them along (a
loader's bucket, G444). They go loose again on physics.unload, when the body tilts past tip degrees, in a crash
(a moving body's speed changing faster than jolt m/s^2), or when the body is removed.

- `body` (BodyId): A body this script made
- `pieces` (table): The pieces: a list of carry.inside pieces ({body = ...}) or body ids
- `opts` (table, optional): {tip, jolt}: degrees off upright that let it all go (default 25); m/s^2 of speed change that shakes it loose (default 12, 0 never)
- returns `taken` (integer): How many it took now
- returns `kg` (number): The whole load now

```lua
local taken, kg = physics.load(bucket, carry.inside(lo, hi))
```

## physics.motor(joint, mode, target?, maxForce?)

Drives a hinge or slider - at a speed, to a position, or off.

"velocity": a hinge turns at target degrees a second (a slider moves at target m/s).
"position": drives it to target degrees (slider: metres). "off" lets it go. maxForce caps its
strength (N·m or N); left out, it is as strong as needed, which also pushes a velocity motor
through the joint's limits, so give a limited joint's motor a cap.

- `joint` (Handle): A hinge or slider from physics.joint
- `mode` (string): "velocity", "position" or "off"
- `target` (number, optional): deg/s or degrees (slider: m/s or metres); default 0
- `maxForce` (number, optional): N·m or N; default 0 = as strong as needed

```lua
physics.motor(hinge, "position", 90, 50)
```

## physics.overlapAllowed() -> metres

How deep two bodies may sit in each other now, in metres.

What physics.setOverlapAllowed or the game's game.json set; 0.02 when neither did.
- returns `metres` (number): The allowed overlap

```lua
print(physics.overlapAllowed() * 1000 .. " mm")
```

## physics.position(body) -> pos

Where a body's centre is now.

The centre of any body (a script's, or a level body a contact reported).
- `body` (BodyId): Any body
- returns `pos` (Vec): World position, metres

## physics.raycast(from, dir, maxDist?) -> hit

The first body a ray hits, or nil.

Casts a ray from a point along a direction and reports the first thing it hits.
- `from` (Vec): Start, world position
- `dir` (Vec): Direction (its length doesn't matter)
- `maxDist` (number, optional): How far to look, metres (default 100)
- returns `hit` (table|nil): {pos = Vec, normal = Vec, distance = number, body = BodyId, material = integer}, or nil when nothing is hit

```lua
local hit = physics.raycast(Vec(0, 10, 0), Vec(0, -1, 0))
if hit then print("ground at", hit.pos.y) end
```

## physics.remove(body)

Removes one of this script's bodies, or a list of them (and their joints).

Takes the body out of the world, on every player's machine; joints on it go too. Given a list, it removes them all in one pass (one search, one call into the physics engine), much faster than one call each for hundreds of bodies.
- `body` (BodyId|BodyId[]): A body this script made, or a list of them

```lua
physics.remove(level.walls) -- every wall of the old level at once
```

## physics.removeJoint(joint)

Takes a joint away; the bodies move freely again.

Removes one of this script's joints. A joint that is already gone is ignored.
- `joint` (Handle): From physics.joint

## physics.rotation(body) -> rot, quat

How a body is turned now, in degrees and as a quaternion.

The turn of any body (a script's, or a level body a contact reported), as Vec(pitch, yaw, roll)
in degrees (yaw about up, then pitch, then roll: the same order rot uses), and the same turn as
a quaternion {x, y, z, w}. Pass either back to physics.setRotation or to a new body's rot / quat.

- `body` (BodyId): Any body
- returns `rot` (Vec): Vec(pitch, yaw, roll), degrees
- returns `quat` (table): {x, y, z, w}

```lua
local rot = physics.rotation(log)
if math.abs(rot.x) > 45 or math.abs(rot.z) > 45 then print("it fell over") end
```

## physics.seeThroughLayers() -> mask

The layers the camera's see-through may cut open, as ticked on the editor's Camera page.

game.json "seeThroughLayers" (the editor's Camera page > See through) as a mask, the way physics.layer gives bits. 0 when none are ticked: nothing is cut, so crates, props and doors stay solid.
- returns `mask` (integer): The ticked layers' bits; 0 for none

```lua
player.seeThrough(true, 0.8, physics.seeThroughLayers()) -- walls the editor ticked turn see-through, nothing else
```

## physics.setColor(body, color)

Changes the colour of a body this script made; the other players see it too.

Only how it is drawn changes, not how it collides. In multiplayer an sv_ script's body is recoloured for every
player, and for one who joins later. A dedicated server draws nothing but still tells the players.

- `body` (BodyId): From physics.box, sphere... (this script's own)
- `color` (Vec): Red, green and blue, each 0 to 1

## physics.setCrumbsTouchCrumbs(on)

Whether rubble piles on rubble or passes through it.

For the whole world; pairs already touching keep touching until they part. Off: crumbs (rubble too small to become solid, and pieces thrown fast until they land) pass through each other, so a heap of them costs no pairs among themselves; they still land on the floor and on solid pieces. On is the engine's own. The game's default is game.json "physics": {"crumbsTouchCrumbs": false} (editor: Game settings > Physics); KHY_CRUMBS_TOUCH_CRUMBS=0/1 wins over both.
- `on` (boolean): True: rubble touches rubble

```lua
physics.setCrumbsTouchCrumbs(false) -- a heap of crumbs costs no pairs among itself
```

## physics.setLayer(body, layers, collidesWith?)

Changes a body's collision layers while the game runs (a door only players pass).

Each of layers and collidesWith is a layer's name, a list of names or a mask (physics.layer). collidesWith left out: what the game's table says (every layer but the pairs unticked in Game settings > Layers, game.json layerPairsOff). Works on a script's bodies and a prefab copy's body (prefab.body); a copy keeps it when its body is made again, otherwise it follows the editor's picker. A body resting on something it now passes through falls.
- `body` (integer): The body
- `layers` (any): The layers it is on: a name, a list of names or a mask
- `collidesWith` (any, optional): The layers it bumps into (left out: the game's table, Game settings > Layers)

```lua
physics.setLayer(gate, "Door", { "Enemy", "Default" }) -- players walk through the gate, enemies don't
```

## physics.setOverlapAllowed(metres)

How deep two bodies may sit in each other before they are pushed apart.

For the whole world, from the next step. 0.001 keeps a pile or a broken wall's rubble within a few millimetres; 0.02 (the engine's own) is cheaper and calmer. The game's default is game.json "physics": {"overlapAllowed": 0.001} (editor: Game settings > Physics).
- `metres` (number): From 0 to 0.05

```lua
physics.setOverlapAllowed(0.001) -- rubble no longer sinks into itself
```

## physics.setPosition(body, pos, rot?)

Puts a body at a place at once, standing still (a teleport).

Moves the body's centre straight to `pos`: no flight in between, no push on what is on the way. Its speed and spin
become zero and it is awake, so it falls from there if nothing holds it. Works on a script's own bodies and on a
prefab copy's body (prefab.body): the copy is drawn there from the next frame. To keep it moving, set a speed
afterwards with physics.setVelocity. Pick a free spot: put inside a wall, the floor or another body, physics
pushes the two apart hard on the next step and they fly off. In an online game the players see it jump there
too (a body that moves further than its speed explains is not slid between the two places).

- `body` (BodyId): A body this script made, or a prefab copy's body
- `pos` (Vec): Where its centre goes, metres
- `rot` (Vec|table, optional): Its turn too: Vec(pitch, yaw, roll) in degrees, or {x, y, z, w}; left out, it keeps its turn

```lua
-- send the player back to the start
physics.setPosition(prefab.body(player), Vec(0, 0.5, 0))
```

## physics.setRadius(body, radius) -> ok

Makes a ball this script made this big; false for anything but a ball.

The drawn ball and the shape physics sees change together; a dynamic ball keeps its density, so a bigger ball is
heavier. A ball that rests on something keeps its middle, so it sinks into the floor or rises out of it by the
change: put it at a place with physics.setPosition afterwards if that matters. In multiplayer an sv_ script's ball
changes size for every player.

- `body` (BodyId): A ball made by this script
- `radius` (number): Metres, above 0
- returns `ok` (boolean): True when it was a ball and changed

## physics.setRotation(body, rot)

Turns one of this script's bodies; it stays where it is.

Sets the body's turn at once (a teleport: no push on what it touches). Give Vec(pitch, yaw,
roll) in degrees, or a quaternion {x =, y =, z =, w =}.

- `body` (BodyId): A body this script made
- `rot` (Vec|table): Vec(pitch, yaw, roll) in degrees, or {x, y, z, w}

```lua
physics.setRotation(door, Vec(0, 90, 0)) -- swing it open
```

## physics.setSize(body, size) -> ok

Makes a box this script made this big; false for anything but a box.

The drawn box and the shape physics sees change together; a dynamic box keeps its density, so a bigger box is
heavier. A box that stands on something keeps its middle, so it sinks into the floor or rises out of it by half
the change: put it at a place with physics.setPosition afterwards if that matters. In multiplayer an sv_ script's
box changes size for every player. For a ball use physics.setRadius.

- `body` (BodyId): A box made by this script
- `size` (Vec): Width, height, depth in metres, each above 0
- returns `ok` (boolean): True when it was a box and changed

## physics.setStepsPerFrame(n)

How many times physics moves things each 1/60 s.

For the whole world, from the next step. 4 for a game that throws thin hollow things faster than 20 m/s (with 2, about 1 throw in 100 went through a cup's wall; with 4, none). Each step costs about as much as the first. The game's default is game.json "physics": {"stepsPerFrame": 4} (editor: Game settings > Physics).
- `n` (integer): From 1 to 8

```lua
physics.setStepsPerFrame(4) -- fast throws of cups and bottles stay out of each other
```

## physics.setVelocity(body, v)

Sets one of this script's bodies moving at this speed.

Replaces the body's linear velocity (m/s); it keeps spinning as it was.
- `body` (BodyId): A body this script made
- `v` (Vec): Metres per second

## physics.showHidden(on?) -> on

Draws the invisible bodies faintly, on this machine (for building levels).

Shows the invisible walls (visible = false) as faint outlines on this machine only; the
F1 Scripts panel has the same checkbox. Without an argument it only reads the setting.

- `on` (boolean, optional): Show them or not; omit to read
- returns `on` (boolean): Whether they are shown now

## physics.sphere(opts) -> body

Makes a ball that falls, rolls and bounces; returns its id.

A sphere-shaped rigid body. Takes the same fields as physics.box, with radius in place of size.
- `opts` (table): The body
- returns `body` (BodyId): For the other physics functions

```lua
local ball = physics.sphere{pos = Vec(0, 5, 0), radius = 0.3, bounce = 0.8}
```

## physics.unload(body, push?) -> n

Lets a body's load go loose again.

Each piece moves on as the body did, plus push (a dump). Nothing loaded is 0.
- `body` (BodyId): A body this script made
- `push` (Vec, optional): m/s added to every piece
- returns `n` (integer): How many went loose

## physics.valid(body) -> valid

Tells whether a body is still in the world.

Removing a body, or reloading the script that made it, takes it out. An id kept in something that outlives that names nothing after it; check it here.
- `body` (BodyId): An id from physics.box and the others, or nil
- returns `valid` (boolean): true while the body exists

```lua
if not physics.valid(crate) then crate = physics.box { pos = Vec(0, 2, 0) } end
```

## physics.velocity(body) -> v

How fast and which way a body is moving now (m/s).

The linear velocity of any body.
- `body` (BodyId): Any body
- returns `v` (Vec): Metres per second

## physics.wedge(opts) -> body

Makes a ramp-shaped body (a wedge); returns its id.

A wedge in a box of `size`: its floor is the box's whole bottom, and its slope rises toward +z
to the full height at the back, the same wedge the Level panel draws. Turn it with yaw, rot or
quat to face the slope another way. A static wedge is a ramp to walk, drive or roll things
down. Takes the same fields as physics.box.

- `opts` (table): The body
- returns `body` (BodyId): For the other physics functions

```lua
-- a ramp 4 m long rising 1 m toward +z, then a ball to roll down it
physics.wedge{pos = Vec(0, 0.5, 0), size = Vec(2, 1, 4), static = true}
physics.sphere{pos = Vec(0, 1.5, 1.5), radius = 0.2}
```

## physics.world() -> bodies, awake

How many bodies the whole physics world has, and how many are awake.

Every body in the physics world (the level's, the scripts', the breakables' and the editor's, the
ones taken out for an edit too), and how many are awake now: the editor's Inspector shows the same
two numbers under Physics now. A paused game never steps, so what an edit woke stays awake until it runs.

- returns `bodies` (integer): Bodies in the world
- returns `awake` (integer): Awake now
