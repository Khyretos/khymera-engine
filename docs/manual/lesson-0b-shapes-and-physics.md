# Lesson 0b: make a floor, a cube and a ball, and watch physics (no code)

**[theory]. Needs build b40 or newer** (the build with **+ Add**, **Add component** and the Collider in the editor). Every step below is **[theory]**: nobody has followed them with the mouse yet. A step becomes **[proven]** only after a mouse-driven run did it and its pictures were looked at.
Each button and row name below was checked against the source of the editor build that has **+ Add** (the bundle `editor-add-on-3313`, commit `7b034a48d`: `engine/src/modules/EditorAddUi.cpp`, `EditorShellUi.cpp`, `EditorInspector.cpp` and `docs/EDITOR.md`, "Adding things (+ Add)" and "Components (+ Add component)"); the file and line are in a hidden comment after the step. The editor thread also ran this flow once itself (Plane, Cube at height 3, Rigid body, F5, the cube falls from 3 to 0, F2, it is back at 3). No mouse-driven click-through of these pages has been done, so all of it stays **[theory]**.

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

2. **Add a plane.** In the Scene tree click the **+** button (to the left of **Filter nodes**), or right-click and choose **Add**. In the menu choose **Plane**. <!-- source (editor-add-on-3313): EditorShellUi.cpp:2218 addButton(), EditorShellUi.cpp:2582 menu "Add"; items Cube, Sphere, Capsule, Plane, Cylinder, Light, Camera, Empty, Group, Model... (EditorAddUi.cpp kAddEntries) --> A flat square appears and is named **Plane**.
3. **That is the whole floor.** A new Plane already has a **Static** collider, so it will not move and things can land on it. Click it in the Scene list and look at the Inspector: **Placement** (**Position**, **Turn**, **Scale**, **Tint**, **Shown**), then **Components** (the plane's own **Shape** and **Size** (10 x 10 metres), and its **Collider**). <!-- source: EditorInspector.cpp:590-607; EditorAddUi.cpp:273-285,378,429; a plane is made with a collider: EditorAddUi.cpp:114 -->

> A game whose `game.json` has no `RigidBodies` module shows a **Turn on physics** button in **Components**: click it once, then close the game and open it again (physics starts with the game). <!-- source: EditorAddUi.cpp:570 -->

## Make a cube that falls

4. **Add a cube.** **+** > **Cube**. The Scene list calls it **Cube** (a second one is `cube2`: the file is `prefabs/cube2.prefab.json`). It stands where the middle of the scene view looks, 1 metre wide, high and deep. <!-- source: EditorAddUi.cpp:55,107 -->
5. **Lift it.** With the cube picked, click the **Position** box in **Placement** and type `3` in the **Y** (up) number. The cube jumps to 3 metres up.
6. **Give it a rigid body.** In the Inspector click **Add component** and choose **Rigid body**. Its rows appear: **Type**, **Mass**, **Friction**, **Bounce**. Leave **Type** on **Dynamic**: gravity pulls it. <!-- source: EditorAddUi.cpp:273 "Add component", 600-640 the list Rigid body / Collider / Trigger area / Script / Breakable / Sound; Type 393, Mass 406 (default 1 kg), Friction 411 (0.6), Bounce 415 (0.1); Rigid body makes it Dynamic and gives it a collider -->
While the editor is open, the cube **holds still** in the air where you put it, even with a rigid body: that is on purpose, so you can place things high up. <!-- source: docs/EDITOR.md "Play and the editor" -->
7. **Press Play** (the green **Play** button, or **F5**), which lets go. <!-- source: EditorShellUi.cpp:1591 --> The cube falls from 3 metres, hits the floor and stops. Press **F2** to come back to the editor: the cube is back at 3. The game only *plays*, it does not change what you made.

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

- Every click above. The words are read from the source and the editor thread ran Plane > Cube > Rigid body > F5 > F2 once; nobody has done the sphere with **Bounce**, the **Static** mistake or the **Turn on physics** button with a mouse, and the exact place of the **+** button is not seen.
- Whether a new **Cube** also gets a collider by itself (source: yes, a shape made with **+ Add** is solid from the start, and **Rigid body** makes it **Dynamic**: EditorAddUi.cpp:114, 640).
- That **Bounce** `0.8` on the sphere makes it visibly bounce more than the cube.
