# models

3D models - load one, place copies of it, move, tint and animate them.

Models (khy/ModelModule.h): models.load gives a model asset, models.spawn places an instance of
it in the world, as many as you like. A script can move, tint, animate and remove only the
instances it spawned; they go when it reloads. Up to 2,000 instances per script
(ScriptModule::maxModelsPerScript). Fields that take a Vec also take one number for all three
parts (scale = 2). Instances placed by a script can be moved in the editor; the saved edit wins.


## models.aim(inst, pos, forward, up?, scale?)

Places one of this script's instances turned any way, not only by a yaw.

Puts the instance at pos with the model's +Z along forward and its +Y toward up (made square to forward). For things that point along a line, such as a chain link along its chain, a rope or a spear in flight.
- `inst` (InstanceId): An instance this script spawned
- `pos` (Vec): New position
- `forward` (Vec): Where the model's +Z points
- `up` (Vec, optional): Where its +Y leans (default straight up)
- `scale` (Vec|number, optional): One number or per axis (default 1)

```lua
models.aim(link, a + dir * 0.04, dir, side)
```

## models.autoLod(on?) -> on

Turns automatic levels of detail on or off; returns whether they are on.

Automatic levels of detail (docs/LOD.md) for every model. Without an argument it only reads.
- `on` (boolean, optional): Omit to read
- returns `on` (boolean): Whether they are on

## models.boneNames(model, names?) -> all, unknown

Names bones retargeting can't place; or lists every bone's meaning.

With a table {["file name"] = "canonical name", ...}: tells retargeting and mirroring what
oddly named bones are (nil clears). With only the model: returns {file name = canonical name}
for every bone, and a list of the bones nothing recognised, to see what needs naming.

- `model` (ModelId): From models.load
- `names` (table|nil, optional): {file name = canonical name}; nil clears
- returns `all` (table): Reading: {file name = canonical name}
- returns `unknown` (string[]): Reading: bones nothing recognised

## models.bonePosition(inst, bone) -> pos

Where one bone of an instance is in the world now (a foot, a hand).

The bone's world position this frame, as posed by its animation, matcher or ragdoll. The
bone is named as in the file or canonically ("foot_l", "hand_r"). The motion matching
recipe reads the planted foot with it to show how far it slides. It only reads, so any model
instance works, also one the editor placed or posed (the Animation Studio's copy).

- `inst` (InstanceId): Any model instance
- `bone` (string): The bone, e.g. foot_l
- returns `pos` (Vec|nil): World position; nil when the model has no such bone

```lua
local foot = models.bonePosition(man, "foot_l")
```

## models.bounds(model) -> min, max

The model's box, in its own space (min and max corners).

The axis-aligned box around the model as made (before an instance's scale and yaw).
- `model` (ModelId): From models.load
- returns `min` (Vec): Lowest corner
- returns `max` (Vec): Highest corner

## models.centreAt(model, from, to) -> centre

The middle of the model's vertices between two heights, in its own space.

The middle of the vertices whose height lies between `from` and `to`, given as fractions of
the model's box (0 bottom, 1 top), in the model's own space (khy/ModelShape.h). Use it to
place something by the part that matters rather than by the box: a flame on a torch's head is
models.centreAt(torch, 0.9, 1.0), which a bracket can pull well away from the box's middle.

- `model` (ModelId): From models.load
- `from` (number): Lowest height, fraction of the box (0 bottom)
- `to` (number): Highest height, fraction of the box (1 top)
- returns `centre` (Vec): Middle of those vertices, model space

```lua
local head = models.centreAt(torch, 0.9, 1.0)
```

## models.child(inst, name) -> child

The child right under a model with that name, or nil.

By the name in the editor's scene tree (models.name), like Godot's get_node one level down.
- `inst` (InstanceId): A placed model
- `name` (string): The child's name
- returns `child` (InstanceId|nil): The child, nil when none has that name

```lua
local knob = models.child(door, "Knob")
```

## models.children(inst) -> list

The placed models right under one, as a list.

Only the direct children; walk on for theirs.
- `inst` (InstanceId): A placed model
- returns `list` (table): InstanceIds

## models.clips(model) -> names

The names of a model's animation clips, in order.

Every clip the model has; a clip's number is its place in this list.
- `model` (ModelId): From models.load
- returns `names` (string[]): Clip names

## models.color(inst, material?, color?)

Gives one instance its own colour in place of a material's (nil puts it back).

Like Unity's MaterialPropertyBlock or Godot's surface override material: only this copy changes, the model's
material stays. models.tint multiplies the material's colour (orange times blue reads brown); this replaces
it, so a team colour on a shared untextured body reads clearly. A texture still multiplies the colour.
Works on any model, also one the game made, such as player.body(). Such a copy is drawn on its own.

- `inst` (InstanceId): Any model instance
- `material` (string, optional): A material's name or 0-based number; left out: every material
- `color` (Vec, optional): sRGB 0..1; nil: the material's own

```lua
models.color(player.body(), "M_Main", Vec(0.2, 0.4, 1))
```

## models.cook(model, options?) -> result

The model's collision made from its own mesh, parts kept within 2 cm of the real faces.

Turns the model's mesh into collision parts (khy/ShapeCook.h, G816): its islands of connected triangles, the
stairs, ladders, rails, steps, gates and doors (by mesh name, or small pieces sticking out of the main one) kept
as parts of their own, every part the simplest shape that fits (a box, else a convex wrap of at most 24 corners),
and neighbours merged while the merged part sticks out no more than maxError past the real faces. Open meshes
(a Synty crate with no bottom) are filled from the outside first. In the model's own space; logs one "[cook]" line.

- `model` (ModelId): From models.load
- `options` (table, optional): {maxError = 0.02 (m), maxParts = 16, attachShare = 0.15, hullCorners = 24, samples = 600}
- returns `result` (table): {parts = {{kind = "box"|"wrap", attachment, name, pieces, tris, out_mm, in_mm, pos, size, right, up, forward (a box), points (a wrap)}...}, pieces, attachments, boxes, wraps, out_mm, in_mm, ms}: out_mm = how far a part sticks out past the faces, in_mm = how far the faces stick out of the parts

```lua
for _, p in ipairs(models.cook(crane).parts) do print(p.kind, p.name, p.out_mm) end
```

## models.cutBones(instance, bones)

Draws those bones and everything under them cut off (the stump closes at the joint).

Task 177. Each named bone and its branch shrink to that bone's joint just before skinning, after clips, pose
modifiers and ragdolls, so the skin there closes into the stump. Bone places (anim, attached items) are not
changed. combat.body {wounds = true} does it by itself when a limb comes off. nil or {} puts them back.

- `instance` (integer): A model instance
- `bones` (table|nil): Bone names, e.g. {"lowerarm_r"}

```lua
models.cutBones(body, { "lowerarm_r" })
```

## models.event(model, clip, seconds, name?)

Runs the AnimEvent hook when a clip passes a time; nil clears that clip's.

An animation event: the AnimEvent hook runs each time a script instance of this model playing
`clip` passes `seconds` (a looping clip every cycle). models.event(model, clip, nil) clears
that clip's events. See docs/MOVEMENT.md "Animation events".

- `model` (ModelId): From models.load
- `clip` (string|integer): Clip name or number
- `seconds` (number|nil): When in the clip; nil clears the clip's events
- `name` (string, optional): Passed to the hook (needed with seconds)

```lua
models.event(fox, "Run", 0.31, "footstep")
```

## models.faceClip(model, file, name?, table?) -> clip, why

Adds a face capture take (or a saved face clip) to a model as a clip it can play.

G893. Reads a *.face.csv inside the game's folder: a take a face capture tool wrote (the 68 OpenXR
face shapes, or ARKit/MediaPipe names, one line per frame) or a face clip the editor's Face capture
panel saved. A take is moved onto the model's own blend shapes through `table` (a
*.face-retarget.json), or a table guessed from the model's morph names (OpenXR, ARKit, VRoid, VRM).
The clip animates blend shapes only (its bones hold the rest pose): play it on a layer above the
body's. docs/FACIAL_ANIMATION.md "Face capture".

- `model` (ModelId): From models.load
- `file` (string): The take or clip, inside the game's folder
- `name` (string, optional): The clip's name (default: the file's name)
- `table` (string, optional): A retarget table file (default: guessed)
- returns `clip` (integer|nil): The new clip's number, or nil
- returns `why` (string): Why not, when nil

## models.find(part) -> instances

The instances whose name has this text in it, oldest first.

How a model's own node graph finds its model. The match ignores case and looks at the name the editor shows for it (its file's name unless it was renamed).
- `part` (string): Part of a name, e.g. "UAL1"
- returns `instances` (InstanceId[]): The matching instances

```lua
local man = models.find("UAL1")[1]
```

## models.front(model) -> degrees

The yaw to add to a heading so the model's face looks along it.

Degrees. Models don't all face the same way in their files: UAL's mannequin faces -Z (180),
Synty's characters +Z (0). models.spawn(m, {yaw = heading + models.front(m)}) turns its face
to the heading (task 175b: the sparring partner had faced away from you).

- `model` (ModelId): From models.load
- returns `degrees` (number): 0 or 180 for most, in degrees

## models.glow(inst, material?, color?, texture?) -> n

Makes a material of the model glow (every copy of the model changes).

That material of the instance's model glows in a linear colour times strength (Vec(0, 0, 0)
turns it off; "" means every material). Every copy of the model changes with it, and the glow
lights the light probes. An emissive texture can be given as well.

- `inst` (InstanceId): An instance of the model
- `material` (string, optional): Material name; "" or nil = every material
- `color` (Color, optional): Glow colour times strength; default off
- `texture` (string, optional): An emissive texture file
- returns `n` (integer): How many materials changed

```lua
models.glow(lamp, "Bulb", Vec(4, 3, 1.5))
```

## models.group(inst, name?) -> group

Files a script's model under a folder in the editor's scene tree; returns it.

A name only, for finding things in the editor (docs/EDITOR.md "The scene tree"): drawing,
physics and saving are untouched. Slashes nest folders ("Town/Shop 3"); "" takes it out;
leave the name out to read it.

- `inst` (InstanceId): From models.spawn
- `name` (string, optional): The group; "" for none
- returns `group` (string): Its group now ("" for none)

```lua
models.group(tree, "Park/Trees")
```

## models.heldBy(item) -> character

The character holding a model (models.hold), or nil.

Also true for a hold set in the editor (Inspector > Model > Held in), once the game runs it.
- `item` (InstanceId): A model
- returns `character` (InstanceId|nil): Who holds it

## models.hold(character, item, where?) -> ok, why

A character holds a model in a hand (or a slot) by its grip, until models.letGo.

The item rides the character's hand bone with its first grab point (the editor's Assets > Where a hand
holds it) in the palm, measured on the character's own hand, as player.hold places it. A grab point
moved in the editor shows in the hand at once. Any skinned character can hold: an NPC with a clipboard,
a shopkeeper with a mug. The editor does the same with no script: nest the item under the character,
then Inspector > Model > Held in.

- `character` (InstanceId): A model with a skeleton
- `item` (InstanceId): The model it holds
- `where` (string, optional): "right hand" (the default), "left hand", or one of its slots (slots.list)
- returns `ok` (boolean): False when it can't hold it there
- returns `why` (string|nil): The reason, in words

```lua
local man = models.spawn(models.load("characters/inspector"), {pos = Vec(2, 0, 0)})
local board = models.spawn(models.load("props/clipboard"))
local ok, why = models.hold(man, board, "left hand")
if not ok then print(why) end
```

## models.icon(name) -> file, why

A picture of a model for the UI (an icon): a PNG file, or nil while it is drawn.

The model drawn once in a 3/4 view on a transparent background, 128 px square, as a PNG in the
picture cache (khy::ThumbnailModule; never in the project: a pack's pictures stay on the player's
machine). Show it with <img src="..."> in a ui document. The first frames it is nil, "working": ask
again a little later (each call after it is there is cheap). The game needs khy::ThumbnailModule.

- `name` (string): A model as models.load takes it: "Pack/Name" or a file in the game's folder
- returns `file` (string|nil): The PNG's path
- returns `why` (string|nil): "working" while it is drawn, else why there is none

```lua
local file = models.icon("POLYGON_Construction/SM_Tool_Hammer_Sledge")
if file then ui.rml(doc, "slot1", '<img src="' .. file .. '"/>') end
```

## models.inGroup(group) -> instances

Every model in a group or a group inside it, as a list of instances.

"Town" holds "Town/Shop 3". A group's script walks them: for _, m in ipairs(models.inGroup("Trees")) do ... end.

- `group` (string): The group name
- returns `instances` (table): A list of instance ids

## models.islands(model) -> islands

The model's pieces (its islands of connected triangles), each as its own box.

Each island of triangles that share corners (khy::modelIslands): a building model's planks, posts, door and
roof come out one by one, to rebuild it as a breakable.structure{model = ...} (KD building.lua). Each box is
fitted along the piece's own spread (longest first), so a sloping roof sheet is a thin box, not the fat one
round it. In the model's own space.

- `model` (ModelId): From models.load
- returns `islands` (table): {{pos, size, right, up, forward, uv = {u, v}, tris}...}: middle, size along right/up/forward (longest first), the middle of its texture coordinates, its triangle count

```lua
for _, s in ipairs(models.islands(shed)) do print(s.pos, s.size) end
```

## models.keepBones(instance, bone)

Draws only that bone's branch, for the loose piece of a cut.

Task 177. Everything outside the named bone's branch shrinks to its joint: spawn a second copy of the body where
the cut was, keep the cut bone, and let it fall (a physics box or a ragdoll). nil draws the whole body again.

- `instance` (integer): A model instance
- `bone` (string|nil): The cut bone's name

## models.letGo(item)

Whoever holds the model (models.hold) lets go; it stays where it was.

It keeps hanging under the character if it was nested there (it follows, but no longer sits in the hand).
- `item` (InstanceId): The held model

## models.lightmap(insts, opts?) -> ok, reason

Bakes a lightmap for still model copies and draws them with it; true, or nil and why.

For things that never move (a park, a fixed indoor map; docs/LIGHTMAPS.md): one atlas for all of them, baked on
the CPU (sun shadows from the key light as it stands, and how much of the sky each spot sees) and saved as a PNG
in the game's folder. Each copy is then drawn with it: still things' shadows come baked, moving things still
shade them live. bake = false loads the file baked before instead (the same copies in the same order and
places, the same options). An option: live light stays the default.

- `insts` (table): The still model copies, {inst, ...} (no skinned models)
- `opts` (table, optional): Where and how
- returns `ok` (boolean|nil): True when they are drawn with it
- returns `reason` (string|nil): A skinned model, no file baked yet, or the file could not be written

```lua
models.lightmap({court, standNorth, standSouth}, {file = "lightmaps/park.png"})
```

## models.limit(n?) -> limit

Reads or raises how many models this script may own (2000 unless raised).

Each script may own maxModelsPerScript models (2000), so a runaway spawn loop can't take the game
down. A script that places a generated town, forest or level may need more: models.limit(8000)
lets it own 8000 (at most 50000). Copies of the same model are drawn instanced, so many copies are
cheap to draw; it is the Lua call per spawn that costs. Leave the number out to read the limit.
Running the script again (a hot reload) starts it at 2000 again.

- `n` (integer, optional): The new limit, 1 to 50000
- returns `limit` (integer): This script's limit now

```lua
models.limit(8000) -- the city scene's street pieces, lamps and trees
```

## models.load(name, options?) -> model, reason

Loads a model by asset name or game file; returns its id, or nil and why.

`name` is a model in the game's own models/ folder by file name ("Fox" for models/Fox.glb), an
asset from an installed pack ("SM_Prop_Crate_01"), one pack's asset when several have the name
("POLYGON_NatureBiomes_AridDesert/SM_Env_Rock_01"), or a path inside the game's folder
("models/door.fbx"). "unity:<pack>/<name>" is a model from an unpacked Unity Asset Store pack
(assets/unity-store or KHY_UNITY_STORE_DIR, docs/ASSETS.md): the pack's folder name (or part of
it), then the model's file name in any folder of it, a number after it allowed
("unity:Low Poly Medieval Weapons/PT_Longsword" finds PT_Longsword_01.fbx), with the textures its
khy-materials.json gives and Unity's import scale. Loading the same model twice gives the same id.

- `name` (string): Asset name or relative path
- `options` (table, optional): {twoSided = true}: every static mesh is drawn from both sides too, as its own copy (an open shell such as a parachute's canopy, which from below otherwise shows only the part whose outside faces you)
- returns `model` (ModelId): For spawn, clips, bounds... (nil when not found: the reason, the second value, also goes to Problems)
- returns `reason` (string|nil): Not found, or which packs have that name

```lua
local crate = models.load("SM_Prop_Crate_01")
```

## models.lod(inst) -> level

An instance's level of detail now (0 = full).

Which level of detail the instance was drawn at (docs/LOD.md).
- `inst` (InstanceId): An instance this script spawned
- returns `level` (integer): 0 is full detail

## models.lodBias(bias?) -> bias

How far full detail reaches, 0.25..4 (2 = default; more keeps the full shapes farther).

How far instances keep their full detail before a simpler level takes over (graphics.lodBias, docs/LOD.md). Without an argument it only reads. The Settings page's Detail distance sets the same value for every game.
- `bias` (number, optional): 0.25..4; omit to read
- returns `bias` (number): The bias now

## models.lodFade(seconds?) -> seconds

The cross-fade between levels of detail, 0..1 s (0 = switch at once).

How long instances cross-fade when they change level (docs/LOD.md "Cross-fades"). Without an argument it only reads.
- `seconds` (number, optional): 0..1; omit to read
- returns `seconds` (number): The fade now

## models.lodStats() -> instances, saved, impostors

Last frame's instances below full detail, triangles saved, impostors drawn.

What levels of detail saved last frame.
- returns `instances` (integer): Instances below full detail
- returns `saved` (integer): Triangles saved
- returns `impostors` (integer): Impostor cards drawn

## models.materialAlpha(inst, material?, a)

Makes one material of an instance see-through, such as a car's windows.

Only that material of this copy is blended over what is behind it, after everything solid (1 is solid, 0 is gone);
the rest of the copy is drawn as usual. The material is a name or a 0-based number; left out, every material.
Works on any model instance, also one the game made. A copy with a see-through material is drawn on its own
(not instanced); its shadow stays whole.

- `inst` (InstanceId): Any model instance
- `material` (string|integer, optional): A material's name or 0-based number; left out: every material
- `a` (number): 0 to 1

```lua
models.materialAlpha(truck, "Glass", 0.35)
```

## models.mirror(model, clip, name?) -> clip

Adds the mirrored version of a clip (a left-handed swing from a right one).

Makes the clip on the other side and adds it to the model: instances can play it at once, by
number or by name (the clip's name + "_Mirror" unless `name` is given).

- `model` (ModelId): From models.load
- `clip` (string|integer): Clip name or number
- `name` (string, optional): The new clip's name
- returns `clip` (integer): The mirrored clip's number

## models.move(inst, pos, yaw?, scale?)

Moves, turns and resizes one of this script's instances.

Puts the instance at a new position, yaw and scale (each time all three; yaw 0 and scale 1 when left out).
- `inst` (InstanceId): An instance this script spawned
- `pos` (Vec): New position
- `yaw` (number, optional): Degrees (default 0)
- `scale` (Vec|number, optional): One number or per axis (default 1)

## models.name(inst, name?) -> name

A model's name in the editor's scene tree; with a string it sets it.

"" takes the name off and the tree shows the file's name again.

- `inst` (InstanceId): A model instance
- `name` (string, optional): The new name
- returns `name` (string): The name now

## models.opacity(inst, a)

Makes an instance see-through (1 is solid, 0 is gone).

Blends the instance over what is behind it after everything solid (no pattern, with or without anti-aliasing), so
0.5 is half see-through; only its nearest surface shows (no arms through the body); its shadow stays.
Works on any model, also one the game made, such as player.body(). Call it every frame to pulse; set 1 to end.

- `inst` (InstanceId): Any model instance
- `a` (number): 0 to 1

```lua
models.opacity(player.body(), 0.5)
```

## models.paint(inst, paint?) -> paint

Paints one copy in its own three colours and a decal (a company's or team's colours).

The parts of the model made of the materials named Paint (or Paint1), Paint2 and Paint3 take the main, secondary
and tertiary colour, the one named Decal takes the decal picture in place of its own; a ".suffix" keeps several
parts in one slot (Paint.doors). A model gets those materials from its file or from the game's model_cuts.json
(a pack atlas's paint swatch cut into a material of its own). A part left out keeps what it has, false takes it
off (the material's own again); false for the whole table takes all of it off. Only this copy changes: like
models.color it is one colour per draw, no new pass, but a painted copy is drawn on its own (not instanced).
For this run only; the editor's Surfaces > Paint keeps one for a copy or every copy. docs/MATERIALS.md "Paint".

- `inst` (InstanceId): Any model instance
- `paint` (table, optional): {main, secondary, tertiary (Vec or {r, g, b}, sRGB 0..1, or false), decal (a picture in the game's or the packs' folder, or false)}; left out: only read it
- returns `paint` (table): {main, secondary, tertiary, decal: what it has now; slots: the parts its model has, such as {"main", "decal"} ({} nothing to paint)}

```lua
local p = models.paint(truck, {main = Vec(0.9, 0.35, 0.05), secondary = Vec(0.1, 0.1, 0.12), decal = "textures/kompas_logo.png"})
print(#p.slots .. " paint slots")
```

## models.parent(inst) -> parent

What a placed model hangs under, or nil.

The model set with models.setParent or nested in the editor.
- `inst` (InstanceId): A placed model
- returns `parent` (InstanceId|nil): The model it hangs under

## models.play(inst, clip, loop?, speed?)

Plays an animation clip on an instance (by name or number); nil stops.

Plays one of the model's clips (models.clips lists them; numbers start at 1). For blending,
layers and events, see anim.* (docs/ANIMATION.md).

- `inst` (InstanceId): An instance this script spawned
- `clip` (string|integer|nil): Clip name or number; nil stops
- `loop` (boolean, optional): Default true
- `speed` (number, optional): Default 1; 2 is twice as fast

```lua
models.play(fox, "Run", true, 1.2)
```

## models.portrait(instance, key, frame?) -> file, why

A copy's picture in its pose now, facing the camera: a PNG, or nil while it is drawn.

For a portrait (a buddy card): the copy skinned on the CPU in its pose this frame, turned so the character faces
the thumbnail camera, drawn once per key and run on a transparent background, 128 px square, in the picture cache.
Call it when the copy stands as you want it (idle); the first call poses it and returns nil, "working": ask again a
little later with the same key. The game needs khy::ThumbnailModule. Items attached to it (slots.attach) are drawn
with it where they sit (KHY_PORTRAIT_PARTS=0: the body alone).

- `instance` (InstanceId): A copy from models.spawn
- `key` (string): Names the picture: one key, one picture a run
- `frame` (table, optional): Frames only part of its height, so that part fills the 128 px (what lies outside is cut off)
- returns `file` (string|nil): The PNG's path
- returns `why` (string|nil): "working" while it is drawn, else why there is none

```lua
local file = models.portrait(buddy.inst, "buddy1")
if file then ui.rml(doc, "face1", '<img src="' .. file .. '"/>') end
```

## models.position(inst) -> pos, yaw

Where an instance is now, and which way it faces.

Its position and yaw now. Useful for instances something else moves (an ai.* creature walks itself).
- `inst` (InstanceId): An instance this script spawned
- returns `pos` (Vec): World position
- returns `yaw` (number): Degrees

## models.remove(inst)

Takes one of this script's instances, or a list of them, out of the world.

Removes the instance (and the creature, if ai.* drove it). The model stays loaded. Given a list, it removes them all in one pass, which is much faster than one call each when there are hundreds (taking a level down).
- `inst` (InstanceId|InstanceId[]): An instance this script spawned, or a list of them

## models.rescan()

Reads the asset list again, after files were copied into the game's assets/.

The list of assets is read once when the game starts. After copying models into the game's own assets/ while it
runs (the editor's assistant does this), call it so models.load finds them.


```lua
models.rescan()
```

## models.retarget(target, source, opts?) -> first, count, matched

Gives a model the clips of another rig or a motion capture, by bone name.

The source model's clips (a BVH motion capture, another skeleton) made for the target's
skeleton, matched by bone name, and cleaned on the way: flips fixed, optional smoothing,
planted feet held still, the root's travel taken out, a crossfade for loops. See
docs/MOVEMENT.md "Motion capture".

- `target` (ModelId): The model that gets the clips
- `source` (ModelId): The model whose clips are taken
- `opts` (table, optional): Cleaning
- returns `first` (integer): The first new clip's number
- returns `count` (integer): How many clips were added
- returns `matched` (integer): How many bones matched by name

## models.seeThrough(inst, on)

false keeps an instance solid under the camera fade (what a player holds).

The camera's see-through (player.seeThrough) and fade (player.cameraFade) leave this instance whole when false:
a carried crate or plank between the camera and the player stays solid, as a held tool does. true (the start) lets
them fade it again.

- `inst` (InstanceId): Any model instance
- `on` (boolean): false: never faded

```lua
models.seeThrough(inst, false)
```

## models.setParent(child, parent?) -> ok, why

Hangs one placed model under another; nil takes it off.

The child stays where it is and follows the parent from then on (the editor's nesting). A loop
(a parent under its own child) is refused.

- `child` (InstanceId): The model that hangs
- `parent` (InstanceId|nil, optional): What it hangs under, nil for nothing
- returns `ok` (boolean): False when it would make a loop
- returns `why` (string|nil): The reason when refused

```lua
local ok, why = models.setParent(handle, door)
```

## models.share(inst, on?) -> shared

Draws an instance from a shared pose (a crowd's cheap looping clips).

On: the instance's looping clip is skinned once per copy and drawn instanced with the others
playing it (docs/AI.md "Crowds"). Much cheaper for crowds; they move in step.

- `inst` (InstanceId): An instance this script spawned
- `on` (boolean, optional): Default true
- returns `shared` (boolean): Whether it is drawn from a shared pose now

## models.spawn(model, opts?) -> inst

Places a copy of a loaded model in the world; returns the instance.

Places an instance of the model. Every field is optional.
- `model` (ModelId): From models.load
- `opts` (table, optional): Where and how
- returns `inst` (InstanceId): For move, play, remove...

```lua
local box = models.spawn(crate, {pos = Vec(2, 0, -3), yaw = 45, scale = 1.5})
```

## models.speed(inst, speed)

The clip models.play plays goes on at this speed, from where it is.

No restart (models.play starts the clip over): a walk kept matched to how fast the body moves (models.strideSpeed). 1 is the clip's own pace.

- `inst` (integer): An instance this script spawned
- `speed` (number): 1 normal, 2 twice as fast

## models.stats() -> stats

Last frame's draw calls, instanced and shared-pose instances.

How the models were drawn last frame, for performance checks.
- returns `stats` (table): {draws, instanced, shared, copies}: draw calls, instances drawn instanced, instances from shared poses, shared-pose copies alive

## models.strideSpeed(model, clip) -> mps

How fast a walk or run clip's own stride carries the body (m/s), or nil.

Measured once a clip (khy::clipStrideSpeed: the standing foot going back under the hips). A script that moves a body plays the clip at move speed / this, so the feet don't slide; nil for a clip with no stride (an idle) or a model without feet.

- `model` (integer): A loaded model
- `clip` (string|integer): Clip name or number
- returns `mps` (number): m/s, or nil

## models.texture(inst, file?) -> ok, why

Draws an instance with another texture (a recoloured atlas); nil puts its own back.

The file replaces every albedo texture of the instance's materials that had one (Synty packs ship recoloured
versions of one atlas: Texture_01_A, _B, _C). A path in the game's folder or the packs' folder, or a full path.
For this run only; the editor's Surfaces section keeps one for a copy or every copy (docs/EDITOR.md "Surfaces").

- `inst` (InstanceId): An instance this script spawned
- `file` (string, optional): The texture; nil or "": its own again
- returns `ok` (boolean): Done
- returns `why` (string): Why not (only with false)

## models.tint(inst, color?)

Multiplies an instance's colours (Vec(1, 1, 1) is as made).

Tints just this instance; Vec(1, 0.5, 0.5) makes it redder.
- `inst` (InstanceId): An instance this script spawned
- `color` (Color, optional): Default Vec(1, 1, 1): no tint

## models.valid(inst) -> valid

Tells whether an id is still a model a script spawned.

A reload of the script that spawned a model takes it back. An id kept in something that outlives the reload names nothing after it; check it here.
- `inst` (InstanceId): An id from models.spawn, or nil
- returns `valid` (boolean): true while the instance exists

```lua
if not models.valid(hero) then hero = models.spawn(man, {}) end
```

## models.visible(inst, on)

Shows or hides one of this script's instances.

A hidden instance isn't drawn and casts no shadow; it keeps its place and animation.
- `inst` (InstanceId): An instance this script spawned
- `on` (boolean): true shows it

## models.walkTop(model) -> height

The height of the face you stand on, in the model's own space.

The area-weighted middle height of the model's upward faces (khy/ModelShape.h), so one bump
does not lift it. A floor tile sunk by this much has its walking face at 0, where feet and
props stand, instead of a whole tile thickness above them.

- `model` (ModelId): From models.load
- returns `height` (number): Height of the walking face, model space

```lua
local top = models.walkTop(tile)
```

## models.without(model, options) -> model, dropped

A copy of a model with some of its meshes left out (by name, or all below a height).

For a pack model that comes with a part the game draws itself: names = parts of mesh names (any case), below = m in
the model's own space (a mesh whose top is under it goes). The same model and options give the same copy.

- `model` (ModelId): From models.load
- `options` (table): {names = {"Crate"}, below = 0.8}
- returns `model` (ModelId): The copy
- returns `dropped` (table): The names of the meshes left out

```lua
local chute, gone = models.without(models.load("POLYGON_BattleRoyale/SM_Prop_EmergencyDrop_01"), { below = 0.8 })
```
