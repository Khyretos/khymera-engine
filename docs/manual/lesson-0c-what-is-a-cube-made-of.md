# Lesson 0c: what is a cube made of?

**[theory]** Every step is **[theory]**: nobody has followed these steps in the editor yet. This lesson was written on 2026-11-25 from what the engine's code and files say *today* (the places are named so you can check them, and each button or row
has its file and line in a hidden comment), and it says plainly where the editor can not yet show you what you need. Those places are gaps G40 to G45 in [the gaps list](../lessons/EDITOR-GAPS.md), for the editor and engine threads.
Where a step will change once a gap is fixed, a box says "Coming soon" and what to do for now.
It follows [Lesson 0b](lesson-0b-shapes-and-physics.md), where you made a plane, a cube and a sphere with the editor's **+ Add** and **Add component** (build b40 or newer).
The labels of the **+ Add** parts (sections 2, 4 and 5) are from the editor thread's description of commit `7b034a48d`, not from its source (the bundle `editor-add-on-3313` was not here when this was written): each is **[theory]** and its comment says what to check. Time: about 20 minutes. Only the first part needs a line of code.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Body** | The physics world's name for one thing it looks after: a cube, a ball, a floor. |
| **Shape** | The outline physics uses for a body: a box, a sphere, a capsule (a pill), a *convex hull* (a lump made from a list of corner points: a wedge is one), or a *mesh* (the exact triangles of a model). |
| **Motion** | How a body moves: **static** (never), **kinematic** (only when code moves it) or **dynamic** (physics moves it: it falls, rolls and gets pushed). |
| **Density, mass** | How heavy it is. *Density* is kilograms per cubic metre; the engine works the *mass* out from the shape's size. Water is 1000, wood about 500. |
| **Friction, bounce** | How much it grips (0 is ice, 1 is rubber) and how much it springs back (0 is a dead thud, 1 a superball). |
| **Material** | A number that says what it *sounds* like when it hits something (stone, wood...). |
| **Collision layer** | A group a body belongs to, so that some groups can pass through each other. See "Layers" below: the engine has them, but you can not set them yet. |

## 1. A cube in one line

In a game's `scripts/main.lua` (Lesson 1 says how to open it), this line makes a cube:

```lua
local crate = physics.box { pos = Vec(0, 3, 0), size = Vec(1, 1, 1), color = Vec(0.6, 0.4, 0.2) }
```

Read it in plain words: *make a box-shaped body whose middle starts 3 metres up, 1 metre wide, tall and deep, painted brown.* What **Make a box** did in Lesson 0b is in that line (the node writes this very line for you: open its graph's **Show Lua** to see it). <!-- source: engine/src/modules/EditorGraphUi.cpp:915 Show Lua; GameNodes.cpp:464 --> The fields `physics.box` accepts
(`docs/api/lua/physics.yaml`) are the cube's whole description:

| Field | Plain meaning | Default |
|---|---|---|
| `pos` | where its middle starts | `Vec(0, 2, 0)` |
| `size` | width, height, depth in metres | `Vec(0.5, 0.5, 0.5)` |
| `yaw` | a turn about the up direction, in degrees (a turned wall) | 0 |
| `velocity` | its starting speed | none |
| `density` | kilograms per cubic metre (so the mass) | 500 |
| `friction` | grip, 0 to 1 | 0.6 |
| `bounce` | springiness, 0 to 1 | 0.1 |
| `material` | what it sounds like | 0 |
| `static` | `true`: it never moves (a floor, a wall) | false |
| `color`, `visible`, `glass`, `cloudy` | how it looks (`visible = false` collides but is not drawn) | grey, shown |
| `group` | multiplayer: only players who see this group get it. **This is not a collision layer.** | 0 |

In the engine a body and its shape are one thing: the body *has* a shape (here a box). There is no separate "collision shape" or "rigid body" button to click.

## 2. Open the cube up in the editor

Make a cube as in Lesson 0b (**+** > **Cube**, **Add component** > **Rigid body**) and click it in the Scene list. The **Inspector** shows, from the top:

- **Placement**: **Position**, **Turn**, **Scale**: where it is, how it is turned and how big. <!-- check: docs/EDITOR.md "Adding things (+ Add)" -->
- **Components**: the list of powers it has, with the buttons **Add component**, **Open source** and **Shape code (C++)**. <!-- check: EditorAddUi.cpp -->
- Then **Kind** (**Prop**, **Weapon**, **Tool**, **Interactable** or **Pickup**: what a player can do with it), **Size**, and **Collider**: its **Shape** (**Box**, **Sphere**, **Capsule** or **Mesh**) and a **Fit to the model** button.
- **Rigid body**, once you added it: **Type** (**Static**, **Dynamic**, **Kinematic**), **Mass**, **Friction**, **Bounce**.

Click **Open source**. The editor opens the file the cube lives in, `prefabs/cube.prefab.json` (a second cube is `Cube 2`). That file is the cube's whole description in text: **what you changed in the Inspector is what you read in the file**. Change **Bounce** in the Inspector, press **Ctrl+S**, look at the file again: the number moved. <!-- check: the thread says Open source shows prefabs/cube.prefab.json; the field names inside it are filled in here when the bundle is read -->
Click **Shape code (C++)**: it shows the *engine's* own line that makes a box shape (the same road as section 3). It is for reading; you do not edit it.

What the Inspector of a body made by a *script* (`physics.box`) shows is less: its list entry is `Body 12 (dynamic)` and its **Physics body** rows (**Moves**, **Centre**, **Half size**, **Velocity**, **Spin**, **Mass**) are only shown. <!-- source: EditorModule.cpp:911; EditorInspector.cpp:714-729 --> A model has a **Made by** row. <!-- source: EditorInspector.cpp:668 --> A script-made body has no **Made by** row yet.

> Coming soon (G40): a **Made by** row and a **View source** button for script-made bodies too. For now: **Open source** works on things made with **+ Add** (the file is `prefabs/<name>.prefab.json`); for a body a script made, open the **Code** view and look for `physics.box` yourself. (Whether the bundle gives bodies a **Made by** row is still to check.)

## 3. Where the cube is made in the engine

If you want to read the engine's own code (C++), this is the road a `physics.box` line takes:

1. `engine/src/modules/ScriptModule.cpp`: the function that reads your table (the lines `d.halfExtents = ... "size"`, `d.density = ...`, `d.friction = ...`, and `static` becoming `Motion::Static`).
2. `engine/include/kke/RigidWorld.h`: `struct BodyDesc`, the engine's own description of any body: its shape (`Box`, `Sphere`, `Capsule`, `ConvexHull`, `Mesh`, `HeightField`, `Compound`), `halfExtents`, `radius`, `motion`,
   `density` or `mass`, `friction`, `restitution` (the bounce), `material`, `position`, `rotation`.
3. `engine/src/backends/jolt/JoltWorld.cpp`: the one file that turns a `BodyDesc` into the physics library's shape and body (the engine never lets a game talk to the library directly: `docs/BACKENDS.md`).
4. How it is *drawn*: scripts' boxes and spheres are drawn as a box or sphere in their `color` by the script module; there is no model file for a cube.

## 4. Layers: what collides with what

The physics library decides which pairs of bodies can touch with **object layers**. The engine has seven, fixed in `JoltWorld.cpp` (`namespace Layers`): **static**, **moving**, **cloth**, **cloth collider**, **query**, **debris** and
**query debris**, and a fixed table says which meet (static and moving bodies meet moving bodies, cloth, query rays and debris; cloth meets only cloth colliders; debris meets debris...). A `physics.box` is *static* or *moving* depending on its `static` field. That is all.

**Before the editor thread's + Add build you could not choose a layer or a "collides with" list** for a body: not in Lua (`physics.box` has no such field), not in a scene file, a prefab or a level, and not in the Inspector. (`group` is for multiplayer visibility; `debris` and `clothOnly` are
two internal flags for rubble and cloth.) A game that needs "enemies do not collide with each other" or "this wall lets bullets through" could not say so. That was gap G43; the settings below are the first answer to it.

> Collision layers (G43) are in the editor's settings now: **Game settings** > **Collision layers**, where each layer has **Is on** and **Collides with**. <!-- check: EditorAddUi.cpp / docs/EDITOR.md; the thread says G43 is in the UI, what the engine does with it still to be read from the bundle --> Try it: give the cube a layer, switch **Collides with** off for the floor's layer and press **Play**: it should fall through. **[theory]**: what exactly the settings change (a layer on each object, the list of layers, saved where) is to be checked against the bundle. For older builds: nothing; the only choice is **Stays put** (`static`).

## 5. A cube in a file

A cube made by `physics.box` lives in code. The engine's files that describe objects are:

- **Scenes** (`assets/scenes/*.scene.json`, `engine/include/kke/SceneFile.h`): each object names a **pack model** (`asset`), a `position`, `yaw`, `scale`, and `collision`: `mesh`, `box` or `none`; optionally `breakable`. There is no mass, no static/dynamic choice, no friction and no layer: a scene object is a piece of level.
- **Prefabs** (`prefabs/*.prefab.json`, `engine/include/kke/Prefab.h`): a model with named **parts** (a light, an effect, a sound, another model, a socket, an origin point). No physics.
- **Levels** (`levels/*.level.json`, the Level panel, `docs/LEVEL.md`): **brushes** with a `shape` (`box`, `wedge`, `cylinder` or `stairs`), `pos`, `size`, `yaw`, `material`: the closest thing to a cube in a file.

Before **+ Add** there was no file you could open and edit that said "this is a dynamic box, 1 kilogram, bouncy, on this layer". A cube made with **+ Add** is that file (below).

> A cube made with **+ Add** *is* a file now: `prefabs/cube.prefab.json`, which **Open source** opens (section 2). The prefab's shape fields are the Collider (**Shape**, size) and the **Rigid body** (**Type**, **Mass**, **Friction**, **Bounce**). <!-- check: Prefab.h and the bundle --> Coming soon (G44): editor buttons for the new shapes (wedge, hull, capsule) and a shape file for them. For now: the code route in section 7.

## 6. Make it a different shape

- **A ball:** change `physics.box { ... size = Vec(1, 1, 1) ... }` to `physics.sphere { pos = Vec(0, 3, 0), radius = 0.5, ... }`. Play: it rolls where the cube slid. (With nodes: **Make a ball** instead of **Make a box**.) <!-- source: GameNodes.cpp:468 -->
- **A triangle (a wedge), the closest working way today:** the **Level** panel draws one. It is not a physics body yet. Steps:
  1. Open the **Level** panel: it is a tab at the bottom of the **Scene** view. <!-- source: engine/src/modules/EditorViews.cpp:65 -->
  2. Click **New** to start an empty level and type a **Name** (for example `ramp`). <!-- source: EditorLevelUi.cpp:566-572 -->
  3. In the toolbar's drop-down (it says **Box**) choose **Wedge**. <!-- source: EditorLevelUi.cpp:101,535 -->
  4. Click in the **Front** view (one of the four views **Top**, **Front**, **Side**, **3D**). A wedge is placed: in the **Front** and **Side** views it looks like a **triangle**. <!-- source: EditorLevelUi.cpp:641 -->
  5. Click the wedge to pick it. The panel on the side shows its **Name**, **Shape** (box, wedge, cylinder, stairs), **Position**, **Size** and **Turn**. Change **Size** to make a long low slope. <!-- source: EditorLevelUi.cpp:1076-1093 -->
  6. Click **Save** (or press **Ctrl+S**). It is written to `levels/ramp.level.json`. <!-- source: EditorLevelUi.cpp:608 -->
  7. Check the **3D** view: with **Solid** on, the slope is drawn as a slope. <!-- source: EditorLevelUi.cpp:613 -->

  Say it plainly: **this only draws and saves a triangle.** A script builds the level for the game with `blockout.boxes`, and a wedge there becomes **the box that holds it** (`docs/LEVEL.md` "Not yet"): a ball would hit a block, not roll down a slope. The real edit comes with G42 and G45.

> Coming soon (G42, code route done): `physics.hull`, `physics.wedge`, `physics.capsule` and a full turn for every body exist in build b40 and newer: section 7 uses them. The editor buttons for them come with G44. For now (older builds): the Level panel's wedge above for the picture, and `physics.box` with a `yaw` for a turned wall.

> Coming soon (G45): wedges, cylinders and stairs in the Level panel collide exactly. For now: they collide as the box that holds them; for an exact ramp load the baked mesh (`blockout.bake` writes `levels/<name>.obj`).


## 7. Make a triangle that really collides (code, optional)

**[theory]. Needs build b40 or newer** (the build that has `physics.hull`, `physics.wedge` and `physics.capsule`; the G42 work). Written from the description of that work, not yet run in the editor; the page is checked against `docs/api/lua/physics.yaml` of that build when it arrives. If your editor is older, `physics.hull` is "not a function" and you can stop at section 6.

Section 6 drew a triangle but a ball could not roll down it. With this build a script can make a body whose shape is *any* lump you describe by its corner points: a **hull**. Type this into `scripts/main.lua` (Lesson 1 says how to open it):

```lua
local floor = physics.box { pos = Vec(0, -0.25, 0), size = Vec(20, 0.5, 20), static = true }

local ramp = physics.hull {
  pos = Vec(0, 0, 0),
  static = true,
  points = {
    Vec(-0.5, 0, -0.5), Vec(0.5, 0, -0.5), Vec(0, 0.8, -0.5),   -- the triangle at the back
    Vec(-0.5, 0, 0.5),  Vec(0.5, 0, 0.5),  Vec(0, 0.8, 0.5),    -- the same triangle at the front
  },
}

local ball = physics.sphere { pos = Vec(0.1, 3, 0), radius = 0.2 }
```

Line by line, in plain words:

1. **The floor** is a flat box that never moves (`static = true`), the same line as in Lesson 1.
2. **`physics.hull`** makes a body out of *corner points*. The engine wraps the tightest lump around all of them, like cling film round a handful of marbles.
3. **`pos`** is where the lump's own zero point sits in the world (the middle of its floor edge here: the points are measured from it).
4. **`points`** is the list of corners, each one `Vec(across, up, along)`. The first three corners (the ones at `-0.5` along) are a **triangle**: wide at the bottom (`-0.5` to `0.5`, height `0`), one point at the top (height `0.8`). The next three are the same triangle again, one metre further along (`0.5`). Together they make a **triangular prism**: a slope on each side, like a tent.
5. **The ball** starts 3 metres up, a little to the right of the top (`0.1`), so it lands on the right-hand slope.

**Press Play.** The ball falls, hits the slope and **rolls off it** towards the right, onto the floor.

**Why not just three points?** A triangle by itself has no thickness: it is flat, like a sheet of paper. Physics needs something it can be *inside* or *outside* of, so the engine **refuses** a set of points that lie flat on one plane (the error says so in the Scripts console). Giving the triangle **depth** (the same three corners again, one metre along) turns it from paper into a solid. You may use 4 to 64 points.

**A shorter way for a slope: `physics.wedge`.** A wedge is the most common hull, so it has its own line. Its slope rises towards `+z`:

```lua
local wedge = physics.wedge { pos = Vec(3, 0.5, 0), size = Vec(2, 1, 2), static = true }
```

To turn it so the slope faces the other way, give it a **turn** with `rot`. `rot = Vec(pitch, yaw, roll)` is in degrees: pitch tips it forward, yaw turns it about *up*, roll rolls it sideways. Here a yaw of 90 turns the slope a quarter turn:

```lua
local wedge = physics.wedge { pos = Vec(3, 0.5, 0), size = Vec(2, 1, 2), rot = Vec(0, 90, 0), static = true }
```

Every body can be turned this way now (`yaw`, `rot` or a quaternion), and `physics.rotation(id)` and `physics.setRotation(id, ...)` read and change a body's turn while the game runs. A capsule (a pill: a cylinder with round ends) is `physics.capsule { pos = Vec(0, 2, 0), radius = 0.3, height = 1.6 }`.

> Coming soon (G44): the editor's own buttons for these shapes, and a shape file you can save. For now: the code route above is the way; the editor's Inspector still only shows a body's rows.

## What you learned

A cube is not a file: it is a **body** (a shape, a way of moving, a weight, a grip) that one line of code, or a menu item, asks the physics world to make. The editor can show a body's size, speed and mass but not how it was made;
the engine has collision layers but does not let you choose them; and (before build b40) the only shapes Lua can make are the box and the ball; the closest to a triangle you can make today is a Level-panel wedge, which draws and saves but does not roll. The gaps below are what would change that.

## The gaps this lesson found (for the editor and engine threads)

| # | What | Where it shows |
|---|---|---|
| G40 | **View source** for a selected object: a body should say which script and line made it (models do) and offer to open it in the Code view. | section 2 |
| G41 | The body's rows editable in the Inspector. The thread's build has **Collider** and **Rigid body** rows you can change on things made with **+ Add** (to check in the bundle); a script-made body's **Physics body** rows are still read-only. | section 2 |
| G42 | Lua could only make boxes and spheres, and a box could only be yawed. Done in another thread (build b40 and newer): `physics.hull`, `physics.wedge`, `physics.capsule` and a turn for every body; section 7 uses them. The editor's own buttons come with G44. | section 7 |
| G43 | Collision layers: **Game settings** > **Collision layers** (**Is on**, **Collides with**) per the editor thread; what it does in Lua and in the files is still to check. | section 4 |
| G44 | A cube made with **+ Add** is `prefabs/<name>.prefab.json`; still open: editor buttons and a shape file for the wedge, hull and capsule. | sections 5, 7 |
| G45 | Wedges, cylinders and stairs in the Level panel collide as their box: a ramp built there can not be rolled down. | section 6 |
