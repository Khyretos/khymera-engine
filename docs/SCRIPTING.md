# SCRIPTING.md — Lua gameplay scripts

Garry's Mod-style scripting for creators who don't want to compile C++.
Code: `khy/ScriptVM.h` (the sandboxed Lua state), `khy/modules/ScriptModule.h`
(scripts in a game; bindings in `ScriptModule.cpp` and `ScriptBindings.cpp`);
tests: `tests/test_script_vm.cpp`. Examples, both in khy_demo:

- `games/first_lua_game/`: **your first game in Lua**, break-the-targets
  with a score HUD, a timer and a results screen, in one file. Press T.
  Its README walks through it.
- `games/showcase/scripts/toys.lua`: G builds a crate tower, B throws a
  ball, N clears (on a pad: RB tower, View ball, hold View to clear).

## Using it

- Put `*.lua` files in the game's `scripts/` folder (or point
  `KHY_SCRIPTS_DIR` at a folder). They load in name order at start,
  once every module of the game has started up, so a script's first line
  can already use what the game adds (`player.position()`, `view.mode`).
- **Hot reload:** save a file while the game runs and it reloads within
  half a second. Its old hooks, timers and spawned bodies are removed
  first, so nothing doubles up. Deleting a file unloads it.
- **Console:** the Scripts panel (F1 in khy_demo) lists scripts with
  their status, shows `print` output and errors, and runs one line of Lua
  (`print(camera.position())`).
- **Errors don't stop the game.** A broken hook is reported with
  `file:line` and a traceback and skipped; everything else keeps running.
- **Each script has its own globals.** `score = 0` in one file is not
  seen by another. Share on purpose: `shared.best = 42` (one table all
  scripts see), or events with `hook.Run("MyEvent", ...)`.
- **Realms:** `sv_*.lua` runs only where the game's physics is the truth
  (playing offline, or hosting); every other script runs on every
  player's machine. Hosting, joining or leaving loads/unloads `sv_`
  scripts by themselves. (Same prefixes as Garry's Mod; `cl_`/`sh_` run
  everywhere today.)

### Multiplayer

What an `sv_` script spawns while hosting shows up on every player's
machine: `physics.box`/`physics.sphere` bodies (moving with the host's,
like the level's crates), `breakable.box` (with or without FEMFX, breaking into the host's
pieces) and `breakable.ball` (thrown the same way; players who join
later don't see old throws). Removing one, or reloading the script,
removes it everywhere; what an `sv_` script made before you started
hosting goes out when you do. On a client these objects belong to
"(host)" in the Scripts panel and go away when you leave. Their `Break`
hook fires on clients too (with the client's own id for it).

On a dedicated server (`khy_server` with the `scripts` role,
docs/SERVER_HOSTING.md "Scripts") the same `sv_` and `sh_` scripts run
headless and replicate the same way; there `net.role()` is `"server"`,
`net.send` takes a player id to send to one player, and `server.*` adds
`say`, `kick`, `score` and `top` plus the `PlayerJoin` / `PlayerLeave`
hooks.

Scripts that aren't `sv_` run on every machine already, so what they
spawn stays local (each machine makes its own). Other state crosses with
`net.send`. How it works: docs/NETWORKING.md "Spawned objects" and
"Breakables".

### Calls

`net.send` is a message with no answer. When a player's script needs
one ("can I join court 3?"), it calls, and an `sv_` script handles:

```lua
-- sv_courts.lua: runs where the truth is (the host, a server, or alone)
local players = {}
net.handle("join_court", function(data, from)
    local court = players[data.court]
    if not court then return nil, "there is no court " .. tostring(data.court) end
    if #court >= 4 then return nil, "that court is full" end
    court[#court + 1] = from
    net.send("court", { court = data.court, players = court }) -- tell everyone
    return { seat = #court }
end)

-- courts.lua: runs on every player's machine
net.call("join_court", { court = 3 }, function(ok, answer)
    if ok then print("my seat:", answer.seat) else print("no:", answer) end
end)
```

- Every call gets exactly one answer, later (never inside `net.call`):
  `ok` is true with what the handler returned, or false with why not:
  the handler's own reason (`return nil, "why"`), `"no handler for
  'name' on the server"`, `"the server's handler for 'name' failed"`
  (a Lua error; the details are in the server's log, not sent to the
  player), `"the server is busy"`, `"no answer from the server"` (after
  10 s) or `"the connection to the server was lost"`.
- `net.call` returns false, and never answers, when it can't be sent
  (not connected). Without a callback it's sent all the same.
- **All or nothing**: when a handler refuses or fails, what it did is
  undone. On `khy_server` that is everything it sent, spawned, removed,
  kicked, scored and saved (`store.*`); in a hosted game, its `net.send`s
  and `store.*` saves (bodies and UI it changed stay). Lua variables are
  never undone, so check first, then change (as above).
- Offline or hosting, the `sv_` script is on this machine and answers
  it on the next frame: the same code works alone and online.
- One handler per name (a second `net.handle` replaces it; `nil` removes
  it); reloading the script removes its handlers.

### Synced tables

State everyone should see (who is on which court, the score, the queue,
the ranking) goes in a synced table: the `sv_` script keeps the rows,
every player's scripts watch them. A watcher gets the rows once, then
only what changed; a player who joins late or reconnects gets the rows
as they are, with no code of your own.

```lua
-- sv_courts.lua
local courts = net.table("courts")
courts:set(3, { court = 3, players = { "Kees", "Ann" }, score = "0-0" })

net.handle("point", function(data, from)
    local row = courts:get(data.court)
    row.score = data.score
    courts:set(data.court, row) -- every watcher of court 3 gets an "update"
    return true
end)

-- scoreboard.lua: on every machine
local court3 = net.watch("courts", { court = 3 }, function(event, key, row, old)
    if event == "insert" or event == "update" then print("court 3:", row.score) end
    if event == "delete" then print("court 3 closed") end
    -- "ready": the first rows are in; "error": row is nil, the third value says why
end)
```

- Keys are whole numbers or text; a row is what `net.send` carries (a
  table of plain values, about 400 bytes once encoded). `:set` replaces
  the whole row.
- A filter (`{ court = 3 }`) keeps the rows whose top-level fields are
  equal (numbers compare by value: `3` and `3.0` match). Without one,
  every row. When a row stops matching (the player moves to court 4)
  its watcher gets a `"delete"`; the court 4 watcher an `"insert"`.
- Changes are sent once a frame (a server tick), one per row however
  often it changed; a view's `:rows()` and `:get(key)` read its copy.
- Only where the `sv_` scripts run can a table change (`net.table` is
  an error on a client); watching works everywhere, alone too.
- A table belongs to the script that made it: reloading that script
  empties it, and watchers see only what's different after it ran
  again. A refused or failed `net.call` undoes its table changes too.
- Limits: 64 tables, 4,096 rows each, 32 watches per player, 4 filter
  fields. Every player may watch every table (per-player visibility is
  planned).

### Groups

One server can hold many rooms at once, like the courts of a sport
center: put each player in a group and they are only sent the players
and balls of their own group, plus any groups they choose to watch.

```lua
-- sv_courts.lua
net.handle("join_court", function(data, from)
    net.setGroup(from, data.court)   -- 1 to 10: this court's players and ball
    net.solid(from, true)
    return true
end)

net.handle("spectate", function(data, from)
    net.setGroup(from, 0)            -- the lobby
    net.showGroups(from, { data.court }) -- and watch this court
    net.solid(from, false)           -- walk through the ball, never touch it
    return true
end)

local ball = physics.sphere { pos = Vec(0, 1, 0), radius = 0.033, group = 3 } -- court 3's ball
```

- `net.setGroup(player, group)`, `net.group(player)`,
  `net.showGroups(player, { group, ... })` (up to 64; `{}` or nil:
  none), `net.solid(player, yes)`. Groups are 0 to 65535, 0 by default;
  players and bodies in no group are all in group 0.
- Only where the `sv_` scripts run (a server, or the host's game); on a
  client these are an error. `net.group` works everywhere.
- A body's group is set when it's made (`physics.box{ ..., group = g }`,
  `physics.sphere{ ... }`).
- What groups hide is what is sent: everyone's physics is still one
  world. Leaving forgets a player's group and makes it solid again.

## Faces and levels of detail

Facial animation on a skinned model's blend shapes (docs/FACIAL_ANIMATION.md):

```lua
face.expressions(inst)                      -- {"happy", "blink", "aa", ...}: what the model can do
face.expression(inst, "happy", 0.8)         -- eases to it; false when the model has no shapes for it
face.morph(inst, "jawOpen", 0.6)            -- one blend shape by name
face.say(inst, "Welcome.", 2.0)             -- the mouth moves through the text's vowels for 2 s
face.level(inst, 0.7); face.blink(inst); face.autoBlink(inst, false); face.clear(inst); face.morphs(inst)
```

Models switch to simpler meshes by themselves when small or far (docs/LOD.md): `models.lod(inst)` is the level now (0 = full
detail), `models.autoLod([on])` reads or sets the switch, `models.lodStats()` returns the instances below full detail, the triangles saved and the
impostor cards drawn last frame, `models.lodFade([seconds])` the cross-fade between levels (0 by default: switch at once; above 0 a dithered fade), and `models.lodBias([bias])` how far full detail reaches (2.0; 0.25..4). Far models with a baked impostor
(`khy_impostor`, the game's `impostors/` folder) are drawn as a card.

A VRM avatar (`.vrm`, e.g. from VRoid) loads with `models.load` like a `.glb`, with its face's shapes.

## The live editor from Lua

In developer builds, `editor.*` makes the editor's edits (docs/EDITOR.md "Edits and saving"): `editor.place(inst,
{pos=, yaw=, scale=, tint=, visible=})` moves a model a script placed and returns its saved name (`"level.lua#3"`),
`editor.light(slot, {pos=, color=, intensity=, range=})` does the same for a `light.point` light,
`editor.look{exposure=, sunFrom=, sunHeight=, sun=, fill=, fog=}` changes the mood (saved into the game's
`moods/`), `editor.undo()`, `editor.redo()`, `editor.dirty()`, `editor.save()` (true and what it wrote, or false and why),
`editor.open([on])`. A game's own editor panel (docs/EDITOR.md "Game panels", G497): `editor.panel{id=, title=, tip=,
settings = "<tune key>", notes = {...}, buttons = {...}}` (in every run, not only the editor's) and `editor.removePanel(id)`.
What the editor does on a controller is Lua too (docs/EDITOR.md "On a controller"): `editor.camera`, `editor.selected`, `editor.move`, `editor.snap`, `editor.model` and `editor.placeHere`.

Groups: `models.group(inst, "Trees")` (or `models.spawn(m, { pos = p, group = "Trees" })`) files a model under a folder of
that name in the editor's scene tree; slashes nest (`"Town/Shop 3"`), `""` takes it out, `models.group(inst)` returns it.
Only a name: drawing, physics and saving are untouched. Models of the same file with no group fold under that file's name
by themselves. In the editor, right-click a model: **Put in group** (kept by Save in `editor_placed.json` for models a
script placed), or drag it onto a group in the Scene tree. `models.inGroup("Park")` lists every model in that group or a
group inside it (`"Park/Oaks"`): a group's script walks them. `models.name(inst, "Big oak")` gives one model a name the
Scene tree shows instead of its file's (`""` takes it off; F2 in the tree does the same). Editor side: `editor.rename(inst,
name)`, `editor.renameGroup(from, to)` and `editor.groupInfo(path[, {icon = "tree"}])` -> `{id, icon, script}`, each one
undo step.

Nesting (Godot's node tree): `models.setParent(child, parent)` hangs one placed model under another (`nil` takes it off;
it returns `false, why` for a loop). The child stays where it is and follows from then on: `models.move` and `models.aim`
on the parent carry every model under it by the same change, at any depth. `models.parent(inst)` -> its parent or nil,
`models.children(inst)` -> the models right under it, `models.child(inst, "Door")` -> the child with that name (as
Godot's `get_node`). The editor's Scene tree shows the nesting (drag a row onto a row, right-click > Add Child). Kept in
`editor_placed.json` by the editor's Save.

Scene cameras: `camera.use(inst)` (or a placed model's name, or `nil` for the game's own camera again) makes the game look
from that model: its `"view"` part when it has one (+ Add > Camera), along its +z, tipped by the pitch the editor's
Inspector gives it, as wide as its field of view there. `camera.using()` -> that model or nil. A cutscene (`camera.path`,
`camera.hold`) still wins while it plays.

Prefabs (docs/EDITOR.md "Prefabs"): a model with its own lights, effects, sounds, models, named points and other
prefabs (a `"kind": "prefab"` part: scenes in scenes), one file per prefab in the game's `prefabs/`. `prefab.spawn(name, {pos=, yaw=, scale=})` places a copy and returns its model (the parts move with
it), `prefab.point(inst, part)` gives that part's world position and forward (where a torch's `fire` starts, a sword's `grip`),
`prefab.parts(name or inst)`, `prefab.list()`, `prefab.of(inst)`. Components (docs/EDITOR.md "Components"): `prefab.body(inst)` → its
physics body (for `physics.velocity`, `physics.impulse`, `physics.setPosition` to send a copy somewhere) or nil, `prefab.inside(inst)` → `{ {character = id} or {body = id}, ... }` in its
trigger area, `prefab.hit(inst [, n])` → hits left on a breakable one (it goes at 0), `prefab.role(name or inst)` → `"prop"`, `"weapon"`,
`"tool"`, `"interactable"` or `"pickup"`, `prefab.behaviour(name, {start = fn(inst), update = fn(inst, dt), entered = fn(inst, who)})`: what
every copy does (its Script component's file). `editor.where(inst)` → where any model stands and its size per axis (the console and tests).

Interactions (docs/EDITOR.md "Interactions"): tags and grab, sit and use shapes per asset in the game's `interactions.json`,
made in the editor. `interact.points(inst [, kind])` gives each shape where it is now ({name, kind, pos, forward, up, half,
hand, hands}), `interact.has(inst, tag)`, `interact.tags(inst)`, `interact.inside(inst, shape, pos)`,
`interact.near(pos, radius [, tag])` (instances, nearest first). `player.hold(model)` with no grip uses its first grab point.
A `body` shape is a collider: the engine keeps a solid box there for every copy and moves it with the copy (no Lua needed).
A thing's own animations (right-click it in the Scene tree > Animations...: its moving parts, slots, who can use it, keyed
animations): `interact.play(inst, name [, {loop = true, speed = -1}])` → its length in seconds (speed -1 plays it backwards,
get off as get on reversed; a one-shot stays at its last key), `interact.stop(inst)`, `interact.playing(inst)` → name, seconds,
finished, `interact.anims(inst)` → `{ {name, length, loop, for = {"player", "npc"}}, ... }`. The tags `use:player` and `use:npc`
say who may use it (`interact.has(inst, "use:npc")`). Named key poses of an interaction (the Animation editor's Interactions tab,
Keep pose: idle, aim, dump_end): `interact.poses(inst)` → `{ {name, id}, ... }`, `interact.pose(inst, name_or_id)` →
`{name, id, points = { hand_l = {name, id, kind, pos, forward, up}, stand = ..., ["bone:spine_02"] = ... }}` where each body
point of that pose is now, or nil. The in-betweens: `interact.between(inst, from, to, t)` → the same table for the body part
way (t 0..1) from key pose `from` to `to`: limbs lead and the body follows, turns take the short way, hands and elbows go round
the body instead of through it (nil when the thing lacks either pose). The Key poses list's In-betweens row plays them. A body
standing at a thing it rides with (a "stand" shape: a wheelbarrow) walks at the thing's speed while it holds on, its legs
from the body's walk clip (Walk_Loop) under the held pose; the Animation editor's Walk row previews it.
Impact points (the Object tab's Impact point: a hammer's face, a chisel's edge, a jackhammer's tip) have a form ("point",
"line" along the slot's x, "disc" facing its z), the hitting part's material and the speed it lands at; `interact.impacts`
gives them (a line also its ends `a`, `b`), and `interact.blow(inst, impact, material [, {thickness, size}])` →
`{kind, radius, depth, energy, force, cuts}` says what one blow does to that material: a hitter softer than the target
glances off (`cuts` false).

Slots (G135): places on a character's body where things are worn or carried (a hip, the back, a thigh holster), made in the
editor's Object tab (Slots > Body: hip_l, hip_r, back, or + slot on any bone) and kept with its other shapes in `interactions.json` as `{"kind": "slot", "bone": "pelvis",
"pos": [..], "rot": [..], "fits": ["sword"]}` (pos and rot in the bone's own space; `fits` empty takes anything). slots.*
has no slot built in: a character has the slots its file gives it. `slots.list(inst)` → {name, bone, pos, rot, fits} each,
`slots.where(inst, name)` → pos, forward, up (now, in the world), `slots.attach(inst, name, item)` → ok [, why] (the item
rides there every frame; it must carry one of the slot's `fits` tags), `slots.detach(item)`, `slots.add(inst, {name, bone,
pos, rot, fits})` → ok [, why] and `slots.remove(inst, name)` change the running game's slots only: the editor's Save
interactions keeps them.

Using things (docs/INTERACTION.md, task 208): `interact.add{inst | pos, size, name, actions = {"Pick up", {id, label, input}},
reach, priority, on = fn(id, action)}` → id makes something usable: walking up to it outlines it in white and prompts
"E Pick up the lantern" low in the middle; several actions show as a list (wheel / d-pad up-down). `interact.set(id, {...})`,
`interact.remove(id)`, `interact.focus()` → id, action, name (or nil), `interact.look{width, glow, color, debug, ...}`.
Needs the game's `khy::InteractionModule`; `button.add` buttons go through it too.

Textures: `models.texture(inst, file)` draws a model the script spawned with another texture in place of its albedo textures
(a pack's recoloured atlas; `nil` puts its own back). The editor's Surfaces section keeps one per copy or per asset
(docs/EDITOR.md "Surfaces").

## Motion capture and other rigs' clips

`models.retarget(target, source [, {inPlace = true, smooth = 0.03, loop = 0.2, feet = true}])` makes the source model's clips for
the target's skeleton, matched by bone name, and adds them to the target: it returns the first new clip's number (for
`models.play`), how many, and how many bones matched. The source can be a motion capture (`models.load("mocap/walk.bvh")`,
CMU and Mixamo names) or another character's rig. `inPlace` takes the hips' travel out, `smooth` smooths over that many
seconds, `loop` crossfades the end into the start, `feet` holds planted feet still so they don't skate (docs/MOVEMENT.md
"Foot contacts").

```lua
local hero = models.load("assets/animations/UAL1_Standard.fbx")
local first = models.retarget(hero, models.load("mocap/walk.bvh"), { inPlace = true })
models.play(models.spawn(hero, { pos = Vec(0, 0, 0) }), first, true)
```

## The API

Events, like GMod's `hook`:

```lua
hook.Add("Think", "my.id", function(dt) end)      -- every frame
hook.Add("Tick", "my.id", function(dt, tick) end) -- fixed 60 Hz
hook.Add("Contact", "my.id", function(c) end)     -- two bodies (not the player): c.a, c.b, c.speed, c.materialA, c.materialB, c.pos
hook.Add("Break", "my.id", function(id) end)      -- a breakable this script made came apart
hook.Add("BreakableHandover", "my.id", function(from, to, key) end) -- the editor moved a breakable into the scene: ids `from` now live on as ids `to` (Ctrl+Z hands back); key = the original's
hook.Add("EditorPanel", "my.id", function(id, button) end) -- a button on one of this game's editor panels (editor.panel{id=, buttons=}) was pressed
hook.Add("BreakableHit", "my.id", function(pos, velocity, h) end) -- the same hits as DebrisHit: where, how fast, then its table
hook.Add("DebrisHit", "my.id", function(h) end) -- a broken piece flew into a physics character: h.character, h.pos, h.velocity, h.speed, h.mass, h.energy (J), h.breakable
hook.Add("AnimEvent", "my.id", function(e) end)   -- a script model's clip passed a models.event, anim.event or an event placed in the Animation Studio: e.instance, e.clip, e.name (anim.*: also e.state, e.isEnd)
hook.Add("StateChanged", "my.id", function(e) end) -- an fsm machine changed state: e.machine, e.state, e.from, e.thing
hook.Add("CameraDone", "my.id", function() end)  -- a camera.path (not a looping one) reached its end
hook.Add("NetMessage", "my.id", function(name, data, from) end) -- net.send from another machine
hook.Add("InputStyle", "my.id", function(style) end) -- the player switched devices ("xbox", "keyboard", "touch"...): redo prompts built with input.promptText
hook.Add("Settings", "my.id", function(key) end)  -- the player changed a setting in the Settings menu ("graphics.bloom", your own key; "" after Defaults)
hook.Add("Init", "my.id", function() end)         -- once, after all scripts loaded; a script added or saved while the game runs gets its Init at once
hook.Add("Shutdown", "my.id", function() end)
hook.Remove("Think", "my.id")
hook.Run("MyEvent", ...)                          -- your own events between scripts
```

Timers: `timer.Simple(seconds, fn)`, `timer.Create(name, seconds, reps, fn)`
(reps 0 = forever), `timer.Remove(name)`, `timer.Exists(name)`.

Vectors: `Vec(x, y, z)` with `+ - * /`, `:length()`, `:normalized()`,
`:dot(v)`, `:cross(v)`. Every binding takes and returns these.

| Table | Functions |
|---|---|
| `khy` | `log(...)`, `time()`, `dt()`, `gameName()` (the game's own name: its game.json `title`, else its folder's), `exported()` (true in a game made with File > Export Game), and plain `print` |
| `physics` | `box{pos, size, density, material, color, velocity, bounce, friction, static, visible, glass, cloudy, group, layers, collidesWith}` (`layers`, `collidesWith`: a layer name, a list of names or a bit mask, game.json `"collisionLayers"`; `layer(name)` → its bit, `layers()` → the names; `setLayer(id, layers [, collidesWith])` changes them while the game runs, on a script's body or a prefab copy's, `layersOf(id)` → the two masks) / `sphere{pos, radius, ...}` / `capsule{pos, radius, height, ...}` (a pill, `height` end to end) / `wedge{pos, size, ...}` (a ramp rising toward +z) / `hull{points = {Vec, ...}, pos, ...}` (4 to 64 corners around `pos`, the shape with no dents around them) → id; turn any of them with `yaw` (degrees about up), `rot = Vec(pitch, yaw, roll)` in degrees or `quat = {x, y, z, w}` ("Turning bodies" below) (`visible = false`: collides but isn't drawn, an invisible wall; `glass = true`: see-through, tinted by `color`, `cloudy` 0 clear to 1 milky; the look reaches every player); `showHidden([on])` → on: draw the invisible ones faintly, on this machine (building a level; also a checkbox in the F1 Scripts panel); `remove(id)`, `position(id)`, `rotation(id)` → `Vec(pitch, yaw, roll)`, `{x, y, z, w}`, `setRotation(id, rot | quat)`, `setPosition(id, pos [, rot | quat])` (there at once, standing still; a script's body or a prefab copy's), `velocity(id)`, `setVelocity(id, v)`, `impulse(id, v [, point])`, `raycast(from, dir [, maxDist])` → `{pos, normal, distance, body, material}` or nil, `count()`; joints ("Joints" below): `joint{type, a, b, pos, posB, axis, min, max, frequency, damping, friction}` → joint or nil + reason, `motor(joint, mode [, target, maxForce])`, `jointValue(joint)`, `removeJoint(joint)` |
| `audio` | `impact(pos, material, intensity)` (material id or name), `materials()` → `{Stone = 1, Wood = 2, ...}`; the game's own files ([AUDIO.md](AUDIO.md) "Sounds and music from scripts"): `sound(file)` → id, `play(sound, {pos, volume, pitch, loop, near, range, fade, category, priority})` → voice (priority: how much it counts when all 32 voices play, default 1; a must-hear sound takes a quieter one's voice), `stop(voice [, fade])`, `move`, `volume(voice, v [, seconds])`, `playing`; `music(file or nil [, {fade, volume}])` crossfades; `bus(category [, v [, seconds]])`, `snapshot({music = 0.4, ...} [, seconds])`, `duck(by, target [, {volume, attack, release}])`, `clearDucks()` |
| `input` | `define(id, label, defaultKey [, padButton])` (pad button names: `"a"`, `"b"`, `"x"`, `"y"`, `"lb"`, `"rb"`, `"lt"`, `"rt"`, `"start"`, `"back"`, `"dpad_up"`...), `pressed(id)`, `held(id)`, `value(id)`; actions show up in the rebinding screen like any other. Button prompts ([INPUT.md](INPUT.md) "Button prompts"): `style([player])` → `"keyboard"`, `"xbox"`, `"playstation"`, `"switch"`, `"steamdeck"`, `"steamcontroller"` or `"touch"`, the device the player uses now; `prompt(action or button [, label, player])` → RML with the button's picture (for `ui.rml`); `promptText("{jump} jump, {sprint} run" [, player])` → RML; `glyph(action or button [, player or style])` → the picture's path (for your own `<img>`), or nil + why. In documents, `<prompt action="jump" label="Jump"/>` redraws by itself. Touch gestures ([INPUT.md](INPUT.md) "Touch screens"): `gesture(name, action)` presses the action for a frame per `tap`, `double_tap`, `long_press`, `swipe_up`/`down`/`left`/`right` or `two_finger_tap`; `gestures()` → this frame's `{kind, x, y}`. |
| `button` | Buttons in the world, for starting and stopping things in the game instead of with a key (`khy/WorldButtons.h`): `add{pos, label, reach = 2.2, action = "interact", press = fn(id)}` → id (walk within `reach` m of `pos` and the prompt "E label" shows low in the middle of the screen; a press of `action`, E or Y on a controller, runs `press`); `label(id, text)` (say what it does now: "Stop target practice"), `enabled(id [, on])`, `move(id, pos)`, `remove(id)`, `near()` → the button in reach (any script's) or nil, `count()`. In reach is measured from the player's feet when the game says where they are (C++ `ScriptModule::setPlayerFeet`; the showcase does), else from the camera's target. Build what it looks like yourself (a `physics.box` post); always give a running game a way out on the same button. Example: `games/first_lua_game/scripts/targets.lua` |
| `sign` | Signs in the world (`khy/WorldSigns.h`, task 220): a title and a line of text hanging at a point, facing the camera, fading out past 70% of `reach` and gone beyond it, on the players' UI (RmlUi) under the menus; the nearest 24 show. `add{pos, title, text, reach = 18}` → id (64 a script), `text(id, title [, text])`, `move(id, pos)`, `remove(id)`, `count()`. A script's signs go when it reloads. Example: `sign.add{ pos = Vec(0, 2.6, -5), title = "Brick", text = materials.get("brick").sign }` |
| `settings` | Every player setting by its `settings.json` key, and the game's own rows in the shared Settings menu ([GAME_SHELL.md](GAME_SHELL.md) "Settings", [settings_menu.lua](cookbook/recipes/settings_menu.lua)): `get(key)` → true/false, a number or a choice's value (`"graphics.upscaler"` → `"fsr2"`); `set(key, value)` applies and keeps it (`set("graphics.quality", "medium")`); `add{key, label, hint, kind = "toggle"/"slider"/"choice", tab, group, default, min, max, step, format, options, values}` a setting of the game's own, saved with the rest; `keys([tab])` → every setting with its tab, group, label, hint, kind, range or choices and value; `open([tab])`; `tabs()`. Hook `Settings` (key) on every change in the menu |
| `camera` | `position()`, `target()`, `forward()`, `fov()`: what the player sees (during a cutscene, its shot). `range([metres])` → metres: how far it draws (10..20000, 100 by default; set it for streamed terrain and impostor forests). Cutscenes in any game: `path(shots, opts)` (shots `{pos=, look=, fov=, t=}`; opts `loop`, `hold`, `blend`, `blendOut`, `seconds` when the shots have no `t`; returns its length), `hold(pos, look [, {fov=, blend=}])`, `release([blend])`, `directing()`, `shake(strength 0..1 [, seconds])`. Hook `CameraDone` when a path ends ([cameras](cookbook/cameras.md#cutscenes-in-any-game), `khy/CameraDirector.h`) |
| `video` | Film the game to an AV1 WebM with its sound: trailers, cutscenes, proof of a change (`Application::startVideoRecording`; the editor plays it in its Video window). `record(file [, {fps = 30, quality = 30, speed = 8, seconds}])` → true, or nil + reason (a relative `file` goes in the game's folder, `"user://name.webm"` in the player's recordings folder; nothing else, and only a `.webm`, so a script or mod cannot write outside the game; `quality` 0..63, lower is better and bigger; `speed` 0..13, higher encodes faster; `seconds`: stop by itself after that much game time); `stop()` → true, or nil + reason (writes the file); `recording()` → seconds so far, or nil. A picture is taken each 1/fps of game time, so with `KHY_FIXED_DT=60` the film runs at the real speed however slowly the computer draws. Phones and the web don't record. Same from outside: `./khy record <game> --seconds 10`, or `KHY_VIDEO_RECORD=<file.webm>` (`_SECONDS`, `_FPS`, `_QUALITY`, `_SPEED`). Example: `video.record("trailer.webm", {seconds = 20}); camera.path(shots)` |
| `matgraph` | Material graphs ([MATERIAL_GRAPH.md](MATERIAL_GRAPH.md)): `bake(graph [, {size, save}])` → `{name, physical, color, roughness, metallic, folder, files, model}` or nil + reason (graph: a `materials/*.matgraph.json` path or `{name, nodes = {key = {"type", pin = value}}, wires = {"a.pin -> b.pin"}}`; writes texture maps, a `.mtl` and a preview to `materials/<name>/`), `check(graph)` → `{ {code, message, error, node} }` |
| `mood` | The sky, sun, fog, colour look and ambience in one go ([MOODS.md](MOODS.md)): `set(name)` → true, or false and the reason (`"clear_day"`, `"golden_hour"`, `"sunset"`, `"night"`, `"misty_morning"`, ... or a mood file of the game's own in `moods/`), `current()` → name, `list()` → names |
| `fx` | Particle effects by name ([effects.lua](cookbook/recipes/effects.lua), [the list](PARTICLE_EFFECTS.md)): `play(name, pos, opts)` → true, or nil and the reason (an unknown name); `start(name, pos, opts)` → id (keeps going), `move(id, pos, opts)`, `stop(id)` (what's in the air finishes), `count()` → this script's running effects, `names()`, `define(name, effect)` → true, or nil and what's wrong (an effect as a Lua table, the fields of the YAML), `wind(vec)` (m/s; smoke and flakes drift), `flames{ noise, core, edge, flicker, haze, hazeSize }` → the look now (how every flame looks, [Flames](PARTICLE_EFFECTS.md#flames); fields left out stay); `opts`: `normal`, `velocity`, `scale`, `floor`. 8000 particles for all scripts together; the oldest go first |
| `decal` | Marks laid onto surfaces ([DECALS.md](DECALS.md)): `place(texture, pos, opts)` → id, or nil and the reason (a built-in, `textures()` lists them, or `assets/decals/<name>.png`; the OpenGL renderer draws no decals and gives nil); `opts`: `normal` (out of the surface, default up), `size` (m, default 1), `depth`, `angle` (radians), `color`, `opacity`, `roughness` (0.05 wet, -1 keeps the surface's), `life` and `fade` (s; 0 stays); `remove(id)` → true if it was there, `clear()`, `count()`. 1024 at once; the oldest go first |
| `light` | Lamps ([lamps.lua](cookbook/recipes/lamps.lua)): `point{pos, color, intensity, range, shadows}` → id, or nil and the reason when every light is in use (16 in all: light 0 is the sun, and a game's own lights take slots too); `range` in metres (default 10; 0 = reaches everywhere); `shadows = true` casts shadows (the first 4 lights that ask); `move(id, pos)`, `set(id, {color, intensity, range, shadows, on})` (missing fields stay as they are), `remove(id)`, `count()` → this script's lights |
| `probes` | Light probes (ENG-F15, [RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md) "Light probes"): `bake{min=, max=, spacing=2, rays=256, bounces=2, albedo=0.45}` → true, or nil and the reason (without `min`/`max`: around the level's static boxes) bakes the light from all around into a box of points over the next frames, from the static collision, the sky and the sun, with the colour of script-built boxes; inside the box it replaces the sky's ambient (rooms go dim, a sunlit carpet bounces red). `live = true` (and `keep = 0.85`, `budget = 2` ms): afterwards the probes keep relighting themselves, so a moving sun, a lamp switched on or a door opened lights the room (ENG-F01, "Live light probes"); `live(on [, {keep, budget, rays, albedo, instant}])` → true, or nil and why (needs a grid; `instant = true`: the whole grid relit every frame from surface patches its rays found once, "Instant bounce", the player's `graphics.instantBounce` can turn it back to slices); `progress()` → 0..1 while baking, nil when not; `info()` → `{min, max, count, spacing, live, sweeps, instant, instantMs, patches, build}` or nil; `save(name)` → `probes/<name>.kkprobes`; `load(name)` (a game's scenes folder first, then `probes/`); `clear()`; `visibility([on])` → whether probes are kept from leaking through walls (ENG-F01, "Probe visibility"; the player's `graphics.probeVisibility`); `glow([scale])` → how much glowing materials light the probes, the game's share (0..1, times the player's `graphics.glowLight`). `KHY_LIGHT_PROBES=0` hides them |
| `mist` | Ground mist that reacts ([RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md#ground-mist); needs the Vulkan renderer): `set{size=128, extent=64, thickness=1.4, density=0.55, coverage=0.75, patchSize=9, drift=0.35, refill=0.12, drag=1.1, push=1, base=0, wake=1, gust=1, wind=0.5, turbulence=1, swirl=1, slump=1, heaviness=1}` → true (turns it on; fields left out keep their value), `off()`, `push(pos, radius [, velocity])` (something is there this frame: call it every frame, at the thing and inside the mist, never at a third-person camera), `gust(pos, dir, strength [, radius [, spread]])` (a burst of air, once: a swing, throw, landing or blast; dir Vec(0,0,0) = all ways out), `wind([x, z])` → x, z (the wind it drifts with; no arguments: the weather's), `at(pos)` → 0..2.5, ground (how much mist stands there, and the height of the ground under it), `ground(on)` (true: the mist lies on the script's terrain; call again after sculpting), `focus([pos])` (the mist's square follows pos; without, the camera), `info()` → `{on, ms, size, extent, pushes, moved}` (pushes: how many of the last frame's pushes reached the mist; moved: how much mist is off its rest) |
| `portal` | Light portals (ENG-F17, [RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md) "Light portals"): `add{pos, normal, width, height, room = {min = Vec(...), max = Vec(...)}, tint, intensity}` → id, or nil and the reason (8 at most) makes a window or doorway that lets the live sky into its room box: inside the box the sky's ambient comes only through the room's portals (each its exact diffuse share, so the floor in front of a window is brighter than the wall beside it) plus `leak` of it; it follows the time of day and moods, nothing to bake. `normal` points into the room. `remove(id)`, `leak([share])` → the share of open sky left inside rooms (0.15, standing in for light bounced about the room). |
| `models` | `load(name)` → model (an asset name: a model in the game's own `models/` folder by file name, e.g. `"Fox"` for `models/Fox.glb`, or from an installed pack, e.g. `"SM_Prop_Crate_01"`, or `"POLYGON_NatureBiomes_AridDesert/SM_Env_Rock_01"` for one pack's when several have the name, or a path inside the game's folder; nil + reason if missing), `spawn(model, {pos, yaw, scale, tint})` → instance, `move(inst, pos [, yaw, scale])`, `remove(inst)`, `tint(inst, Vec)`, `glow(inst, material, Vec [, texture])` → how many materials changed (that material of the instance's model glows: linear colour times strength, `{0,0,0}` off, `""` every material; every copy of the model changes, and it lights the light probes, ENG-F01), `visible(inst, bool)`, `play(inst, clip [, loop, speed])` (clip name or number; nil stops), `event(model, clip, seconds, name)` (an animation event: the `AnimEvent` hook runs each time a script model playing that clip passes `seconds`, a looping clip every cycle; `event(model, clip, nil)` clears the clip's; [MOVEMENT.md](MOVEMENT.md) "Animation events"), `clips(model)` → names, `bounds(model)` → min, max, `position(inst)` → pos, yaw, `bonePosition(inst, bone)` → Vec (a bone in the world now, e.g. `"foot_l"`; nil without it), `share(inst [, on])` → shares a pose (crowds, ENG-F73), `stats()` → `{draws, instanced, shared, copies}`, `mirror(model, clip [, name])` → the mirrored clip's number (a left-handed swing from a right-handed one), `boneNames(model [, {fileName = canonical}])` → names bones retargeting can't place; without a table, `{fileName = canonical}, {unrecognised}` |
| `anim` | Clips played from code with fades, layers, mixers and events ([ANIMATION_PLAYER.md](ANIMATION_PLAYER.md)). `play(inst, what [, fade \| {fade, mode, curve, layer, speed, loop, start, inertialize}])` → state id (`what`: a clip name, a transition, a mixer's name or a state id; `mode`: `fixedSpeed`, `fixedDuration`, `fromStart`, `normalizedSpeed`, `normalizedDuration`, `normalizedFromStart`; `curve`: `linear`, `smooth`, `easeIn`, `easeOut`), `stop(inst [, layer, fade])`, `inertialize(inst, on [, halfLife])` → on, halfLife (switch at once, the old motion dies out instead of cross-fading), `layer(inst, n [, {weight, fade, mask = {bones}, maskWeight, additive, fromRest, speed}])`, `mixer(inst, name, {kind = "linear"\|"2d"\|"cartesian"\|"manual", param, paramY, children})` → state id, `set(inst, param, value [, rate])`, `get(inst, param)`, `weight(inst, manualMixer, child, w)`, `state(inst, state)` → `{id, key, time, normalized, length, weight, target, speed, loop, playing, finished, layer}`, `time(inst, state, normalized [, fireEvents])`, `speed(inst, state, speed)`, `event(inst, state, at, name)` / `event(inst, state, "end", at)` / `event(inst, state, nil)`, `transitions(inst, file or JSON)` → true or nil + why, `rootMotion(inst)` → Vec, `extractRootMotion(model [, bone])` |
| `breakable` | Objects that really break: FEMFX ones when the game has FEMFX, rigid pieces on Jolt otherwise (docs/BREAKABLES.md "Without FEMFX"; local only, `ball` is FEMFX only, and `blast(pos, radius [, impulse])` → bonds broken is Jolt only). `box{pos, size, material, pattern, cells, chunk, velocity, arm, yaw | rot | quat}` → id (turned like `physics.box`: `yaw` degrees about up, `rot` Euler degrees, `quat` = `{x, y, z, w}`; Jolt pieces only) (material `glass`, `stone`, `wood`, `ice`, `iron`, or any `materials` id such as `cardboard`, `plastic` or `concrete`: a cardboard or plastic box made from a model is hollow, a `shell` thick; pattern `shards`, `voronoi`, `splinters`, `radial`, `solid`, default by material), `ball{pos, radius, velocity, material}` → id (iron by default: a projectile), `remove(id)`, `broken(id)`, `pieces(id)`, `count()`, `flying([minSpeed])` → the pieces flying faster than that now (Jolt). The `Break` hook says when one breaks; `DebrisHit` when a fast piece hits a physics character. |
| `bullet` | Bullets that go through what they hit by what it is made of (`khy/ScriptBullets.h`, khy::Projectiles, [MATERIALS.md](MATERIALS.md) `bullet_resistance`, `bullet_limit`, `ricochet`): `fire(from, velocity [, {mass = 0.008, diameter = 0.009, drag, life = 2, min_speed, max_hits, ignore = body, push = 1}])` → the hits in order, each `{pos, normal, body, material, speed, out, exit, through, ricochet, stopped, energy}` (`speed` m/s arriving, `out` m/s leaving, 0 = it stayed in; the whole flight at once, and what it hits is pushed); `made(body, id)` says what a body is made of (a `materials` id; breakable pieces know their own; else its sound material: metal is steel plate), `made(body)` → id or nil. A sheet (steel, aluminium, cardboard, plastic) stops anything slower than its limit speed and slows the rest by the Recht-Ipson rule; tune it with `materials.define`. Example: `docs/cookbook/recipes/bullets.lua` |
| `fastener` | Nails, screws, bolts, straps and glue that hold breakable pieces and give (`khy/Fasteners.h`, [BREAKABLES.md](BREAKABLES.md) "Fasteners"): `add{kind, pos, axis, strength, shear, length, pull, reach}` → id or nil, `near(pos [, radius])` → ids nearest first, `get(id)` → `{kind, pos, axis, pull, load, strength, shear, holding, into_world}`, `pull(id, amount)` → true when out, `release(id)`, `remove(id)`. The `FastenerLetGo` hook says when one lets go; `breakable.release(id, part [, push])` then frees a structure's part whole, `breakable.partOf(id, body [, pos])` names it. |
| `materials` | What things are made of, shared by every game and the engine (`khy/MaterialLibrary.h`, [MATERIALS.md](MATERIALS.md), task 220): `get(id)` → `{id, label, about, sign, density, compression, tension, shear, hit_strength, young, poisson, crush_energy, breaks, cell_spread, piece, grain, dent, stretch, crease, fold_give, shell, bullet_resistance, bullet_limit, ricochet, crack_strength, crack_run, tear_strain, contact_time, rubble_friction, rubble_bounce, rubble_spin_loss, rubble_weight (how its loose pieces move: G542), color, metallic, roughness, sound, particles, indestructible}` or nil (`breaks` is "shatter", "burst", "crack", "splinter", "crumble", "bend", "tear" or "none"); `names()` → every id, the built-in ones first (stone, concrete, brick, wood, steel, glass, aluminium, car_glass, tempered_glass, ice, cardboard, plastic, kevlar, adamantium; `shell` is the wall thickness in m of a hollow thing made of it, 0 = solid); `impact(id, {mass, radius, speed, thickness, size})` → `{kind, radius, depth, energy, force}`: what one blow does to it (kind "none", "chip", "break", "shatter", "dent" or "tear"; ductile ones by the energy, brittle ones by the force); `define{ id = {fields...} }` adds or changes materials for every script (`like = "brick"` starts from another; fields left out keep their value) → true, or nil and what is wrong. `breakable.structure` parts and `breakable.box` take any of them as `material` (a cardboard box from a model is hollow and its pieces are cardboard). Example: `materials.define{ base_wood = { like = "wood", hit_strength = 800 } }` |
| `charge` | The charged strike ([COMBAT.md](COMBAT.md) "Charged strikes", `khy/ChargedStrike.h`): `update(key, dt, held [, settings])` → `{charging, held, charge, sweet, windBack, released, tap, force, radius, damage}` every frame (settings: an item's `charge` block; the longer it is held, up to `max_s`, the further it winds back and the harder it hits; let go in the sweet spot for a bonus), `state(key)` → the same or nil, `cancel(key)` (knocked out, item changed) |
| `vehicle` | Jolt vehicles from a model with separate wheels ([VEHICLES.md](VEHICLES.md) "From Lua"): `spawn(model or placed id [, pos, yaw])` → id or nil + why (two wheels: a motorcycle, four: a car), `drive(id, {throttle, brake, steer, handBrake})`, `state(id)` → `{pos, yaw, speed, rpm, gear, wheelsOnGround, seat}`, `reset(id [, pos, yaw])`, `remove(id)`; a tipper: spawn's `tray = {tilt, speed, force, part}` and `vehicle.tip(id [, on])` → the tray's angle; `player.ride(id)` sits the player on it |
| `player` | The player's body in Chaos Buddies and Kreative Destruction (their game table, not the engine; `docs/api/lua/player.yaml` lists all): moving (`position`, `teleport`, `facing`, `jump`, `crouch`, `slide`, `speedScale`, `down`, `ride`), hands and held things (`hold`, `held`, `heldItem`, `holdAdjust`, `stow`, `holster`, `carry`, `pickUp`, `reach`, `hand`, `grip`, `gripRolls`, `handsInPiece`), swings (`strike`, `swing`, `swinging`, `endStrike`, `charge`, `chargeTick`, `windup`, `swingClearance`), the camera (`aim`, `view`, `look`, `seeThrough`, `captureMouse`, `freeMouse`) and checks (`poseCheck`, `verifyMotion`, `motionReport`) |
| `p2` | Chaos Buddies' split-screen second player (a game table): `joined`, `position`, `teleport`, `facing`, `camera`, `pressed`/`held` (their own controller), `hold`, `holdAdjust`, `carry`, `reach`, `strike`, `aim`, `windup`, `grip`, `loseGrip`, `slide`, `speedScale`, `down`, `body`, as `player.*` for the second seat |
| `ui` | RmlUi documents. `open(rml)` / `load("file.rml")` (next to the scripts) → doc, `text(doc, id, text)` (plain text, shown as typed), `rml(doc, id, markup)`, `class(doc, id, name, on)`, `property(doc, id, name, value)`, `show(doc, bool)`, `menuOpen()` → true while the game's own menu (title, pause, settings) is open (hook `Menu` (open) fires when it opens or closes, also while the game is paused), `close(doc)`, `onClick(doc, id, fn)`, `draggable(doc, id [, on])` (a copy follows the pointer), `onDrop(doc, id, fn(draggedId, targetId))` (something draggable landed on the element or inside it), `animate(doc, id, property, value, seconds [, easing [, repeat]])` (the property glides there; easing `cubic-out` by default, or `linear`, `back-out`, `elastic-in-out`, `bounce-out`... any of quadratic, cubic, quartic, quintic, sine, circular, exponential, back, elastic, bounce with `-in`, `-out` or `-in-out`; repeat 0 = forever, negative = there and back), `profile()` → `"phone"`, `"desktop"` or `"console"` (the kind of screen, [INPUT.md](INPUT.md) "Phone, PC and console"; every document's body also has the class `khy-phone`/`khy-desktop`/`khy-console` and `khy-portrait`/`khy-landscape` for RCSS, and `khy-touch` while the on-screen touch controls show) |
| `scene` | `list()` → names in the game's own `assets/scenes/` folder and the shared `assets/scenes/`, `load(name, origin)` → scene, missing count (or nil + reason), `unload(scene)`, `spawnPoint(scene)` → pos, yaw |
| `net` | `role()` (`"offline"`, `"host"`, `"client"`), `isServer()`, `connected()`, `playerId()`, `players()` → `{ {id, name}, ... }`, `send(name, data)`: from a client to the host, from the host to every client; `data` is nil, a boolean, number, string or a table of those (about 500 bytes encoded, one network event); `call(name, data [, function(ok, answer) end])` → sent? and `handle(name, function(data, from) end)`: a question to the host and its answer ("Calls" below); `table(name)` → a synced table (host/server only: `:set(key, row)`, `:get(key)`, `:remove(key)`, `:rows()`, `:count()`, `:clear()`) and `watch(name [, filter] [, function(event, key, row, old) end])` → a view (`:rows()`, `:get(key)`, `:ready()`, `:count()`, `:stop()`) ("Synced tables" below) |
| `rays` | Ray-traced sun and moon shadows (ENG-F07, ENG-F86; [RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md) "Software ray tracing"): `shadows([mode])` switches to `"off"`, `"khy"`, `"classic"`, `"khy_software"` or `"classic_software"` and returns the mode in use (no argument: just returns it; on a GPU without ray query, or with `KHY_SOFTWARE_RAYS=1`, `"khy"` and `"classic"` run as their `_software` kind and say so; a `KHY_SHADOW_RAYS` set at launch wins); `info()` → `{rayQuery, software, ms}`: whether the GPU has ray query, whether the rays run on the compute BVH, and the shadow pass's GPU time in ms (measured only with `KHY_SHADOW_RAY_TIMING=1`, else 0; averaged over up to the last 2 seconds). For comparing the modes side by side |
| `clock` | Time of day ([MOODS.md](MOODS.md) "Time of day"): `start{hour, dayLength, noon, sunrise, sunset}`, `set(hour)`, `pause`, `resume`, `stop`, `hour()`, `time()` → "07:30", `isDay()`, `running()`, `sun()` → direction, elevation, `dayLength([seconds])`; hooks `Dawn`, `Dusk`, `Hour` (e.hour) |
| `profile` | The profiler ([PROFILING.md](PROFILING.md)): `capture([seconds, path])` records zones, frame times, GPU time and memory to a trace file Perfetto opens and returns its path (or nil and why), `stop()` ends one now, `active()`; `push(name)` / `pop()` put a zone round part of your script; `modules([limit])` → the slowest modules' CPU ms, `{name=, avg=, max=, last=}`; `frame()` → average and worst frame ms. |
| `loc` | Words in the player's language ([LOCALIZATION.md](LOCALIZATION.md)): `tr(key [, args])` (`{name}` filled from a table; numbers are written the player's way), `plural(key, n [, args])` (the CLDR form for n, `{n}` is n), `select(key, choice [, args])`, `has(key)`, `language()`, `set(code)` → false when there is no such language, `languages()` → `{code=, name=, rtl=, strings=}`, `rtl()`, `number(n [, decimals])`, `display(text)` (right-to-left order; `ui.*` does it for you), `load(path)` (a file or folder), `missing()` → keys no language had. A game's own words go in `<game folder>/locales/*.json`. |
| `subtitles` | Captions ([ACCESSIBILITY.md](ACCESSIBILITY.md)): `say(text [, {speaker=, duration=, kind="speech"/"sound"/"note"}])` → id (text is localized: English text with an entry, or `"@key"`), `remove(id)`, `clear()`, `enabled()`. |
| `accessibility` | What the player turned on: `reduceMotion()`, `highContrast()`, `screenReader()`, `colorBlind()` → "off"/"protanopia"/"deuteranopia"/"tritanopia"; `announce(text [, interrupt])` speaks to a screen reader, true when it did. |
| `terrain` | Hills and valleys ([TERRAIN.md](TERRAIN.md)): `create{size, resolution, pos, height, seed, ridged, island, plain, plainHeight, image, flat, layers, saved}` → true, `height(x, z)` → y, on, `ground(pos)`, `normal`, `slope`, `raise/lower(pos, radius, metres)`, `smooth(pos, radius [, strength])`, `flatten(pos, radius [, height, strength])`, `paint(pos, radius, layer [, strength])`, `scatter{model, density, layer, maxSlope, scale, align, solid, clear}` → group, count, `unscatter(group)`, `scattered()`, `layer(layer, {name, color, texture, scale, tint, roughness})`, `look{textured, heightBlend, triplanar, detiling, virtual, texelsPerMetre, liveSteepness, bakesPerFrame}` (virtual = the layers baked into a virtual texture), `virtualStats()` → {pages, capacity, wanted, missing, made, mipBias, atlasMb, ...} or nil, `hole(pos, radius [, cut])` → hole samples, `isHole(x, z)`, `info`, `remove` Keeping and weathering: `save(name)` → `terrain/<name>.kkterrain` (heights and paint; `create{saved = name}` loads it), `erode{droplets, seed, ...}` (rain wearing valleys), `river{source, width, depth, layer}` → its points (a channel down to the edge or a lake), `biomes{seed, scale, blend, {layer, height = {lo, hi}, slope = {lo, hi}, moisture = {lo, hi}}, ...}` (layers painted by where they are). |
| `twod` | 2D games ([TWO_D.md](TWO_D.md)): `camera(x, y [, height])`, `background(r, g, b [, a])`, `atlas(name, image, columns, rows [, {smooth}])`, `tilemap{atlas, rows, legend, oneway, passable, tile, origin, z, parallax, solid, color}` → id, `tile(map, x, y [, tile])`, `sprite{atlas, frame, pos, size, anchor, z, color, flip, rotation, unlit, body}` → id, `set(id, {...})`, `animate(id, {frames, fps, loop})`, `remove(id)`, `body{pos, size, gravity, solid, static}` → id, `velocity(id [, vx, vy])`, `position(id [, x, y])`, `state(id)` → `{ground, ceiling, wall}`, `overlaps()`, `gravity(x, y)`, `ray(from, dir, length)`, `light{pos, color, intensity, radius}` → id, `lightAt(id, pos)`, `ambient(r, g, b)` |
| `nav` | Pathfinding ("Finding the way" below): `build({radius, height, climb, slope, cell, tile, dynamic})` → true, info, `path(from, to)` → points, partial, `walkable(from, to)`, `nearest(pos [, reach])`, `move(from, to)`, `random(centre, radius)`, `obstacle{pos, size, yaw}` or `{pos, radius, height}` → id, `remove(id)`, `ready()` |
| `ai` | Creatures with a mind ("Creatures" below, docs/AI.md "Lua"): `add(inst, species)`, orders `goTo/follow/attack/hold/flee/fetch/free`, `anims(inst, {idle, walk, run, ...})`, `actor(id, pos [, species, velocity])`, `doing`, `need`, `knows`, `noise`, ... |
| `weather` | Weather ([MOODS.md](MOODS.md) "Weather"): `set(name [, seconds])` (clear, partly_cloudy, overcast, drizzle, rain, storm, fog, snow, blizzard, heat, or your own) → true, or false and why, `random(min, max [, transition])` / `random(false)`, `define{name, clouds, rain, snow, fog, wind, gust, temperature, lightning, sunlight, ambient, saturation}`, `config{types, transitions}`, `types()`, `current()`, `changing()`, `wind(degrees)`, `time(hour)` (`nil`: the clock's), `ground(wetness, snow)`, `state()` → numbers (wetness, snowCover, rainFall, snowFall, windVector, temperature, flash, visibility...), `particles(on)`, `lighting(on)`, `stop()`; hooks `WeatherChanging` (e.from, e.to), `WeatherChanged`, `RainStarted`, `RainStopped`, `SnowStarted`, `SnowStopped`, `Lightning` (e.distance, e.bearing, e.delay), `Thunder` (e.distance) |
| `water` | Lakes, ponds and pools (ENG-F30, `khy/ScriptWater.h`): `lake{x, z, size, level, wind, direction, choppiness}` → id puts a square of water `size` metres across at height `level`, with waves from `wind` (m/s; 0 = still as glass), `direction` (degrees) and `choppiness` (0..1); the waves are the open sea's (`khy::OceanWaves`), kept to a lake's short fetch. Make it larger than the basin: the terrain hides what lies under the ground. `river{path, width, flow, ripples, wind, direction, choppiness}` → id (ENG-F87) fills a channel with the same water: `path` is `terrain.river`'s list of points (they sit at the water's height), `width` the channel's (the water reaches a little under its banks); its corners are rounded, it never runs uphill, and its waves are ripples a fraction of its width long (wind 1, choppiness 0.2 unless given). The ripples drift downstream at `flow` m/s (default 0.8; 0 = still), up to 2.5 times faster down steep stretches and slower at the banks, and `height` follows them. Small ripples the mesh is too coarse for are drawn per pixel and drift with it (`ripples`, default 1; 0 = none, up to 4). Stop the path short of the land's edge (`terrain.river` runs to it), or the water's end hangs in the air. `sea{level, wind, direction, choppiness, bank}` → id is the open sea: everywhere at `level` (default 0), drawn on a grid round the camera out to the horizon (12 km), land above it hiding it; one at a time (a second call replaces it), wind 6 and choppiness 0.5 unless given, and `height`/`depth` give it wherever no lake or river is. `set(id, {level, wind, direction, choppiness})` (missing fields stay; a river keeps its path's heights), `remove(id)`, `height(x, z)` → the surface's height there now, or nil away from every lake and river (float a boat or a duck on it), `depth(pos)` or `depth(x, y, z)` → metres under the surface (negative above it), or nil, `lakes()` → how many (rivers count). The water's edge (ENG-F87), on both `lake` and `river` when made: `foam` (default 1, 0 = none, up to 4) is a thin line lapping along every shore plus white water in bends and rapids, `shallows` (default 1, 0..2) lets the bed show through near the bank, `bank` (metres, default 1) is how high up the bank the ground is wet; on a terrain both mark the ground under them wet, so nothing is scattered there (see TERRAIN.md). Players turn foam and wet banks down or off in Settings (WATER). 16 lakes and rivers at most; a script's go with it |
| `world` | A streamed world ([SCENES.md](SCENES.md) "Streaming a big world"): `stream{grid or cells, loadRadius, unloadRadius, requiredRadius, maxLoaded, maxLoading, maxStarts, loadTimeout, retryDelay, maxRetries, followCamera, load = fn(cell), unload = fn(cell)}` → true, or false and why; `focus(id, pos)`, `unfocus(id)`, `state(name)`, `loaded()`, `loading()`, `ready()`, `progress()`, `distance(name)`, `pin(name [, on])`, `force(name [, on])`, `done(name)` / `failed(name, why)` (for a load that answered `"pending"`), `stop()`; hooks `CellLoaded`, `CellUnloaded`, `CellFailed` |
| `music` | Adaptive music ([AUDIO.md](AUDIO.md) "Adaptive music"): `define{segments, transitions, stingers}` / `load(file)`, `play(segment)` (on the next beat or bar by the rules), `playNow(segment [, fadeIn])`, `stop([fade])`, `stinger(name)`, `intensity([v])`, `param(name [, v])`, `current()`, `pending()`, `playing()`, `beat()`, `bar()`, `position()`; hooks `MusicBeat`, `MusicBar`, `MusicSegment`, `MusicEnded`, `MusicStinger` |
| `timeline` | Cutscenes and scripted sequences ([TIMELINE.md](TIMELINE.md)): `create{duration, wrap, tracks, events, markers, spans, clips, subs}` / `load(file)` → timeline, `play(tl [, {from, speed, wrap}])`, `pause`, `resume`, `stop`, `seek(tl, t [, fireEvents])`, `seekToMarker(tl, name)`, `speed(tl [, v])`, `time`, `duration`, `playing`, `finished`, `loops`, `bind(tl, target [, property], fn(property, value))`, `unbind`, `json(tl)`, `destroy`, `exists`, `count`; hooks `TimelineEvent`, `TimelineMarker`, `TimelineActive`, `TimelineClip`, `TimelineDone`, `TimelineLoop` |
| `bt` | Behaviour trees ([AI.md](AI.md) "Behaviour trees"): `create(node [, {seed}])` → tree (a node is `{"sequence", child, ...}`, `{"reactive_selector", ...}`, `{"repeat", 3, child}`, `{"cooldown", 5, child}`, `{"check", key, "<", 30}`, `{"condition", fn}`, `{"action", fn [, onAbort]}`, `{"wait", s}`, `{"set", key, v}`...; leaves are `function(bb, dt)`), `define(name, node)` (a tree other trees use by name), `tick(tree, dt)` → `"success"`, `"failure"` or `"running"`, `set(tree, key, v)`, `get(tree, key)`, `reset(tree)`, `destroy(tree)`, `status(tree)`, `describe(tree)` → text, `exists(tree)`, `count()` |
| `fsm` | State machines ([STATE_MACHINES.md](STATE_MACHINES.md)): `define(name, machine)` (a table or JSON text: `{states = {{name=, on={event=target}, always={...}, after=, go=, enter=fn, exit=fn, update=fn, states={...}, parallel=, history=, anim=}}, transitions={...}}`), `create(name or machine [, {thing, model, auto}])` → machine (steps itself unless `auto = false`), `send(m, event)` → known, `update(m, dt)`, `go(m, state)`, `push(m, state)`, `pop(m)` → went back, `state(m)` → `"Combat.Attack"`, `is(m, state)`, `time(m [, state])`, `set(m, key, v)`, `get(m, key)`, `condition(name, fn)`, `save(m)` → JSON text, `load(m, text)` → ok, why, `spec(name or m)` → JSON text, `describe(m)` → text, `destroy(m)`, `exists(m)`, `count()` |
| `store` | What outlives the session ("Saving" below): `save(name, value)` → true or false, reason; `load(name [, default])`; `add(name [, n])` → new count; `remove(name)`; `keys([prefix])` → names in order |
| `saves` | Save slots for a "Load game" menu ([SAVING.md](SAVING.md)): `write(slot, data [, {title, playtime}])`, `read(slot)` → data, info, `list()` newest first, `exists`, `remove`, `version([n])`, `migrate(from, fn)` |

Everything a script makes (bodies, models, lights, breakables, documents,
scenes, click handlers) belongs to it: reloading, unloading or stopping
the script removes it all. Ids from another script, or made up, are an
error naming the id. Each kind has a per-script budget
(`ScriptModule::max*PerScript`: 2,000 bodies, models and joints, 64
breakables, 16 documents, 4 scenes).

### Characters

`character.spawn{pos = Vec(0, 0, 0)}` makes a walking capsule (the controller the players use) that stands on the
level's bodies and on a loaded scene's collision, climbs steps up to `stepUp` (0.35 m) and slides along walls. Steer it
each Tick with `character.move(id, Vec(vx, 0, vz))` (metres per second, optional `true` to jump) and read it with
`character.position`, `character.velocity` and `character.grounded`. It draws nothing; put a model on it with
`models.spawn` if it should be seen. It is the script's own (64 at most, gone on a reload). A script that walks an
exported dungeon from the entrance to the boss is made by `tools/gen/dungeon_walker.py` (docs/WORLD_GENERATORS.md,
"Walking a dungeon in the engine"). A dedicated server's scripts have it too (the character lives on the server only).

### Joints

`physics.joint{...}` holds two script bodies together (`a` and `b`), or
one to the world (leave `b` out). Points and axes are in world space, as
the bodies stand when you make it; removing a body removes its joints.

| `type` | What | Fields |
|---|---|---|
| `"hinge"` | doors, wheels, flaps, a see-saw | `pos` (where it turns), `axis` (turns about it), `min`/`max` (degrees from now, within -180..180), `friction` (N·m) |
| `"slider"` | drawers, lifts, pistons | `pos`, `axis` (slides along it), `min` and `max` (metres along the axis from now; give both), `friction` (N) |
| `"spring"` | bouncy links, suspension | `pos` (a's end, default its centre), `posB` (b's end, or the world point), `frequency` (Hz, default 2: 1 soft to 5 firm), `damping` (0 bounces to 1 settles, default 0.3), `min`/`max` (shortest and longest; default its length now) |
| `"rope"` | ropes, chains, a grappling line | like spring, but only pulls: slack up to `max` (default its length now) |
| `"ball"` | a chain link, a ball joint | `pos` (where they join, default halfway) |
| `"fixed"` | welds | none: they stay as they are now |

Hinges and sliders take a motor: `physics.motor(j, "velocity", 90)` turns
a hinge at 90 degrees a second (sliders: m/s), `physics.motor(j,
"position", 30)` drives it to 30 degrees (sliders: metres), and `"off"`
lets it go. A fourth number caps its strength (N·m or N; left out: as
strong as needed, which also pushes a velocity motor through the joint's
limits: give a limited joint's motor a cap). `physics.jointValue(j)` reads a hinge's angle, a
slider's travel or a spring's length now.

```lua
-- 5 cm off the floor: a door dragging on the ground needs far more push
local door = physics.box{ pos = Vec(0.5, 1.05, 0), size = Vec(1, 2, 0.1) }
local hinge = physics.joint{ type = "hinge", a = door, pos = Vec(0, 1.05, 0), axis = Vec(0, 1, 0), min = 0, max = 100 }
physics.motor(hinge, "position", 90, 50)          -- swing it open, gently
local lamp = physics.sphere{ pos = Vec(3, 2, 0), radius = 0.2 }
physics.joint{ type = "rope", a = lamp, posB = Vec(3, 4, 0) } -- hangs from the ceiling
```

Joints are made where the script runs: an `sv_` script's joints hold on
the host, and players see where the bodies go.

### Play blocks (`play`)

The building blocks of play-to-make ([PLAY_TO_MAKE.md](PLAY_TO_MAKE.md)),
bound by `khy::bindPlayBlocks` (`khy/PlayScript.h`) wherever a game gives
them a world: today the sandbox, where the node graph (Look) runs on them.
Things are numbers (ids), blocks are palette ids (`"person"`, `"bat"`,
`"box"`), sounds are `bonk`, `wood`, `stone`, `metal`, `glass`, `rubber`,
`dirt`, `plastic`.

| Function | Does |
|---|---|
| `play.spawn(block, pos [, yaw])` → thing | brings a thing out; it belongs to the script and goes when the script unloads (200 per script) |
| `play.remove(thing)` | takes it away |
| `play.ragdoll(thing [, push])` / `play.standUp(thing)` / `play.isDown(thing)` | knocks a person over (push in m/s, at most 20), stands them up, asks |
| `play.swing(thing)` | swings the bat at it |
| `play.stagger(thing [, push])` | shoves a person, who tries to keep their feet (joint motors); a big shove (about 4 m/s and up) still knocks them over and they get up by themselves ([PROCEDURAL_ANIMATION.md](PROCEDURAL_ANIMATION.md)) |
| `play.lookAt(thing [, at])` / `play.lookAway(thing)` | a person keeps turning their head toward `at` (a thing, a `Vec` place, or you when left out), on top of whatever they play; `lookAway` stops |
| `play.sound(name [, pos])` | plays a sound, at a place if given |
| `play.say(text)` | shows text on screen for a few seconds |
| `play.addScore(points)` → score / `play.score()` / `play.setScore(points)` | points; `setScore(0)` starts again |
| `play.push(thing, push)` | pushes it (m/s, at most 20): a loose prop slides and tumbles, a person staggers; false for what can't move (walls, animals, props in Build mode) |
| `play.open(door)` / `play.close(door)` / `play.isOpen(door)` | swings a door (the Door block) open or shut on its hinge; false for anything that isn't a door. A door's own recipe does this when it is tapped |
| `play.moveTo(thing, pos)` | puts it there at once (its bottom middle); false for a person who is down, something in pieces, or an animal (the AI walks those) |
| `play.position(thing)` / `play.blockOf(thing)` / `play.blocks()` | where it is, what it is, every block id |
| `play.facing(thing)` → Vec | the way it faces, flat and one metre long (times a number makes a push that way: the Launcher's shot) |
| `play.all(block)` → { thing, ... } | every thing of that block in the world now |

Events (each gets one table):

```lua
hook.Add("Hit", "my.id", function(e) end)      -- e.target, e.by ("bat"), e.point, e.push, e.block
hook.Add("Clicked", "my.id", function(e) end)  -- e.thing, e.point, e.block (tapped with the hand)
hook.Add("Placed", "my.id", function(e) end)   -- e.thing, e.point, e.block (put down in the world)
hook.Add("FellOver", "my.id", function(e) end) -- e.thing, e.block
hook.Add("StoodUp", "my.id", function(e) end)  -- e.thing, e.block
hook.Add("Touched", "my.id", function(e) end)  -- e.thing, e.other (what bumped into it or landed on it),
                                               -- e.with (its block, "you" for the player walking about), e.point, e.block
```

"Touched" fires once when two things start to touch (their boxes come
within 3 cm; they part again past 15 cm), for each of the two, in Play
mode. One of them must be able to move: a rolling prop, a person, an
animal, or you.

In a block's recipe, "When the game starts" and "Every few seconds" run
once for each thing of that block (as `me`): the Maker puts out a ball on
top of every Maker every three seconds.

### A thing's own Lua

A placed thing can run its own Lua file instead of a graph: the sandbox's
Build mode has a "Lua file" field for the selected thing, and Look on a
thing has "Write Lua", which writes its graph as Lua (what Show Lua shows)
into the level's `scripts/` folder and switches it over. The file runs
with `me` = that thing; saving it reloads it within a second. In a scene
file it is `"script": "bell_12.lua"` on the object (a file name in the
game's `scripts/` folder; paths are refused).

```lua
hook.Add("Clicked", "ring", function(e)
  if e.thing ~= me then return end
  play.sound("metal", play.position(me))
end)
```

### Game rules (`rules`)

The game's rules ([ANTI_CHEAT.md](ANTI_CHEAT.md) "Game rules",
`khy/RulesScript.h`), in every game's scripts, on the dedicated server,
and as node-graph blocks (Rule, Keep between, Set fact, Fact, Rules
kept?, Broken rule, Drop rule). A `game_rules.json` (or `.yml`) next to
the scripts or in the game's folder is loaded first; it is what
`rules.json()` writes.

| Function | Does |
|---|---|
| `rules.add(name, when, need)` | a rule: `rules.add("flying needs fuel", "flying == 1", "in_plane == 1, fuel > 0")`; `when` and `need` are text with commas or lists of texts, `when` may be empty (always). The same name replaces the old rule; a bad condition is an error and changes nothing |
| `rules.limit(name, fact, min, max)` | a fact must stay between min and max |
| `rules.set(fact, value)` / `rules.fact(fact)` | the facts as they are now (true/false and "yes"/"no" are 1/0; unset facts are 0) |
| `rules.ok()` → bool / `rules.broken()` → text | every rule holds for those facts / the first broken one and why ("" if none) |
| `rules.check(facts)` → ok, { {rule=, detail=}, ... } | checks a table of facts (a client's claim in a `net.handle` handler: return false to refuse it) |
| `rules.remove(name)` / `rules.clear()` / `rules.json()` / `rules.load(text)` | drop one, drop all, the rules as JSON, replace them from JSON or YAML |

Rules a script adds go when it unloads or reloads, like what it spawns,
so a graph edited while playing doesn't pile up old rules.

### Game settings (`tune`)

Settings of your game that someone changes in the editor without code:
which weapons the hero has, whether jumping on an enemy beats it, how
high the jump goes (`khy/TuneScript.h`). Click the game's own row at the
top of the scene tree: the Inspector shows each one as a tick box, a
slider, or a text box or pick list. A change is saved in the game's `tuning.json` (or `.yml`) next to
`game.json`, and the game uses it the same frame. The 2D side-scroller
kit (`kits/2d_side`) uses them for its sword, bow, spear, jump and speed.

| Function | Does |
|---|---|
| `tune.flag(key, default, label, hint)` → bool | an on/off setting: `tune.flag("weapons.sword", true, "Sword", "The hero can swing a sword")` |
| `tune.number(key, default, min, max, label, hint)` → number | a number between min and max, a slider: `tune.number("jump", 11, 4, 20, "Jump strength")` |
| `tune.text(key, default, label, hint, choices)` → string | words (a model's file, a holster slot, a clip): a box to type in, or a pick list with `choices`: `tune.text("hammer.holster", "hip_right", "Holster", nil, { "hip_right", "hip_left", "back" })` |
| `tune.get(key)` → value or nil | a setting's value by key, without declaring it |
| `tune.table(key, t, label)` → t | every number and true/false in table `t` (and the tables and arrays in it) a setting `"<key>.<path>"`: a slider from 0 to 4 times the value, or a tick box, in one folding group per sub-table. The saved values are written into `t` now, and each change in the editor at once. Call it once, where the table is made: `tune.table("balance", B, "Balance")` |
| `tune.data(key, name, pointer, label)` → count, or nil, why | every number, true/false and text in `data/<name>.json` from `pointer` down a setting `"<key>.<path>"` whose value lives **in that file**: a change is written there (so `data.load`'s table and Game data show it, and tuning.json never puts an old value back). A value tuning.json still holds for such a key is moved into the file once. Use it for content in data files: `tune.data("carry", "balance", "/carry", "Carry")` |

Call `tune.flag` and `tune.number` where you use the value (every frame
is fine): the call declares the setting, so the editor lists it, and
returns what it is now, so a change shows at once without a reload.
The editor lists each setting twice: on the game's own page (nothing
picked), and on the page of the script that declared it (pick the script
in the scene tree: its **Settings**), so a script's switches sit with it (G140).

```lua
hook.Add("Tick", "hero", function(dt)
  local jump = tune.number("jump", 11, 4, 20, "Jump strength", "How high the hero jumps")
  if tune.flag("stomp", true, "Jump on enemies", "Landing on an enemy beats it") then
    -- beat the enemy under the hero's feet
  end
end)
```

Bindings registered with a `khy::ApiFunction` (label, doc, typed
parameters; `khy/LuaApi.h`) and events described with `describeEvent`
become node graph blocks automatically.

A table exists only when its module is in the game (no RigidBodyModule,
no `physics`); `store` is always there. Script bodies are drawn by ScriptModule as one batched
mesh with shadows.

### Game data (`data`)

A game's content (its tools, vehicles, prices, shops, signs) lives in files, not in its code: `data/<name>.json` (or
`.yml`) in the game's folder. A script reads one as a table and keeps only the behaviour (khy/GameData.h,
docs/api/lua/data.yaml):

```lua
local B = assert(data.load("balance"))      -- data/balance.json; the same table on every call (nil, why if unreadable)
for _, tool in ipairs(B.tools) do shop.add(tool.id, tool.price) end
hook.Add("DataChanged", "shop", function(name) if name == "balance" then shop.rebuild() end end)
```

- When the file changes (the editor, a text editor, a merge), its table takes the new contents in place: a script
  that kept `B.tools` or one tool reads the new values. Then `DataChanged(name)` runs, for what was built from it.
- `{"x": 1, "y": 2, "z": 3}` (those three numbers only) is a `Vec`; `[...]` is a list; `"// ..."` keys are notes for
  people (not in the table; `data.save` keeps them in the file).
- A new round (`khy.restart`, every script loading again) reads the files afresh.
- `"like"`: in a list of tables (or a table of tables), `{ "id": "hammer", "like": "claw", "price": 0 }` takes every
  field it does not set from its sibling `claw` (by `id`, else `name`, else its key). Tables inside merge field by
  field; lists and Vecs are taken whole; a like of a like works. `data.load` and the editor show it filled (a row it
  takes says "Now from 'claw'"; changing it makes it the entry's own); `data.save` writes back only what differs.
  KHY_OPTION_DATA_LIKE=off: a plain field.
- The editor shows every value of a data file as a row (Inspector with nothing picked > Game data): a change is saved
  in the file at once, Ctrl+Z puts it back, and History keeps the file as it was. An optional
  `data/<name>.schema.json` gives rows their words, ranges and pickers, by JSON pointer with `*` for any list item:
  `{ "/tools/*/price": { "label": "Price", "min": 0, "max": 500 }, "/tools/*/model": { "kind": "model" } }`
  (also `tip`, `unit`, `choices`, `default`, and `kind` `colour`, `angle` or `texture`). A `"// price"` note beside
  `"price"` is that row's tip. KHY_OPTION_EDITOR_DATA=off hides the section.
- `data.save(name)` writes the loaded table back; `data.list()` names every file; `data.exists(name)` asks first.
- `tune.*` stays for single numbers a script declares; `data.*` is for lists, text, Vecs and tables in tables.

## Building worlds from pieces

`wfc.solve{...}` fills a grid with pieces that fit their neighbours (Wave
Function Collapse, docs/WFC.md): corridors and rooms, roads and buildings,
clutter in a room. `wfc.start{...}` does it on a worker thread and calls
back on a later frame, so a big one never holds up a frame. The same seed
always gives the same grid.

```lua
local r = wfc.solve{ size = {20, 12}, seed = 7, border = "rock", tiles = {
  { name = "rock", glyph = "#", weight = 6, sides = "w" },
  { name = "hall", glyph = "-", weight = 2, symmetry = "I", sides = {"f", "w", "f", "w"} },
  { name = "bend", glyph = "+", symmetry = "L", sides = {"f", "f", "w", "w"} },
} }
for _, row in ipairs(r.map) do print(row) end
```

## Caves, ledges and ground you dig

`voxel.create{...}` makes a voxel world (docs/VOXELS.md): ground made of
points 0.5 m apart, so it can have caves, overhangs and cut-stone walls the
heightfield terrain can't. It fills on worker threads and appears a few
chunks a frame; after that it changes only where it is `deformable`.

```lua
local w = voxel.create{ pos = Vec(-16, 0, -16), size = Vec(32, 16, 32), caves = 0.6, deformable = true }
local p, normal, material = voxel.ray(w, camera.position(), camera.forward(), 8)
if p then voxel.dig(w, p, 1.2) end            -- or build / paint / smooth
voxel.mesher(w, "sharp")                      -- smooth, sharp, nets or blocks
```

## Turning bodies

Every `physics.*` body can start turned, and `physics.setRotation` turns
one later (at once, like a teleport). Give the turn one of three ways; the
first one present wins:

- `quat = {x = 0, y = 0.383, z = 0, w = 0.924}`: a quaternion (any length
  above 0; it is made length 1).
- `rot = Vec(pitch, yaw, roll)` in degrees: yaw about up first, then pitch
  about the turned sideways axis, then roll about the turned forward axis.
  `rot = Vec(0, 45, 0)` is the same as `yaw = 45`.
- `yaw = 45`: degrees about up only (a turned wall).

`physics.rotation(id)` gives the turn back both ways, in the same order:

```lua
local log = physics.capsule{ pos = Vec(0, 1, 0), radius = 0.2, height = 2, rot = Vec(0, 0, 90) } -- lying along x
local ramp = physics.wedge{ pos = Vec(4, 0.5, 0), size = Vec(2, 1, 4), static = true, yaw = 180 } -- rises toward -z
local gem = physics.hull{ pos = Vec(-3, 1, 0), points = { Vec(0, 0, 0), Vec(1, 0, 0), Vec(0, 0, 1), Vec(0, 1, 0) } }
local rot, quat = physics.rotation(log)
if math.abs(rot.z) < 45 then print("the log stood up") end
physics.setRotation(gem, { x = 0, y = 0, z = 0, w = 1 })
```

A hull needs 4 to 64 points within 100 m of `pos`, not all on one plane;
points inside the shape are left out. Every shape is sent to the other
players the same way a box is.

## Bodies that take hits

`ragdoll.add(body)` gives a person-shaped model a powered ragdoll
(docs/COMBAT.md "Hit reactions"): a light hit moves the struck part, a
harder one makes the legs step, one past what the balance takes drops the
body loose with muscle tone, and it gets up by itself. `camera.toScreen`
puts a health bar over it.

```lua
ragdoll.add(foe, {mass = 80})
local r = ragdoll.hit(foe, hitPoint, push, {brace = blocking and 1 or 0, from = myPos})
-- A shield on one side (guard = the way it faces: a blow from behind it meets no guard) and a wall behind the foe
-- (wall = metres along the push, from physics.raycast: it stops short, takes the rest as stagger and r.damage, and falls when hard):
local r2 = ragdoll.hit(foe, hitPoint, push, {brace = 1, from = myPos, guard = shieldSideDir, wall = metresToWall})
local s = ragdoll.info(foe)                   -- s.state, s.physical, s.feet, s.facing
local x, y = camera.toScreen(Vec(s.feet.x, 2.1, s.feet.z))  -- 0..1, nil behind the camera
```

## Finding the way

`nav.build()` makes a navmesh (docs/AI.md "Navigation") from the level's
collision: every static body, whether a script made it
(`physics.box{static = true}`), a scene brought it, or it is terrain. Call
it again after the level changes shape.

```lua
local ok, info = nav.build{ radius = 0.4, height = 1.8 }   -- the walker's size
print(info.polygons, info.ms)                              -- or nil and why

local path = nav.path(goblin.pos, player.pos)   -- corners, start and end included
local i = 2
hook.Add("Think", "goblin", function(dt)
    local corner = path[i]
    if not corner then return end
    local to = corner - goblin.pos
    if to:length() < 0.3 then i = i + 1 return end
    goblin.pos = nav.move(goblin.pos, goblin.pos + to:normalized() * 3 * dt)  -- slides along walls
end)

local cart = nav.obstacle{ pos = Vec(4, 0.6, 2), size = Vec(2, 1.2, 1), yaw = 30 }  -- a box, by its middle
local post = nav.obstacle{ pos = Vec(0, 0, 5), radius = 0.3, height = 2 }          -- a post, standing there
nav.remove(cart)                                                -- paths go through again
```

- A path that can't reach its end stops at the closest point it can reach
  and says so (`partial` is true). Off the mesh is nil and the reason.
- Obstacles change the mesh from the next frame on (only the tiles they
  touch are rebuilt). `nav.build{ dynamic = false }` makes a fixed mesh
  without them, a little faster to query.
- A script's obstacles go when it unloads, and the navmesh goes with the
  script that built it. C++ gets it with `ScriptModule::navMesh()` (for an
  `ai::AiWorld`).

Ground that costs more, and jumps the mesh doesn't join (ENG-F70):

```lua
nav.build{
  areas = { { pos = Vec(0, 0, 0), size = Vec(4, 2, 12), area = "mud" } },   -- boxes of the level, by name
  links = {
    { from = Vec(-6, 0, 6), to = Vec(6, 1, 6) },                             -- a jump (both ways)
    { from = Vec(0, 0, 4.5), to = Vec(0, 3, 6.6), kind = "ladder" },        -- up to the loft and down
    { from = Vec(-1.5, 2.5, 0), to = Vec(2, 0, 0), kind = "drop", both = false },  -- off the ledge only
  },
}
nav.cost("mud", 5)          -- a metre of mud counts as 5 of plain ground: paths go round unless that's far
local path, partial, links = nav.path(a, b)   -- links: indices of corners where a link starts (it ends at the next)
```

- Up to 62 area names; `nav.cost` holds across rebuilds and applies to
  crowds too. A link's ends must be within its `radius` (0.6 m) of the
  mesh; `both = false` makes it one way (a drop). `kind` is how a creature
  crosses it: `"jump"` (the default) arcs over, `"ladder"` climbs straight
  up at the `from` end and steps off (or on, going down), `"drop"` falls.
  Crowds (`crowd.*`) and `ai.*` creatures both cross links by themselves;
  a creature fires `Crosses {who, kind, from, to}` as it sets off and
  `Lands {who, kind, at}` at the far end (play a sound, a dust puff).

## Crowds

`crowd.*` walks hundreds of people on the navmesh at once (ENG-F73,
DetourCrowd): each steers around the others and the walls. Cheaper than
`ai.add` per head: no minds, just going somewhere. Give an agent a model
and it moves, turns and plays its walk and idle clips by itself.

```lua
nav.build()
local fan = models.spawn(fanModel, { pos = Vec(0, 0, 0) })
local id = crowd.add(Vec(0, 0, 0), { speed = 1.4, radius = 0.35, model = fan, walk = "Walk", idle = "Idle" })
crowd.go(id, Vec(20, 0, 5))        -- false when the point is off the navmesh
crowd.goAll(Vec(20, 0, 5))         -- every agent this script added; they spread around it
crowd.steer(id, Vec(1, 0, 0))      -- walk with a velocity instead (followers, flocks)
crowd.stop(id)
crowd.arrived(id)                  -- within 0.5 m (or the radius given) of where it was sent
local p, v = crowd.position(id), crowd.velocity(id)
crowd.remove(id); crowd.count(); crowd.list()
```

Up to 1024 agents; 300 cost about half a millisecond a frame. A new
`nav.build` starts a new, empty crowd (the old agents go with the old mesh).

Their models share poses (ENG-F73, AI.md "Crowds"): each clip is posed and
skinned 8 times, not once per agent, and agents on the same copy are drawn
together in one instanced draw. 300 walkers are about 40 draws.
`crowd.add(pos, {..., share = false})` gives an agent its own pose (it
then needs its own skinning each frame). `models.share(inst [, on])` does
the same for any model playing a looping clip. `models.stats()` returns
`{draws, instanced, shared, copies}` for the last frame.

## Creatures

`ai.add` gives a model a mind: it walks the navmesh (when `nav.build` made
one), turns where it goes and plays its walk, run and idle clips by itself.
What it is and what it wants come from its species (docs/AI.md).

```lua
nav.build()
local wolfModel = models.load("Wolf")
local wolf = models.spawn(wolfModel, { pos = Vec(0, 0, -10) })
ai.add(wolf, "dog")                                         -- a species: dog, sheep, cow, ...
ai.anims(wolf, { idle = "Idle", walk = "Walk", run = "Gallop", attack = "Bite" })
ai.goTo(wolf, Vec(4, 0, 6))                                 -- or follow, attack, flee, fetch

ai.actor(1000001, player.pos, "farmer")                     -- someone without a model: the player
hook.Add("Think", "me", function() ai.actor(1000001, player.pos) end)   -- keep it where they are

hook.Add("Arrived", "wolf", function(e) print(e.who, "is at", e.at) end)  -- once per order
hook.Add("Attacks", "wolf", function(e) hurt(e.target, 10) end)          -- the game deals the damage
local pos, yaw = models.position(wolf)
```

- A clip name per thing it does (`idle`, `walk`, `run`, `attack`, `alert`,
  `eat`, `sleep`, `jump`, `climb`, `fall`, ...). A missing clip is fine:
  running and climbing fall back to the walk clip, falling to the jump
  clip, anything else to idle. Attacks and jumps play once, the rest loop.
- Height comes from the ground under it (the level's collision), and it
  only sees what isn't behind a wall.
- `ai.actor` ids start at 1,000,000 so they never meet a model's number.
  Removing a model (`models.remove`) or unloading the script takes its
  mind away too.

## The developer console

Developer builds (not exported games, not release builds) have a console: **Shift+`** (the **~** key) opens it over
the game, Escape closes it. While it is open the game hears no keys. Tab finishes a command's name (twice lists the
matches), Up and Down walk back through what you typed. `help` lists every command with its line of help.

Built in: `help`, `clear`, `fps`, `timescale 0.5`, `god` (switches the `god` flag), `flag <name> [on|off]`,
`lua <line>` (runs the line in the game's script, as typed; `lua @other.lua <line>` for another script),
`scene <name>` (loads scenes/<name>), `reset_progress` (forgets `store.*` and the save slots, then runs the
`ResetProgress` hook so scripts clear what they keep themselves).

`hitches` (or `KHY_HITCH_MS=20`) logs every frame over 16.7 ms (or the limit given) with what took the time, slowest
first. `trailer a`, fly the drone (F4) somewhere, `trailer b`, `trailer go 6`: a six-second eased camera move from a to
b with the UI hidden, for clean footage (Z, X and R do the same while the drone flies; `trailer off` gives the camera
back). The assistant and tests type lines too: the live link's `console` request (`./khy live console "god"`, or the
khy MCP `live` tool) answers with what the line printed.

A game adds its own commands. What the function returns is shown; the words after the name come in a table. A
reloaded script takes its commands with it.

```lua
if console then -- nil in an exported game
  console.command("lives", "Sets the lives: lives 99", function(args)
    lives = tonumber(args[1]) or 99
    return "lives " .. lives
  end)
  console.command("max_level", "Every level and tool unlocked", function() unlockAll() end)
end
-- Flags are switches for cheats: "flag infinite_health" (or god) turns one on.
local function hurt(amount) -- the game's own damage
  if console and console.flag("god") then return end
  health = health - amount
end
hook.Add("ConsoleFlag", "mygame", function(name, on) print(name, on) end) -- told when one changes
hook.Add("ResetProgress", "mygame", function() best = 0 end)
```

`console.print(...)` writes a line, `console.run("score 9")` types one, `console.flag(name[, on])` reads (or sets) a
flag, `console.isOpen()`. From C++: `khy::DevConsole::get().add(name, help, fn)` (khy/DevConsole.h).
Break the Targets (games/first_lua_game) has `round`, `score`, `time` and the `infinite_time` flag as an example.

### Scenarios: one command to set up a test and measure it

A scenario is a named test situation the game sets up (a full wheelbarrow, a hundred pieces falling, a raid), then
the engine measures it like the benchmark (docs/BENCHMARKS.md): `scenario run <name> [seconds] [capped] [words...]`
calls the scenario's function with the words, waits a 1 s warm-up, records for the seconds (10 by default), then
writes `benchmark/scenario_<name>_<date>-<time>.json` in the game's user data folder (or in `$KHY_BENCH_DIR` when set,
as a phone proof run does to reach the external files folder adb can pull) and shows one line: frames,
frame ms (avg, p99, max), physics ms (every module's fixed step), GPU ms and the three costliest modules. The game keeps
running. It measures uncapped (vsync and the frame cap off, given back after) unless `capped` is given. `scenario`
lists them.

```lua
if console then
  console.scenario("load", "N pieces in the barrow: scenario run load 20 <N>", function(args)
    fillBarrow(tonumber(args[1]) or 30)
    return "barrow loaded"
  end)
end
```

From a shell, one line runs it and quits when it is measured: `KHY_SCENARIO=load:20 KHY_SCENARIO_ARGS=40 ./game`
(the scenario starts once the game has played 2 s; 30 s without it quits with an error in the log). On an Android
phone (a proof APK, `build_apk.py --cooked --version-name proof-<commit>`; never a store build) the same switches go in
the start intent **together with `KHY_DEV_CONSOLE=1`**, since an exported app runs the console, and with it
`KHY_SCENARIO`, only when asked (docs/EXPORT.md):
`adb shell am start -n <package>/com.kreativekompas.khy.GameActivity --esa env KHY_DEV_CONSOLE=1,KHY_SCENARIO=load:20,KHY_SCENARIO_ARGS=40`,
and the report lands in the app's user data folder. Without it the log says "developer console off in this proof build:
KHY_DEV_CONSOLE=1 turns it on (KHY_SCENARIO needs it)" and nothing runs. From C++: `khy::DevConsole::get().addScenario(name, help, fn)`.

## Saving

What should still be there next time (a best score, what a player
unlocked, what someone built) goes in `store`:

```lua
local best = store.load("best", 0)        -- 0 the first time (nothing saved yet)
if score > best then store.save("best", score) end

store.save("player.kees", { level = 3, items = { "sword", "map" } })
local kees = store.load("player.kees")     -- the same table back
store.add("coins", 5)                      -- counts up from 0; returns the new count
store.remove("player.kees")                -- or store.save("player.kees", nil)
for _, key in ipairs(store.keys("player.")) do print(key) end   -- names starting "player.", in order
```

- A name is 1-256 characters; a value is a number, text, true/false, or
  a table of those (up to 1 MB saved). Functions can't be saved.
- `save` and `remove` return true, or false and the reason (a full
  disk). `load` never breaks a script: when there's nothing (or nothing
  readable), you get the default.
- Where it goes: `save/scripts.db` next to the game (a SQLite file,
  docs/STORAGE.md), in the game's own collection, so another game's
  scripts can't read or change it. Scripts on a host (`sv_` scripts)
  save the shared world there; scripts on a player's machine save that
  player's own things there.
- break-the-targets (games/first_lua_game) keeps its best score this way.
- A whole game's state, with a slot menu, versions and migrations: `saves.*`
  ([SAVING.md](SAVING.md)).

## Safety and limits

- **Sandbox:** base (without `dofile`, `loadfile`, `load`, `require`),
  `string` (without `dump`), `table`, `math`, `utf8`, `coroutine`. No
  `io`, `os`, `debug`, `package`: a script from the marketplace can't
  read files, run programs or load native code. Only text chunks load
  (bytecode can be crafted to crash the VM).
- **Engine tables are read-only** for scripts: `physics.box = nil` or
  `hook.Add = ...` is an error, not a change for everyone. The shared
  metatables (strings, `Vec`) are locked too.
- **Endless loops** are stopped after 20 M instructions per call (each
  hook, timer, or script load gets its own budget), for good: every call
  into Lua runs on its own coroutine, and the budget check yields it away,
  straight past any `pcall` the script wrapped around its loop. The
  script is then unloaded (its hooks, timers and everything it made
  removed) and marked STOP in the panel until you fix it and save.
- **CPU time** per script (ms per frame) is in the Scripts panel.
- **Memory** is capped at 64 MB per VM; going over is an ordinary Lua
  "not enough memory" error.
- **Spawn budget:** 2,000 bodies per script, 32 `Contact` events per
  frame.
- **Paths** a script names (`models.load`, `ui.load`, `scene.load`) must
  be relative and stay inside the game's folders: no absolute paths, no
  `..`.
- **Net messages** are checked on arrival: a damaged or oversized message
  is dropped with a warning, never decoded into something half-built.

## The garbage collector

Lua frees memory with a collector. The default is the incremental one. The
generational one is made for what scripts do most: make many small
short-lived tables (a vector or a table every frame). `ScriptVM::Limits::generationalGc`
turns it on in C++, and the developer switch `KHY_LUA_GC=generational` (or
`incremental`, which wins over the setting) turns it on for any game without
a build, to compare. `ScriptVM::collector()` says which one runs. Results are
the same either way (a test runs one script in both). In the cloud, a script
making 200,000 short-lived tables took 28.7 ms incremental and 25.7 ms
generational (10% less); it stays off by default until soucouyant's frame
times for the showcase and first_lua_game say it is better there
(docs/OPTIMIZATION.md entry 70). The idea is from Lua 5.4's generational mode
(Ierusalimschy, "Lua 5.4 Reference Manual" section 2.5.2; Lua is MIT).

## Lua 5.5: what changed for script writers

The engine moved from Lua 5.4 to 5.5 (5.5.1). Scripts written for 5.4 run as
they are, with one exception that Lua itself now refuses:

- **The loop variable is read-only.** `for i = 1, 10 do i = i + 1 end` no
  longer loads ("attempt to assign to const variable 'i'"); the checker
  reports it as K001 on the line. Copy it first: `local n = i`.

New things a script may use:

- **`global` declarations.** `global score = 0`, `global function reset()`,
  `global <const> print, pairs`. Once a script declares a global, Lua
  refuses every name it did not declare, so a typo is caught when the
  script loads, not when the line runs. `global *` switches that back off.
  A script's globals are still its own (see "Using it"); `shared` is the
  way to another script.
- **`global` as a name.** The engine builds Lua the way lua.org ships it
  (`LUA_COMPAT_GLOBAL` on): `global` is a keyword only where it starts a
  declaration, so an old script with a variable called `global` still
  runs. Do not name new things `global`: a later Lua reserves the word.
- **An attribute for a whole list**: `local <const> a, b = 1, 2`.
- **A named vararg**: `function f(...args)` gives the extra arguments as
  the table `args` (`args.n` is the count).

Smaller changes: `collectgarbage("incremental"/"generational")` no longer
take tuning numbers (use `collectgarbage("param", name, value)`), a chain of
`__call` metamethods stops at 15, and an error raised with `nil` arrives as
a string. No engine script or example used any of these.

## Why it's built this way

- **Lua 5.5** (MIT): small, fast, embeddable, and what Roblox (Luau) and
  Garry's Mod creators already know.
- **Compiled as C++**, so a Lua error raised inside a C++ binding unwinds
  C++ objects properly instead of `longjmp`-ing over them.
- **hook/timer live in Lua** (a bootstrap chunk in `ScriptVM.cpp`), like
  GMod's own `hook.lua`: easy to read and change. Its privileged helpers
  (error reporting, budget reset) are locals, out of scripts' reach.
- **One VM per game**, one environment per script (its `_ENV`, whose
  missing names fall through to read-only views of the engine tables).
  Isolation is what marketplace content needs, and costs a beginner
  nothing: locals and functions work as before, and `shared` is there
  for data meant to be shared. `ScriptVM::Limits::isolateScripts = false`
  gives GMod's one shared global table back. Each hook/timer remembers
  its script, which is what makes reload and error attribution work.
- **Every call on a fresh coroutine** (`ScriptVM::resume`): the only way to
  stop a script that catches its own errors. Cheap (a coroutine is a few
  hundred bytes), and it also gives each call a clean stack.

## Next

1. Replicating a script body moved by `setVelocity`/`impulse` on a client
   (today the host's copy wins, as with the level's crates), and models
   (`models.spawn`) and UI a server script opens.
2. Character bindings (the player's position, teleport, animation).
3. `breakable.position`: FEMFX objects don't expose their centre yet.
4. Hot-reloading `.rml` files a script loaded when they change on disk, like `.lua` files (saving one in the
   editor's Code view already re-runs the scripts that show it, task 222).
