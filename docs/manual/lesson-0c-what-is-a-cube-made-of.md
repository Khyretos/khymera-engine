# Lesson 0c: what is a cube made of?

**[theory]** Nobody has followed these steps in the editor yet. This lesson was written on 2026-11-25 from what the engine's code and files say *today* (the places are named so you can check them), and
it says plainly where the editor can not yet show you what you need. Those places are gaps G40 to G45 in [the gaps list](../lessons/EDITOR-GAPS.md), for the editor and engine threads.
It follows [Lesson 0b](lesson-0b-shapes-and-physics.md), where you made a cube with the mouse. Time: about 20 minutes. Only the first part needs a line of code.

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

Read it in plain words: *make a box-shaped body whose middle starts 3 metres up, 1 metre wide, tall and deep, painted brown.* Everything you did with **+ Add > Cube** in Lesson 0b is in that line. The fields `physics.box` accepts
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

The editor has a shape's **collision shape** and **rigid body** as two pieces; in the engine they are one thing, the body, with its shape (here a box).

## 2. Look at it in the editor

Press **Play** (or run the game in the editor) and look at the **Scene** list: the cube is there as `Body 12 (dynamic)`: its number and how it moves. Click it. The **Inspector** shows, read-only:
**Moves** (static, kinematic or dynamic), **Centre**, **Half size**, **Velocity**, **Spin** and **Mass**. The Inspector says "Editing its shape and mass comes with the physics tools".

What you can **not** see there yet: its shape kind (a box?), its density, friction, bounce, material, collision layer, and *which line of which script made it*. Models in the Scene list do show a **Made by** row (the script and line); bodies do not.
These are gaps G40 (a way to **View source** from a selected object) and G41 (the full description, editable, in the Inspector).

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

**You can not choose a layer or a "collides with" list** for a body: not in Lua (`physics.box` has no such field), not in a scene file, a prefab or a level, and not in the Inspector. (`group` is for multiplayer visibility; `debris` and `clothOnly` are
two internal flags for rubble and cloth.) A game that needs "enemies do not collide with each other" or "this wall lets bullets through" can not say so yet. This is gap G43: layers and masks in the body's description, in Lua, in scene and
level data, a picker in the Inspector and a layer matrix in the project settings.

## 5. A cube in a file

A cube made by `physics.box` lives in code. The engine's files that describe objects are:

- **Scenes** (`assets/scenes/*.scene.json`, `engine/include/kke/SceneFile.h`): each object names a **pack model** (`asset`), a `position`, `yaw`, `scale`, and `collision`: `mesh`, `box` or `none`; optionally `breakable`. There is no mass, no static/dynamic choice, no friction and no layer: a scene object is a piece of level.
- **Prefabs** (`prefabs/*.prefab.json`, `engine/include/kke/Prefab.h`): a model with named **parts** (a light, an effect, a sound, another model, a socket, an origin point). No physics.
- **Levels** (`levels/*.level.json`, the Level panel, `docs/LEVEL.md`): **brushes** with a `shape` (`box`, `wedge`, `cylinder` or `stairs`), `pos`, `size`, `yaw`, `material`: the closest thing to a cube in a file.

So there is no file you can open and edit that says "this is a dynamic box, 1 kilogram, bouncy, on this layer". That is gap G44: a file for a shape (or those fields on a scene object), and a way to save a made shape as one.

## 6. Make it a different shape

- **A ball:** change `physics.box { ... size = Vec(1, 1, 1) ... }` to `physics.sphere { pos = Vec(0, 3, 0), radius = 0.5, ... }`. Play: it rolls where the cube slid. (Same fields, with `radius` instead of `size`.)
- **A wedge or a ramp:** the engine *can* make one (`BodyDesc::Shape::ConvexHull` takes a list of corner points: a wedge is a hull of six points), but **Lua does not offer it**: `physics` has only `box` and `sphere`, and `physics.box` can only be turned about *up* (`yaw`), never tilted. So a ramp can not be made from code
  today. In the **Level panel** a brush can be a `wedge`, but a wedge there collides as **the box that holds it** (`docs/LEVEL.md` "Not yet"): a ball would hit a block, not roll down a slope. These are gaps G42 (a hull or wedge body, a capsule, and full rotation for a box in Lua) and G45 (wedges in levels collide exactly).
- **Try it yourself, today:** the tilted floor of Lesson 0b *is* a ramp: tilt the plane with the **rotate tool**. That is the only ramp the mouse can make now.

## What you learned

A cube is not a file: it is a **body** (a shape, a way of moving, a weight, a grip) that one line of code, or a menu item, asks the physics world to make. The editor can show a body's size, speed and mass but not how it was made;
the engine has collision layers but does not let you choose them; and the only shapes Lua can make are the box and the ball. The gaps below are what would change that.

## The gaps this lesson found (for the editor and engine threads)

| # | What | Where it shows |
|---|---|---|
| G40 | **View source** for a selected object: a body should say which script and line made it (models do) and offer to open it in the Code view. | section 2 |
| G41 | The Inspector's physics body rows are read-only and incomplete: add the shape kind, density, friction, bounce, material and layer, and let them be edited (the Inspector says "comes with the physics tools"). | section 2 |
| G42 | Lua can only make boxes and spheres, and a box can only be yawed. Offer `physics.hull{points}` (or `physics.wedge`), a capsule, and pitch and roll. The engine already has ConvexHull and Capsule bodies. | section 6 |
| G43 | Collision layers and masks: fixed internal Jolt layers only; nothing in Lua, scene files, prefabs, levels or the Inspector. Add a layer and a "collides with" mask to the body description, a `layer=` / `collidesWith=` in Lua, the same in the data files, a picker in the Inspector and a layer matrix in the project settings. | section 4 |
| G44 | No file describes a physics shape. A shape file (or motion, mass, friction and layer fields on a scene object) and "save this as" from the Scene list. | section 5 |
| G45 | Wedges, cylinders and stairs in the Level panel collide as their box: a ramp built there can not be rolled down. | section 6 |
