# Lesson 0c: what is a cube made of?

**[proven]** on a step means: on 2026-11-25 a test that points and clicks inside the editor (not with a physical mouse) did it in the build 41 editor (and again in build 42) on a new Blank project, and its pictures were looked at. **[theory]** means nobody has done it that way yet. 
This lesson was written from what the engine's code and files say (the places are named so you can check them, and buttons and rows have their file and line in hidden comments), and it says plainly where the editor can not yet do what you need. Those places are gaps in [the gaps list](../lessons/EDITOR-GAPS.md), for the editor and engine threads.
It follows [Lesson 0b](lesson-0b-shapes-and-physics.md), where you made a plane, a cube and a sphere with **+ Add** and **Add component**. Time: about 20 minutes. Only some parts need a line of code.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Body** | The physics world's name for one thing it looks after: a cube, a ball, a floor. |
| **Shape** | The outline physics uses for a body: a box, a sphere, a capsule (a pill), a *convex hull* (a lump made from a list of corner points: a wedge is one), or a *mesh* (the exact triangles of a model). |
| **Motion** | How a body moves: **static** (never), **kinematic** (only when code moves it) or **dynamic** (physics moves it: it falls, rolls and gets pushed). |
| **Density, mass** | How heavy it is. *Density* is kilograms per cubic metre; the engine works the *mass* out from the shape's size. Water is 1000, wood about 500. |
| **Friction, bounce** | How much it grips (0 is ice, 1 is rubber) and how much it springs back (0 is a dead thud, 1 a superball). |
| **Material** | A number that says what it *sounds* like when it hits something (stone, wood...). |
| **Collision layer** | A group a body belongs to, so that some groups can pass through each other. See "Layers" below. |

## 1. A cube in one line

**[proven]** for the typing (build 63, 2026-11-26: the two lines typed under what was there, no errors, the cube showed in Play). In build 40, selecting all the text of a script and replacing it **hides the Code view** (gap G49): add the lines **under** what is already in the file instead of pressing Ctrl+A. And a Blank project has **no floor**, so this cube alone falls out of sight and keeps falling (in the test run its height was -42 after a few seconds). Add a floor line first: `physics.box { pos = Vec(0, -0.25, 0), size = Vec(10, 0.5, 10), static = true }`.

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

**[proven]** Make a cube as in Lesson 0b (**+** > **Cube**, **Add component** > **Rigid body**) and click it in the Scene list. The **Inspector** shows, from the top (scroll down for the lower rows):

- **Placement**: **Position**, **Turn**, **Scale**, **Tint**, **Shown**: where it is, how far it is turned, how big it is drawn, its colour tint and whether it is drawn. <!-- source (editor-add-on-3313): EditorInspector.cpp:590-607 -->
- **Components**: what the cube does in the game, with the buttons **Add component**, **Open source** and **Shape code (C++)**. <!-- source: EditorAddUi.cpp:273,280,285 -->
- **Kind**: **Prop**, **Weapon**, **Tool**, **Interactable** or **Pickup**: what a player can do with it (a cube is a **Prop**). <!-- source: EditorAddUi.cpp:315,339 -->
- The shape's **Size**: width, height and depth in metres (a cube is 1, 1, 1). <!-- source: EditorAddUi.cpp:378 -->
- **Collider**: its **Shape** (**Box**, **Sphere**, **Capsule** or **Mesh**), **Fit to the model**, and, with that off, **Middle**, **Half size** (or **Radius**, **Half height**). <!-- source: EditorAddUi.cpp:429-465 -->
- **Rigid body** (after **Add component**): **Type** (**Static**, **Dynamic**, **Kinematic**), **Mass** in kilograms (only for **Dynamic**), **Friction**, **Bounce**. <!-- source: EditorAddUi.cpp:393-418 -->
- **Collision layers**: **Is on** and **Collides with** (section 4). <!-- source: EditorAddUi.cpp:474-509 -->
- Below those: **Model** (the file, its size, **Made by** `Editor`), **Model file** (meshes, triangles) and **Prefab** (how many copies, parts you can add).
![The cube's Inspector scrolled down: Rigid body, Collider, Collision layers, Model](lessons-media/lesson0c-cube-inspector.jpg)
*The cube's Inspector scrolled down: Rigid body, Collider, Collision layers, Model*


**[proven]** Click **Open source**. The Code view opens the file the cube lives in, `prefabs/cube.prefab.json`. Every thing made with **+ Add** is a prefab of its own, so a second cube is `prefabs/cube2.prefab.json`. <!-- source: docs/EDITOR.md "Adding things (+ Add)"; EditorAddUi.cpp:107 -->
![Open source: the cube's own file](lessons-media/lesson0c-open-source.jpg)
*Open source: the cube's own file*

This is a real one, as the editor wrote it for a new cube with a **Rigid body** (your `id` will differ; long numbers like `0.6000000238418579` simply mean 0.6):

```json
{
  "id": "45d471f3-03d8-4de3-97cd-63d436b4d911",
  "about": "A cube made with + Add. Its mesh (assets/shapes/cube.obj) is made by the engine from \"shape\"; the collider follows it. + Add component in the Inspector gives it a rigid body, a trigger area, a script...",
  "role": "prop",
  "model": "assets/shapes/cube.obj",
  "shape": {
    "kind": "cube",
    "size": [
      1.0,
      1.0,
      1.0
    ],
    "madeBy": "engine/src/ShapeMesh.cpp"
  },
  "body": {
    "motion": "dynamic",
    "mass": 1.0,
    "friction": 0.6000000238418579,
    "bounce": 0.10000000149011612
  },
  "collider": {
    "shape": "box",
    "autoFit": true,
    "center": [
      0.0,
      0.5,
      0.0
    ],
    "halfSize": [
      0.5,
      0.5,
      0.5
    ]
  },
  "parts": []
}
```

Field by field, in plain words:

| Field | What it is | The Inspector row |
|---|---|---|
| `id` | A name tag no other file shares. Stays the same if you rename the file (it is also in the `.meta` file beside it). | the **ID** under the name |
| `about` | A sentence for people: what this is. | none |
| `role` | What it is to the game: `prop`, `weapon`, `tool`, `interactable` or `pickup`. | **Kind** |
| `model` | The mesh that is drawn. For a cube it is `assets/shapes/cube.obj`, a file the engine writes from `shape`. | none |
| `shape.kind`, `shape.size` | Which built-in shape (`cube`, `sphere`, `capsule`, `plane`, `cylinder`) and how big it is in metres. Change **Size** and the mesh is made again. | **Size** |
| `shape.madeBy` | Which C++ file makes the mesh: for reading only (the **Shape code (C++)** button opens it). | **Shape code (C++)** |
| `body.motion` | `static`, `dynamic` or `kinematic`. A cube without the **Rigid body** component has no `body` at all. | **Type** |
| `body.mass` | Kilograms; only written for `dynamic`. | **Mass** |
| `body.friction`, `body.bounce` | Grip (0 ice to 1 rubber) and springiness (0 dead to 1 a superball). | **Friction**, **Bounce** |
| `collider.shape` | `box`, `sphere`, `capsule` or `mesh`. | **Shape** |
| `collider.autoFit` | `true`: the collider follows the model's own box. | **Fit to the model** |
| `collider.center`, `halfSize` (`radius`, `halfHeight`) | Where the middle is (from the model's origin, which is at the bottom of a built-in shape) and half its width, height and depth. | **Middle**, **Half size** |
| `layers`, `collidesWith` | Written only when you change them: the layers it is on and the layers it bumps into (empty `layers` means the first layer, empty `collidesWith` means all of them). | **Is on**, **Collides with** |
| `parts` | Lights, sounds and so on that belong to it: none for a new cube. | the **Prefab** section |

**[proven]** (build 63) What you changed in the Inspector is what you read in the file: change **Bounce**, press **Ctrl+S**, open the source again and the number moved (each change is saved to the file at once and is one undo step). <!-- source: docs/EDITOR.md "Components (+ Add component)" -->
**Shape code (C++)** is for people who have the engine's source code. In the plain download it only says, at the bottom of the window:
**This install has no engine source (engine/src/ShapeMesh.cpp): it comes with the source download.** That is all right: nothing in these
lessons needs it. (Seen in the batch 54 download by a test without the mouse.)
![Shape code (C++) in the plain download: the line at the bottom says the engine's source comes with the source download](lessons-media/lesson0c-b54-no-source.jpg)
*In the plain download, **Shape code (C++)** says the engine's source comes with the source download*

With the source code, it opens `engine/src/ShapeMesh.cpp` in the Code view, the engine's own code that makes the cube's mesh from its size,
read only **[proven]** (build 63, on a PC that had the source; the code checker marked **1 error** in it, though the engine builds it). <!-- source: EditorAddUi.cpp "Shape code (C++)" -->


What the Inspector of a body made by a *script* (`physics.box`) shows is different, see "A cube a script made" below: its list entry is `Body 12 (dynamic)`, its **Physics body** rows **Moves**, **Centre**, **Half size**, **Velocity**, **Spin** and **Mass** are only shown, and **Friction**, **Bounce**, **Material** and **Layer** can be changed live. <!-- source: EditorModule.cpp:911; EditorInspector.cpp:714-729 --> A model has a **Made by** row too. <!-- source: EditorInspector.cpp:668 -->

### A cube a script made, and how to keep it

Put the line from section 1 into `scripts/main.lua`; the game runs inside the editor, so the Scene tree lists its bodies. <!-- source: docs/EDITOR.md "Bodies a script made" -->

1. **[proven]** The cube is in the Scene tree under **Physics bodies**, named like `Body 8388608 (dynamic)` (the number is the engine's; yours may differ). Click it. The Inspector's **Physics body** group shows **Moves**, **Centre**, **Half size**, **Velocity**, **Spin**, **Mass** (500.0 kg: 1 cubic metre at a density of 500), then **Friction**, **Bounce**, **Material**, **Layer**, **Collides with**, **Shape** (`box (physics.box)`) and **Density**. <!-- source: EditorModule.cpp (the name); EditorInspector.cpp (the rows) -->

![A script's cube: its Physics body rows, Made by main.lua line 1, View source, Save as prefab](lessons-media/lesson0c-script-body.jpg)
*A script's cube: its Physics body rows, Made by main.lua line 1, View source, Save as prefab*

2. **[proven]** At the bottom of the Inspector it says **Made by main.lua line 1** (the script and the line that made it).
3. **[proven]** Click **View source**: the Code view opens `main.lua` at that line, so you can change the shape, size or density *for good*.

![View source opens main.lua at the line that made the cube](lessons-media/lesson0c-view-source.jpg)
*View source opens main.lua at the line that made the cube*

4. **[proven]** for **Bounce**: double-click its box, type `0.9`, press **Enter**. **Friction**, **Material** and **Layer** change the same way (**[theory]**; **Collides with** is only shown). **They are live only**: when the script reloads it makes the body again from its own line, so a change you want to keep goes in the line, or into a prefab (next step). **Shape** and **Density** come from that line.

![Bounce typed to 0.90: live only, the tip says so](lessons-media/lesson0c-body-bounce.jpg)
*Bounce typed to 0.90: live only, the tip says so*

5. **[proven]** Click **Save as prefab** (or right-click the row and choose **Save as Prefab**): the cube is saved as `prefabs/cube.prefab.json` (a second save becomes `cube2.prefab.json`). The status bar at the bottom says so. The file holds its shape and size, a collider, its rigid body (`"motion": "dynamic"`, `"mass": 500`), friction and bounce, and an `about` line saying which script line it came from.

![Saved cube.prefab.json: the status bar says where it went](lessons-media/lesson0c-saved-prefab.jpg)
*Saved cube.prefab.json: the status bar says where it went*

![Right-click on the row: Save as Prefab](lessons-media/lesson0c-row-menu.jpg)
*Right-click on the row: Save as Prefab*

6. **[proven]** (build 63) Place copies by dragging the file from the Project panel (open **prefabs**, drag **cube.prefab.json** into the scene): a copy appears with the same components. **+** > **Model...** opens the **Assets** view **[proven]**; placing a copy from there is **[theory]**. Each copy is a thing made with **+ Add**: edit it in the Inspector, with no code (section 2 above).

![A copy dragged from the Project panel, with the prefab's components](lessons-media/lesson0c-b63-dragged-copy.jpg)
*Build 63: the dragged copy, with the prefab's **Rigid body** and **Collider***

So a script-made body says which line made it and opens it (G40), its grip and bounce can be tried live (G41), and it can be kept as a file (G44, first part).

## 3. Where the cube is made in the engine

**You can skip this part.** It names files of the engine's source code, which the plain download does not carry.

If you want to read the engine's own code (C++), this is the road a `physics.box` line takes:

1. `engine/src/modules/ScriptModule.cpp`: the function that reads your table (the lines `d.halfExtents = ... "size"`, `d.density = ...`, `d.friction = ...`, and `static` becoming `Motion::Static`).
2. `engine/include/kke/RigidWorld.h`: `struct BodyDesc`, the engine's own description of any body: its shape (`Box`, `Sphere`, `Capsule`, `ConvexHull`, `Mesh`, `HeightField`, `Compound`), `halfExtents`, `radius`, `motion`,
   `density` or `mass`, `friction`, `restitution` (the bounce), `material`, `position`, `rotation`.
3. `engine/src/backends/jolt/JoltWorld.cpp`: the one file that turns a `BodyDesc` into the physics library's shape and body (the engine never lets a game talk to the library directly: `docs/BACKENDS.md`).
4. How it is *drawn*: scripts' boxes and spheres are drawn as a box or sphere in their `color` by the script module; there is no model file for a cube.

## 4. Layers: what collides with what

Some things should pass through each other: a bullet through a friend, a ghost through a wall. For that every thing has a **layer**, and a **"collides with" list** of layers.

**The rule** (from `docs/EDITOR.md` and the engine's test `RigidWorld.CollisionLayersLetABoxFallThroughWhatItDoesNotCollideWith`): two things touch only when **each one is on a layer the other collides with**. If either side says no, they pass through each other.

**Where in the editor** (read from the source; **[theory]** unless a step says otherwise):

1. Name the layers. Click nothing in the Scene tree (or click the game's name at the top of it): the game's own page has a section **Collision layers**, with the button **Add layer** and a **Layer name** box for each. There are up to 32; a new game has one, called `Default`. The names are saved in `game.json` as `"collisionLayers"`. <!-- source (editor-add-on-3313): EditorAddUi.cpp:753,773,786; docs/EDITOR.md "Collision layers" -->
2. **[proven]** that the table is there, with one column called **Default** and both boxes ticked: pick a thing, such as the cube. In the Inspector, **Collision layers** is a table with one column per layer and two rows: **Is on** (the layers this thing is on, at least one) and **Collides with** (the layers it bumps into; untick one and it passes through). <!-- source: EditorAddUi.cpp:474-509 -->
3. **Try it.** Add a layer called `Ghost` (**Add layer**, then type `Ghost` in its **Layer name**). Pick the cube. In **Is on** tick `Ghost` and untick `Default`. In **Collides with** tick only `Ghost`. Press **Play**: the cube **falls through the plane**, because the plane is on `Default` and the cube no longer collides with `Default`. (The engine's own test does this with two boxes and a ground: the one that does not collide with the ground's layer falls through and the other lands.) **F2** and put the ticks back.

From a script: `physics.box { layers = "Ghost", collidesWith = { "Ghost" } }`, with `physics.layer(name)` to read a layer's number and `physics.layers()` for the list. <!-- source: docs/EDITOR.md "Collision layers", docs/SCRIPTING.md (editor-add-on-3313) -->
`group` is still only multiplayer visibility, not a collision layer. With no `layers` a thing is on the first layer, and with no `collidesWith` it collides with all of them.

## 5. A cube in a file

A cube made by `physics.box` lives in code. The engine's files that describe objects are:

- **Scenes** (`assets/scenes/*.scene.json`, `engine/include/kke/SceneFile.h`): each object names a **pack model** (`asset`), a `position`, `yaw`, `scale`, and `collision`: `mesh`, `box` or `none`; optionally `breakable`. There is no mass, no static/dynamic choice, no friction and no layer: a scene object is a piece of level.
- **Prefabs** (`prefabs/*.prefab.json`, `engine/include/kke/Prefab.h`): a model with named **parts** (a light, an effect, a sound, another model, a socket, an origin point). No physics.
- **Levels** (`levels/*.level.json`, the Level panel, `docs/LEVEL.md`): **brushes** with a `shape` (`box`, `wedge`, `cylinder` or `stairs`), `pos`, `size`, `yaw`, `material`: the closest thing to a cube in a file.

Before **+ Add** there was no file you could open and edit that said "this is a dynamic box, 1 kilogram, bouncy, on this layer". A cube made with **+ Add** is that file (below).

> A cube made with **+ Add** *is* a file: `prefabs/cube.prefab.json`, which **Open source** opens (section 2). A body a script made becomes one with **Save as prefab** (section 2). The prefab's shape fields are the Collider (**Shape**, size) and the **Rigid body** (**Type**, **Mass**, **Friction**, **Bounce**). <!-- source: Prefab.cpp:184-219, EditorAddUi.cpp prefabFromBody --> Still open (G44, second part): editor buttons and a shape file for the wedge, hull and capsule, which today a script makes. For now: the code route in section 7.

## 6. Make it a different shape

**With the mouse (build b48 and newer): turn the cube into a triangle, and roll a ball off it.**

1. **+ Add** (the **+** at the top of the Scene tree) > **Plane**, then **+ Add** > **Cube**. The cube is picked. <!-- source: engine/src/modules/EditorAddUi.cpp kAddEntries -->
2. In the Inspector, under **Components**, find **Kind of shape**. It says `cube`. Choose **triangle**. The cube becomes a triangle seen from the front, 1 m deep: a tent, with a slope on each side. Its file changes too: open **Open source** and `"kind"` now says `"triangle"`, and the collider's `"shape"` says `"mesh"` (it fits the triangle's own corners). <!-- source: EditorAddUi.cpp ##shapeKind -->
3. Make it bigger: **Size** `4`, `2`, `2` (Ctrl+click a box to type in it). For a triangle, x is how wide its bottom is, y how high its tip is and z how deep it is. The thin cyan lines are its collider: they follow the slopes. <!-- source: ShapeMesh.cpp sizeMeaning -->
4. **+ Add** > **Sphere**. Set its **Position** to `0.6`, `4`, `0`: a little right of the tip, 4 m up.
5. **Add component** > **Rigid body**. Its **Type** says **Dynamic**: it falls.
6. **Play.** The ball falls, lands on the right-hand slope and **rolls off it** onto the plane.

**[proven] by mouse, 2026-11-25** (editor driven by mouse clicks and typing, not by code; pictures looked at): the ball's height went 4.0, 2.9, 1.47 (on the slope), then it rolled right to `x 3.1` on the plane. **Shape code (C++)** opens `engine/src/ShapeMesh.cpp` where the triangle is made, if you want to see how.

![Three frames: the ball above the orange triangle, on its ridge, then rolled off onto the plane](lessons-media/lesson0c-mouse-triangle-roll.jpg)
*Made with + Add and Kind of shape only: the ball falls on the triangle and rolls off it.*

**The same in the file (build 61 and newer).** **[proven]** on 2026-11-26 in the build 61 editor, by a test that points, clicks and types inside it (not with a physical mouse), on a new Blank project:

1. **+** > **Plane**, then **+** > **Cube**. The cube is picked.
2. In the Inspector, click **Open source**. The cube's file, `prefabs/cube.prefab.json`, opens in the **Code** view.
3. In the line `"kind": "cube",` change the word `cube` to `triangle`. Change nothing else.
4. Press **Ctrl+S**. Within a moment the line at the bottom says **Read cube.prefab.json again: it changed on disk**, and the file now has `"shape": "mesh"` under `"collider"`: the engine made the triangle and its collider and wrote them in.
5. Click the **Scene** view (the game-pad icon at the left edge). The cube is a triangle, and **Kind of shape** says **triangle**.

![The file after Ctrl+S: kind triangle, collider mesh](lessons-media/lesson0c-b61-file-saved.jpg)
*Build 61: after **Ctrl+S** the editor read the file again; the collider is now a mesh*

![The Scene view: the cube is a triangle](lessons-media/lesson0c-b61-file-triangle.jpg)
*The same cube in the Scene view, now a triangle*

**Without the newest build, or for other shapes:**

- **A ball:** change `physics.box { ... size = Vec(1, 1, 1) ... }` to `physics.sphere { pos = Vec(0, 3, 0), radius = 0.5, ... }`. Play: it rolls where the cube slid. (With nodes: **Make a ball** instead of **Make a box**.) <!-- source: GameNodes.cpp:468 -->
- **A triangle (a wedge) that you draw:** the **Level** panel draws one. It is not a physics body yet. Steps:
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

**Needs build b40 or newer** (the build that has `physics.hull`, `physics.wedge` and `physics.capsule`; the G42 work). Checked against `docs/api/lua/physics.yaml` of the G42 work. If your editor is older, `physics.hull` is "not a function" and you can stop at section 6.

Section 6 drew a triangle but a ball could not roll down it. With this build a script can make a body whose shape is *any* lump you describe by its corner points: a **hull**. Type this into `scripts/main.lua` (Lesson 1 says how to open it):

```lua
local floor = physics.box { pos = Vec(0, -0.25, 0), size = Vec(20, 0.5, 20), static = true, color = Vec(0.2, 0.25, 0.2) }

local ramp = physics.hull {
  pos = Vec(0, 0, 0),
  static = true,
  color = Vec(0.95, 0.55, 0.1),                              -- orange, so you can see it
  points = {
    Vec(-0.5, 0, -0.5), Vec(0.5, 0, -0.5), Vec(0, 0.8, -0.5),   -- the triangle at the back
    Vec(-0.5, 0, 0.5),  Vec(0.5, 0, 0.5),  Vec(0, 0.8, 0.5),    -- the same triangle at the front
  },
}

local ball = physics.sphere { pos = Vec(0.1, 3, 0), radius = 0.2, color = Vec(0.55, 0.3, 0.85) }   -- purple
```

Line by line, in plain words:

The `color` fields only paint the things (red, green, blue from 0 to 1) so you can tell them apart.

1. **The floor** is a flat box that never moves (`static = true`), the same line as in Lesson 1.
2. **`physics.hull`** makes a body out of *corner points*. The engine wraps the tightest lump around all of them, like cling film round a handful of marbles.
3. **`pos`** is where the points are measured from: each point is that many metres from `pos`. Here `pos` is the middle of the prism's floor, on the floor.
4. **`points`** is the list of corners, each one `Vec(across, up, along)`. The first three corners (the ones at `-0.5` along) are a **triangle**: wide at the bottom (`-0.5` to `0.5`, height `0`), one point at the top (height `0.8`). The next three are the same triangle again, one metre further along (`0.5`). Together they make a **triangular prism**: a slope on each side, like a tent.
5. **The ball** starts 3 metres up, a little to the right of the top (`0.1`), so it lands on the right-hand slope.

**Press Play.** The ball falls, hits the slope and **rolls off it** towards the right, onto the floor.

**[proven] for the script itself** (the typing in the editor is still **[theory]**): the batch 40 build ran this script headless on 2026-11-25 for 240 frames at 1/60 s with no script error, and both pictures below were looked at. The ball's place (across `x`, up `y`): frame 10 `x 0.10, y 2.85`; frame 40 `x 0.14, y 0.88` (it touches the slope: the ball's middle is its radius above the surface); frame 50 `x 0.54, y 0.50`; frame 60 `x 0.95, y 0.21` (off the slope, on the floor); frames 70 to 240 `y 0.20` (rolling on the floor, whose top is at 0), `x` growing from 1.37 to 8.03. It never goes below `y 0.2`: it does not fall through the slope or the floor. The two wedge examples were run headless on an earlier build with the same shapes: the ball on the plain wedge ends at `z -8.8`, the one on the `rot = Vec(0, 90, 0)` wedge at `x -11.8` (it rolled off the edge of the 20 metre floor; no picture, so those stay **[theory]**).

![The purple ball touching the orange triangular prism](lessons-media/lesson0c-hull-touch.jpg)
*Frame 40: the purple ball lands on the right-hand slope of the orange prism.*

![The ball on the floor beside the prism](lessons-media/lesson0c-hull-rolled.jpg)
*Frame 70: it has rolled off to the right and runs on across the floor.*

**Why not just three points?** A triangle by itself has no thickness: it is flat, like a sheet of paper. Physics needs something it can be *inside* or *outside* of, so the engine **refuses** a set of points that lie flat on one plane (the error says so in the Scripts console). Giving the triangle **depth** (the same three corners again, one metre along) turns it from paper into a solid. You may use 4 to 64 points.

**A shorter way for a slope: `physics.wedge`.** A wedge is the most common hull, so it has its own line. `size` is its width, its height at the back and its depth, `pos` is the middle of that box, and the slope rises towards `+z` (the back is the tall end):

```lua
local wedge = physics.wedge { pos = Vec(3, 0.5, 0), size = Vec(2, 1, 2), static = true }
```

To turn it so the slope faces the other way, give it a **turn** with `rot`. `rot = Vec(pitch, yaw, roll)` is in degrees: pitch tips it forward, yaw turns it about *up*, roll rolls it sideways. Here a yaw of 90 turns the slope a quarter turn, so it now rises towards `+x` and a ball put on it rolls towards `-x` (the plain wedge's ball rolls towards `-z`):

```lua
local wedge = physics.wedge { pos = Vec(3, 0.5, 0), size = Vec(2, 1, 2), rot = Vec(0, 90, 0), static = true }
```

Every body can be turned this way now (`yaw`, `rot` or a quaternion), and `physics.rotation(id)` and `physics.setRotation(id, ...)` read and change a body's turn while the game runs. A capsule (a pill: a cylinder with round ends) is `physics.capsule { pos = Vec(0, 2, 0), radius = 0.3, height = 1.6 }`.

> Coming soon (G44, second part): the editor's own buttons for the wedge, hull and capsule, and a way to save them as a prefab (**Save as prefab** today saves a box or a ball). For now: the code route above.

## What you learned

A cube is a **body**: a shape, a way of moving, a weight and a grip. One line of code or one menu item asks the physics world to make it; a cube made with **+ Add** is also a file (`prefabs/cube.prefab.json`). With the newest builds you choose its **collision layers**, open the line that made a script's cube, keep it as a prefab, and make a real triangle with `physics.hull` or `physics.wedge`. The gaps below say which parts need which build, and what is still missing.
the engine has collision layers but does not let you choose them; and (before build b40) the only shapes Lua can make are the box and the ball; the closest to a triangle you can make today is a Level-panel wedge, which draws and saves but does not roll. The gaps below are what would change that.

## The gaps this lesson found (for the editor and engine threads)

| # | What | Where it shows |
|---|---|---|
| G40 | Done in the editor-add2-on-3313 build: a script-made body's Inspector says **Made by** `main.lua line N` with a **View source** button. | section 2 |
| G41 | Done: **Friction**, **Bounce**, **Material** and **Layer** of a script-made body change live (not kept after a reload); the shape and density come from its line (**View source**); things made with **+ Add** have all their rows editable and saved. | section 2 |
| G42 | Lua could only make boxes and spheres, and a box could only be yawed. Done in another thread (build b40 and newer): `physics.hull`, `physics.wedge`, `physics.capsule` and a turn for every body; section 7 uses them. The editor's own buttons come with G44. | section 7 |
| G43 | Done in the editor-add-on-3313 build: **Collision layers** on the game's page, **Is on** / **Collides with** in the Inspector, `layers` / `collidesWith` in Lua and in the prefab file; the engine's own test shows a box falling through a layer it does not collide with. Not done by anyone with a click-through. | section 4 |
| G44 | Done for the editor (b48): **+ Add** > **Triangle** and **Kind of shape** in the Inspector make a triangle that collides with its own shape (section 6). Before that, first part: **Save as prefab** (Inspector button, and **Save as Prefab** on the Scene row) writes `prefabs/<shape>.prefab.json` for a box or ball; still open: wedge, hull and capsule as prefabs and editor buttons for them. | sections 2, 5, 7 |
| G45 | Wedges, cylinders and stairs in the Level panel collide as their box: a ramp built there can not be rolled down. | section 6 |
