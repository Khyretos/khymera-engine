# Lesson 0b: make a floor, a cube and a ball, and watch physics (no code)

**[theory]. Needs build b40 or newer** (the build with **+ Add**, **Add component** and the Collider in the editor). Every step below is **[theory]**: nobody has followed them with the mouse yet. A step becomes **[proven]** only after a mouse-driven run did it and its pictures were looked at.
The words are from the editor thread's description of that work (commit `7b034a48d`, branch `claude/editor-on-3313`); the thread proved this flow once itself (Plane, Cube at height 3, Rigid body, F5, the cube falls from 3 to 0, F2, it is back at 3). The first click-through on a real build confirms each label, and the page changes where it differs. Each step names where its words come from in a hidden comment; the file is `engine/src/modules/EditorAddUi.cpp` and the section "Adding things (+ Add)" of `docs/EDITOR.md`, to be checked when that build is here.

You will make a floor, a cube that falls and lands on it, and a ball that bounces. **No code, no terminal.** Time: about 15 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Physics** | The part of the engine that pulls things down and lets them bump into each other, like in real life. |
| **Rigid body** | A label that says: *the physics should look after this one.* Gravity pulls it and it can be pushed. Without it a shape just hangs in the air. |
| **Type** | A rigid body's way of moving: **Static** (never moves, whatever hits it: a floor), **Dynamic** (gravity and pushes move it: a cube that falls) or **Kinematic** (only code moves it). |
| **Collider** | The invisible outline physics uses to know where a thing's surface is. Without one, other things go straight through. Its **Shape** is **Box**, **Sphere**, **Capsule** or **Mesh**. |
| **Bounce, Friction, Mass** | How much it springs back, how much it grips and how heavy it is. |
| **Component** | One thing you add to an object to give it a power: a rigid body is one, a collider is another. |

## Start

1. **Start the editor** and click **New project**. Type a name in **Name**, for example `my_shapes`, click **Blank** under **Start with**, then **Make and open**. <!-- source: EditorStartUi.cpp:674,718,746 --> The Scene list shows a **Camera**, a **Mood** and the **Lights** (a **Sun** and **Light 1**).

## Make the floor

2. **Add a plane.** In the Scene tree click the **+** button (to the left of **Filter nodes**), or right-click and choose **Add**. In the menu choose **Plane**. <!-- source: docs/EDITOR.md "Adding things (+ Add)": the menu lists Cube, Sphere, Capsule, Plane, Cylinder, Light, Camera, Empty, Group, Model... and Viewport --> A flat square appears and is named **Plane**.
3. **That is the whole floor.** A new Plane already has a **Static** collider, so it will not move and things can land on it. Click it in the Scene list and look at the Inspector: **Placement** (**Position**, **Turn**, **Scale**), then **Components**. <!-- source: docs/EDITOR.md "Components (+ Add component)" -->

> A project made before this build shows a **Turn on physics** button instead: click it once.

## Make a cube that falls

4. **Add a cube.** **+** > **Cube**. It is named **Cube** (a second one is **Cube 2**). It stands where the camera looks, half sunk into the floor.
5. **Lift it.** With the cube picked, click the **Position** box in **Placement** and type `3` in the **Y** (up) number. The cube jumps to 3 metres up.
6. **Give it a rigid body.** In the Inspector click **Add component** and choose **Rigid body**. Its rows appear: **Type**, **Mass**, **Friction**, **Bounce**. Leave **Type** on **Dynamic**: gravity pulls it. <!-- source: Add component menu: Rigid body, Collider, Trigger area, Script, Breakable and Sound -->
7. **Press Play** (the green **Play** button, or **F5**). The cube falls from 3 metres, hits the floor and stops. Press **F2** to come back to the editor: the cube is back at 3. The game only *plays*, it does not change what you made.

## A ball that bounces

8. **Add a sphere.** **+** > **Sphere**. Set its **Position** to `X 2`, `Y 4`, `Z 0`.
9. **Add component** > **Rigid body**. Set **Bounce** to `0.8`. (**Bounce** 0 is a dead thud, 1 a superball.)
10. **Press Play.** The ball falls beside the cube, hits the floor and bounces several times, higher than the cube would. **F2** to come back.

## Make a mistake on purpose, and fix it

The most common mistake is a **Type** left on **Static**.

1. Click the cube. In **Rigid body** change **Type** to **Static**.
2. Press **Play**. The cube **hangs in the air** at 3 metres: it never falls. Nothing tells you why, because nothing is wrong with the file: a static body is *meant* never to move.
3. Press **F2**. Change **Type** back to **Dynamic**. Press **Play**: it falls and lands.

The opposite happens to the floor: if the Plane's **Type** is **Dynamic**, it falls away with everything on it. When something does not fall, or everything falls, look at **Type** first.

If something falls through the floor instead, look at the **Collider**: with no collider, there is nothing for the other thing to touch.

## What you have

A floor that never moves, a cube that falls onto it and a ball that bounces: made with the mouse only. Everything you did is a **Rigid body** and a **Collider** on a shape: the same two things the code lessons make with `physics.box { static = true }` and friends.

> [!NOTE]
> [Lesson 1](lesson-1-3d-base.md) makes a floor, steps and a character with a few lines of code. [Lesson 0c](lesson-0c-what-is-a-cube-made-of.md) opens the cube up and shows what it is made of, and makes a real triangle.

## The other way: the Node Graph (no editor menus)

If your editor is older than build b40, or you like wires, the same world is three nodes in the **Node Graph** (this is the route this lesson used before + Add existed; it is checked against the node library, the clicks are **[theory]**):

1. Open the **Node Graph** and click **New graph**. Press **Space** to add a node. <!-- source: engine/src/modules/EditorViews.cpp:214,220; EditorGraphUi.cpp:742 -->
2. Add **When the game starts**, then **Make a box** for the floor (**Where** `0 -0.25 0`, **Size** `20 0.5 20`, **Stays put** on), then another **Make a box** for the cube (**Where** `0 3 0`, **Stays put** off), then **Make a ball** (**Where** `2 4 0`). Wire the white **>** pins one after another. <!-- source: engine/src/NodeGraph.cpp:62; GameNodes.cpp:464-470 -->
3. Press **Ctrl+S** and then **Play** (F5). <!-- source: EditorGraphUi.cpp:873; EditorShellUi.cpp:1591 --> **Stays put** plays the part of the rigid body's **Type**: on is **Static**, off is **Dynamic**. A floor with **Stays put** off falls away; a cube with it on hangs in the air: the same two mistakes as below.

## Still [theory], and what would change

- Every click above: the **+** button's place, the **Add** menu words, **Placement**, **Add component**, **Type**, **Bounce**, **F5** and **F2**. The editor thread proved the plane > cube > Rigid body > F5 > F2 flow itself; the rest is its description.
- Whether a new **Cube** also gets a collider by itself (the thread says a new Plane or Cube has a static Collider; a **Rigid body** with **Type** **Dynamic** then makes it fall).
- That **Bounce** `0.8` on the sphere makes it visibly bounce more than the cube.
