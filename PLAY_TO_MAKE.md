# PLAY_TO_MAKE.md — make the game while playing it

A principle, not a rule: **a five-year-old can make a game.** When you
start the engine you are already inside a game, playing, and making it is
part of the play. Drag a person out, pick up a bat, bonk them, watch them
ragdoll: that is fun on its own, and it is also the first step of building
something.

The same world has three doors, one per kind of person, and every door
opens onto the same building blocks:

| Level | Who | How you make things | Status |
|---|---|---|---|
| **Simple** | A five-year-old, anyone trying it for the first time | Drag big pictures into the world, click to use them | First prototype in the sandbox (below) |
| **Intermediate** | Creative people who don't write code | A node graph (blueprints): wire "when this happens" to "do that" | First version in the sandbox: the Look tool (below) |
| **Advanced** | Programmers | Plain Lua scripts ([SCRIPTING.md](SCRIPTING.md)) | Lua v2 works today; the play blocks are bound as `play.*` |

## One set of building blocks

The three levels must not be three engines. Everything is built from one
set of blocks, and each level is just a different way of holding them:

- **Things** you put in the world: a person, a box, a ball, a light.
- **Tools** you hold: a bat, a ball launcher, a paint brush.
- **Events** that happen: clicked, hit, touched, fell over, timer.
- **Actions** that make something happen: ragdoll, push, spawn, remove,
  play a sound, add a point.

Each block is written once in C++ (pure logic where possible, unit-tested,
like `khy/PlayBlocks.h`) and exposed to Lua. Lua is the contract:

- **Advanced** calls the blocks directly: `play.spawn("person", pos)`,
  `hook.Add("Hit", ...)`, `play.ragdoll(id, push)`.
- **Intermediate** nodes are those same functions and events drawn as
  boxes. A graph runs by calling the same bindings (and can be shown as
  the Lua it is equivalent to).
- **Simple** palette entries are pre-made recipes: "Bat" is the graph
  *on click → swing; on hit a person → ragdoll them + bonk sound*. The
  child never sees the graph, but it is there.

So every level leads to the next: a Simple block has a "look inside"
that opens its graph, and a graph has "show the Lua". Nobody hits a wall
where the easy mode stops and a different tool starts.

## Simple mode (the sandbox, today)

`sandbox` now opens in Play mode: no panels, just a row of big pictures
along the bottom and one line of hint text.

- **Person, Box, Barrel, Ball, Cone:** press a picture and drag it into the
  world; let go where it should stand. (Or tap it, then click the spot.)
  People turn to face you; every person dragged out looks different.
- **Door:** stands where it's put (it never tumbles or breaks). In Play,
  tap it with the hand and it swings open on its hinge; tap again and it
  shuts. Its recipe is *When tapped → If Is open → Shut, else Open*.
- **Launcher, Bounce, Goal, Maker:** blocks that make a game out of the
  toy box, and that are only files (below, "Blocks from files"). Tap the
  Launcher and it shoots a ball the way it faces (turn it to aim; the ball
  goes again after 8 seconds). Whatever lands on Bounce (a ball, a person,
  you) is thrown up. A ball that hits the Goal scores a point and the score
  shows at the top. A Maker puts a new ball on top of itself every three
  seconds, each gone again after ten. All four stand where they are put.
- **Play:** plays the level as a game. You walk about in it as a person
  (when there is Jolt), its graphs start again from *When the game starts*
  with the score at 0, and the palette shows only **Stop**. Stop (or Esc)
  puts everything back exactly as it was made: people up, nothing burning,
  things where they were put, what the game brought out gone.
- **Sheep, Cow, Pig, Horse:** animals, dragged out the same way. In Play
  they live their own lives on the AI core ([AI.md](AI.md)): sheep graze
  and stay together, cows wander, and a bat swing nearby is a noise they
  hear and may run from. In Build they stay where they're put. Their
  recipe is one real graph, *When put down → Be a "sheep"* (`ai.add`),
  so Look shows it and it can be changed like any other.
- **Grab (the hand):** press on anything in the world and drag it
  somewhere else.
- **Bat:** click anything and the bat swings through that exact spot.
  People ragdoll from where they were hit, with a wooden bonk; animals
  tumble and get up again; small props roll and topple; breakable props
  shatter. Click the ground to swing at the air.
- **Gun, Fire, Melt:** click a thing to shoot it, set it alight (it chars,
  spreads fire to wood and cloth nearby and burns down into a heap) or
  melt it (it glows and slumps into a puddle). People who catch fire
  stop, drop and roll.
- **Fly around or Walk around:** the title screen and the pause menu
  (Esc, Start or Select) pick how you are in the world: the free camera,
  or a person in third person (the UAL1 mannequin) who picks up the bat
  and the other tools from the ground and uses them.
- **Throw** (FEMFX builds): click to throw a ball.
- **Get up** stands everyone up again; **Clear** empties the world
  (Ctrl+Z brings it back).
- **Build** opens the full editor (asset browser, gizmo, breakables,
  lights, save/load). F2 switches back and forth. `KHY_SANDBOX_MODE=build`
  starts in the editor.

Only blocks whose assets are on disk appear. The asset names each block
looks for are in `khy::defaultPlayBlocks()` and the block files:
POLYGON City Characters or Fantasy Characters for people, POLYGON
Prototype for the bat, the props, the launcher (a tube), Bounce (the
boost pad), the Goal (the target) and the Maker (the question-mark
crate), and Quaternius' Farm Animals (CC0) for the animals.

### Blocks from files

A new block is a file, not C++ (`khy::playBlocksFromText`,
`khy/PlayBlocks.h`). The sandbox reads every JSON or YAML file in
`play_blocks/` next to it (from `games/sandbox/blocks/`), then a game's
own `blocks/` folder, and `KHY_SANDBOX_BLOCKS=<folder>`; a block with the
same id as one already there replaces it. A block file says what the
picture is called, which models can stand for it, and its recipe, the
graph Look shows:

```json
{
  "id": "trampoline", "label": "Bounce", "kind": "prop", "fixed": true,
  "assets": ["SM_Prop_BoostPad_01"],
  "recipe": {
    "nodes": [
      { "id": 1, "type": "event:Touched", "pos": [0, 0] },
      { "id": 2, "type": "call:play.push", "pos": [320, 0], "values": { "push": "0, 9, 0" } }
    ],
    "links": [ { "from": [1, ">"], "to": [2, ">"] }, { "from": [1, "other"], "to": [2, "thing"] } ]
  }
}
```

`kind` is `character`, `prop` (the default), `tool` or `animal`;
`random` picks one of the assets each time, `scale` and `species` (an
animal's AI) as for the built-in ones. A file can hold one block or
`{"blocks": [...]}`. A file with a mistake is skipped with a warning in
the log, naming the file and what is wrong. The launcher, Bounce, Goal
and Maker are such files (`games/sandbox/blocks/`), tested in
`tests/test_play_block_files.cpp`.

How the bat works (`khy::BatSwing`, tested in `tests/test_play_blocks.cpp`):
a right-handed horizontal swing around a shoulder pivot, 0.26 s from the
left to the right. The pivot is placed so the bat's sweet spot passes
through the person you clicked. Each frame the bat's segment (hands to
tip) is swept through the angles it covered, so a fast swing on a slow
frame still hits. What it hits gets the swing's speed at that point
(capped at 9 m/s), a little away from you and up, and ragdolls through
`khy::IRagdollPhysics`, so any physics module that ragdolls works without
changes; the sandbox picks the best one (`khy::bestRagdollPhysics`: Jolt,
with joint limits and colliding limbs, over FEMFX).

Ragdolls work in the default build (Jolt, `RigidBodyModule`). The sandbox
gives Jolt a floor and a static box around every placed piece, so people
land on the ground, tumble over boxes and slump against barrels. A build
without Jolt has no ragdolls: the bat still swings and the hint says so.

### Fingers and controllers

A child is as likely to hold a phone or a gamepad as a mouse, so Simple
mode is built to work with all three.

| | Finger | Gamepad |
|---|---|---|
| Point | where you touch | left stick moves a big ring cursor |
| Drag a picture out, move a thing | touch, slide, let go | hold A, move the stick, let go |
| Tap / swing the bat | tap | A |
| Next / previous picture | | RB / LB (or D-pad right / left) |
| Put it back, drop the tool | | B |
| Turn the view | two fingers drag (and twist) | right stick |
| Zoom | pinch | triggers (right in, left out) |
| Get up | the Up! picture | Y |
| Grown-up tools | the Tools picture | Start |

- One finger is the mouse (SDL's touch-to-mouse), so everything above
  that works with a mouse works with a finger. Two fingers belong to the
  camera (`khy::TouchGestures` in `OrbitCameraModule`); a second finger
  landing drops whatever the first was dragging back where it came from.
- The gamepad drives the same pointer: the stick moves the real mouse
  position and A sends real mouse presses, so the palette, dragging and
  the bat can't tell it apart. The ring is drawn because phones and TVs
  show no mouse pointer. Cursor speed has a dead zone and a curve
  (`khy::padPointerStep`); LB/RB jump along the palette
  (`khy::stepPaletteCell`).
- The bat aims itself: a tap or press on the ground within 1.2 m of a
  standing person swings at them, because fingers and thumbsticks are
  less exact than a mouse.
- The view can't go below the ground or level with it in Play mode
  (`OrbitCameraModule::setPitchLimits`).
- Checked headless with replays of the real SDL events
  (`KHY_SANDBOX_REPLAY`, `tests/sandbox_replays/`): a virtual gamepad
  places a person, takes the bat and knocks them over; two fake fingers
  zoom and turn the view. Pushed finger events skip SDL's touch-to-mouse
  step, so one-finger dragging is only checked through the mouse path it
  becomes; real hardware has to confirm the feel (docs/HARDWARE_TESTS.md HW-016).

### On an iPhone

There is no iOS build yet ([#56](https://github.com/Khyretos/khymera-engine/issues/56)): the renderer needs MoltenVK
(Vulkan on Metal), the build needs a Mac or GitHub's macOS runners, and
installing needs Xcode with an Apple ID or TestFlight. Jolt runs there,
so the bat and ragdolls would too; FEMFX (breakables, the thrown ball) is
x86-only until its SIMDe port.

## Intermediate mode: the node graph (Look)

![The bat's recipe in the node graph editor](images/node-editor.png)

In the sandbox's Play mode, the **Look** picture ("Inside") opens the node
graph behind something:

- **Look, then a picture in the palette:** that block's recipe, for every
  one of them. The bat's is *When someone is hit (by the bat) → Knock over
  (who, push) → Play sound "wood" (where)*, and it is what actually runs
  when you swing: change it and the bat changes, while the game keeps
  running.
- **Look, then a thing in the world:** a graph for just that one person or
  box (`me` in the graph). **Look, then the ground:** the level's graph
  (*When the game starts*, *Every few seconds*).
- **Show Lua** shows the Lua the graph stands for, next to it.

The editor is RmlUi (so it is also there in shipping builds and on touch
screens), drawn in the style of [Drawflow](https://github.com/jerosoler/drawflow)
(MIT): white blocks with a coloured head, green for *when*, blue for *do*,
orange for *if / repeat*, grey for values; round ports coloured by what
flows through them; soft curved wires on a dotted canvas. Drawflow is
JavaScript, so its look and way of working are ported, not its code
(`games/sandbox/GraphEditor.*`).

- **Add a block:** tap it in the list on the left, or drag a wire from a
  port into empty space: a menu offers only the blocks that fit that port
  and wires the new one up.
- **Wire:** drag from a port to another. Ports that don't fit refuse the
  wire. Dragging from a wired input picks the wire up again.
- **Remove:** tap a block or a wire, then its round x (or Remove, Delete,
  or X on a gamepad).
- **Values:** - / + for numbers, tap to cycle sounds and blocks, tap to
  flip yes/no; typing is only for text and places.
- **Move around:** drag the empty canvas; zoom with the wheel, pinch, the
  - / + buttons or the triggers. **Fit** (or Y) shows everything.
- **Your own block:** tap **Group**, tap the blocks to put inside (they
  turn purple), then **Make a block**. They become one purple block where
  they were, wired the way they were, and it is in the list under *My
  blocks* to use again. **Open** on it shows inside: a *Start* (what was
  wired in comes out of it, and its name is typed there) and an *End* (what
  goes in comes out of the block). **Back** goes out again. Change it once
  and every use changes. A block has one way in and one way on, and a
  *When* can't go inside one (a block starts when it is used). A value
  wired in is worked out when the block starts.
- **A block from nothing:** **+ New block** (under *My blocks*) makes an
  empty one and opens it. **+ In** on its *Start* and **+ Out** on its *End*
  give it values in and out; each has a name field, a type button (Number,
  Yes/no, Words, Place, Thing, Block, Sound, Anything) and an x. Changing a
  type takes off the wires made for the old one.
- **Variables:** **+ New variable** at the top of the list. Each one has a
  name, a type, what it *Starts at*, and *Each thing* (every crate counts
  its own hits) or *Shared* (one score for the whole level). Its two blocks
  are in the list under it: the variable itself (a value) and *Set ...* (a
  step). Renaming it renames its blocks; removing it removes them.
- **Watching:** while the game runs, every wired input shows the last value
  that went along its wire (`= 4`, `= Time: 4`), next to the yellow light
  of what just ran.

![A level graph running: variables on the left, values on the wires](images/node-editor-variables.png)

| | Mouse | Finger | Gamepad |
|---|---|---|---|
| Press, drag | left button | one finger | A with the ring cursor |
| Move the view | drag the canvas | two fingers | right stick |
| Zoom | wheel | pinch | triggers |
| Remove what's selected | Delete | the x | X |
| Show everything | Fit | Fit | Y |
| Close | Done, Esc | Done | B |

How it works (`khy/NodeGraph.h`, `khy/PlayScript.h`):

- **The node library is the Lua API.** Every documented binding
  (`ScriptVM::registerFunction` with a `khy::ApiFunction`: label, doc,
  typed parameters) becomes a block, and every documented event
  (`describeEvent`) a *when* block. Adding a `play.*` binding adds a block.
- **A graph runs as Lua.** `compileGraph` turns it into the script it stands
  for (hooks, `timer.Simple`, `if`, `for`) and loads it into a ScriptVM, the
  same one hand-written scripts use. "Show Lua" is that text.
- **Live:** every change recompiles; a graph whose Lua changed is reloaded
  (things it brought out are taken away first). Blocks light up yellow as
  they run.
- **Errors land on blocks:** a missing input or a circle is shown on the
  block before it runs; a Lua error while it runs is mapped from its line
  back to the block that made that line.
- **Rules:** the Rule blocks (Rule, Keep between, Set fact, Fact, Rules
  kept?, Broken rule) make the game's rules, the same ones a server
  checks (`rules.*`, [SCRIPTING.md](SCRIPTING.md) "Game rules"): *When the
  game starts → Rule "flying needs fuel": when `flying == 1`, must
  `fuel > 0`*, then *Set fact → If Rules kept? → ... else Say Broken rule*.
- **Write Lua:** on one thing's own graph, turns it into a Lua file in the
  level's `scripts/` folder (the Lua that Show Lua shows) and the thing runs
  that file from then on, reloaded whenever it is saved. Build mode's "Lua
  file" field picks a file for a thing, or empties it to go back to its
  graph. That is the step from Intermediate to Advanced, on the very same
  thing.
- **Saved with the level:** graphs are part of `khy.scene` (per placed
  thing, the level's, and recipes that differ from the default; see
  `khy/SceneFile.h`).
- **Variables and watching in Lua:** a graph's variables are a table in its
  Lua (`getVar(me, "hits")` / `setVar(0, "score", ...)`, 0 for shared
  ones); watching compiles every wired value as `graph.saw(node, "pin",
  value)`, which hands the value on unchanged, on the same line, so errors
  still map to the right block (`khy::CompileOptions::watch`).
- `KHY_SANDBOX_LOOK=bat` (or `level`) starts with that graph open, after
  `KHY_SANDBOX_LAYOUT` has loaded (developer builds; screenshots).

## What makes Simple mode simple

Rules for anything added to the Simple palette:

1. **One gesture per block.** Drag it out, or click with it. No modes,
   no menus, no typing.
2. **Pictures, not words.** Labels are one short word under a picture.
3. **Nothing can go wrong for good.** Get up, Clear and Ctrl+Z undo
   everything; nothing asks "are you sure?".
4. **Immediate and physical.** Things react the moment you act, and they
   react like things (fall, tumble, bounce), because that is the fun.
5. **Every block is a recipe of real blocks**, so it can be opened in the
   node graph later.

## Is it attainable?

Yes. Most of the hard parts already exist:

- **Simple:** the sandbox already places assets, ragdolls, breaks things
  and saves levels; the Play palette and bat are a thin layer on top. What
  has a ball launcher, a trampoline, a goal with a score, a maker, a
  "Play" button that turns the scene into a game, and a palette that is
  data: new blocks are files with their recipes.
- **Advanced:** Lua v2 has hooks, timers, physics, models, UI, scenes and
  networking, and the play blocks are bound (`play.*`, the `Hit`,
  `Clicked`, `Placed`, `FellOver`, `StoodUp` and `Touched` events), and a
  placed thing can run its own Lua file (Write Lua, or Build's Lua file).
- **Intermediate** works in the sandbox (above), with sums, yes/no logic,
  words, remembering, "only the first time", "one after another", push,
  put at, set the score, a door that opens and shuts when tapped, the
  game's rules, and your own blocks. Left to check by hand: the feel on a
  real touch screen (docs/HARDWARE_TESTS.md HW-016).

## Next

- Simple: [#32](https://github.com/Khyretos/khymera-engine/issues/32)
- Intermediate (node graph): [#33](https://github.com/Khyretos/khymera-engine/issues/33)
- Advanced (play blocks in Lua): [#34](https://github.com/Khyretos/khymera-engine/issues/34)
