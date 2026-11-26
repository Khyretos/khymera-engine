# Lesson 0b: make a floor, a cube and a ball, and watch physics (no code)

**Needs build b41 or newer.**
**[proven]** on a step means: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did that step in the build 41 editor (and again in build 42), on a new Blank project, and the pictures it took were looked at. **[theory]** means nobody has done it with the mouse yet.
The words for buttons and rows were also checked against the editor's source (the file and line are in a hidden comment after the step).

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

1. **[proven]** **Start the editor** and click **New project**. Type a name in **Name**, for example `my_shapes`, click **Blank** under **Start with**, then **Make and open**. <!-- source: EditorStartUi.cpp:674,718,746 --> The editor opens. The Scene list on the left shows your project's name and, under it, a **Camera**.

## Make the floor

2. **[proven]** **Add a plane.** In the Scene list click the **+** button (to the left of **Filter nodes**). In the menu choose **Plane**. <!-- source: EditorShellUi.cpp addButton(); EditorAddUi.cpp kAddEntries --> A flat square appears. The Scene list shows **Models** > **Plane**, and under **Physics bodies** one body.

![The + menu: Cube, Sphere, Capsule, Plane, Cylinder, Light, Camera, Empty, Group, Model, Viewport](lessons-media/lesson0b-add-menu.jpg)
*The + menu: Cube, Sphere, Capsule, Plane, Cylinder, Light, Camera, Empty, Group, Model, Viewport*

3. **[proven]** **That is the whole floor.** A new Plane already has a **Collider**, so things can land on it, and it never moves. Look at the **Inspector** on the right: **Placement** (**Position**, **Turn**, **Scale**, **Tint**, **Shown**), then **Components** (**Kind**, the shape's **Size** of 10 x 10 metres, and its **Collider**). A **Sun** appears under **Lights** in the Scene list: it gives the shapes light and shadows. <!-- source: EditorInspector.cpp; EditorAddUi.cpp -->

![A new plane: grey floor, Inspector with Components](lessons-media/lesson0b-plane.jpg)
*The grey floor, picked; a Sun has appeared under Lights.*

> A game whose `game.json` has no `RigidBodies` module shows a **Turn on physics** button in **Components**: click it once, then close the game and open it again. **[proven]** on build 61 up to the click: the button shows under the cube's **Collider**, the bottom line then says **Physics is on in game.json: close the game and open it again to start it.** Opening it again and watching the physics work is **[theory]**. <!-- source: EditorAddUi.cpp:570 -->

## Make a cube that falls

4. **[proven]** **Add a cube.** **+** > **Cube**. The Scene list shows **Cube**. It is orange, and it stands on the floor where the middle of the view looks, 1 metre wide, high and deep.

![A new orange cube on the floor](lessons-media/lesson0b-cube-added.jpg)
*The new cube, picked, in the editor.*

5. **[proven]** **Lift it.** In **Placement**, double-click the middle box of **Position** (that is **Y**, up), type `3` and press **Enter**. The cube goes 3 metres up and its shadow stays on the floor.

6. **[proven]** **Give it a rigid body.** In the Inspector click **Add component** and choose **Rigid body**. New rows appear: **Type**, **Mass** (1.00 kg), **Friction** (0.60) and, a little further down, **Bounce** (0.10). Leave **Type** on **Dynamic**: gravity pulls it. <!-- source: EditorAddUi.cpp:273,393-418 -->

![Add component: Rigid body, Collider (already there), Trigger area, Script, Breakable, Sound](lessons-media/lesson0b-component-menu.jpg)
*Add component: Rigid body, Collider (already there), Trigger area, Script, Breakable, Sound*

![The Rigid body rows: Type Dynamic, Mass, Friction](lessons-media/lesson0b-rigid-body.jpg)
*The Rigid body rows: Type Dynamic, Mass, Friction*

**[proven]** While you are editing, the cube **holds still** in the air, even with a rigid body: that is on purpose, so you can place things high up. <!-- source: docs/EDITOR.md "Play and the editor" -->

7. **[proven]** **Press Play** (the green **Play** button, or the key **F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The game takes the whole window and shows the whole scene. The cube comes down, lands on the floor and stops. Press **F2** to come back to the editor: the cube is at 3 again. The game only *plays*, it does not change what you made. <!-- source: EditorShellUi.cpp:1591 -->

![Playing: the cube has fallen onto the floor](lessons-media/lesson0b-cube-landed.jpg)
*Playing: the cube has fallen onto the floor.*

In the test run the cube's height went 2.90, 1.49, then 0.00 on the floor, and after **F2** it was 3.00 again.

## A ball that bounces

8. **[proven]** **Add a sphere.** **+** > **Sphere** (it is blue). Type `2`, `4`, `0` in its three **Position** boxes.
9. **[proven]** **Check its outline is round.** Further down, under **Collider**, **Shape** already says **Sphere** (seen on build 61). In build 42 and older it said **Box**: click the box beside **Shape** and choose **Sphere**.

![The Collider's Shape list, Sphere chosen](lessons-media/lesson0b-collider-sphere.jpg)
*Collider > Shape: Sphere.*

10. **[proven]** **Add component** > **Rigid body**. Scroll the Inspector down to **Bounce**, double-click it, type `0.8` and press **Enter**. (**Bounce** 0 is a dead thud, 1 a superball.)

![Bounce set to 0.80](lessons-media/lesson0b-bounce.jpg)
*Bounce set to 0.80.*

11. **[proven]** **Press Play.** The cube lands; the ball falls beside it, hits the floor and **bounces** several times. Press **F2** to come back. In the test run the ball's height went 2.00, 1.84, 0.50, 0.79, 0.05: down, a hop up, and down again.

![Playing: the cube resting, the ball bouncing beside it](lessons-media/lesson0b-ball.jpg)
*Playing: the cube resting, the ball beside it.*

## Make a mistake on purpose, and fix it

The most common mistake is a **Type** left on **Static**.

1. **[proven]** Click **Cube** in the Scene list. In **Rigid body** click the box beside **Type** and choose **Static**. The **Mass** row disappears: a thing that never moves needs no weight.

![Type: Static, Dynamic or Kinematic](lessons-media/lesson0b-type-menu.jpg)
*Type: Static, Dynamic or Kinematic*

2. **[proven]** Press **Play**. The ball falls and bounces, but the **cube does not come down**: it hangs in the air at 3 metres for as long as the game runs. Nothing tells you why, because nothing is wrong with the file: a static body is *meant* never to move.

![Playing with Type Static: the cube hangs in the air](lessons-media/lesson0b-static-mistake.jpg)
*Playing with Type Static: the ball has fallen, the cube still hangs in the air*

3. **[proven]** Press **F2**. Click **Cube**, change **Type** back to **Dynamic** and press **Play**: the cube falls and lands.

![Fixed: the cube is back on the floor](lessons-media/lesson0b-fixed.jpg)
*Fixed: the cube is back on the floor*

**[proven]** (build 61, 2026-11-26) The opposite happens to the floor: if the Plane gets a rigid body with **Type** **Dynamic**, it falls away with everything on it. With the Plane's **Collider** taken off (the bin button beside **Collider**) the floor stays, and the cube falls straight through it: with no collider there is nothing for the other thing to touch. When something does not fall, or everything falls, look at **Type** first; when something falls through the floor, look at the **Collider**.

## What you have

A floor that never moves, a cube that falls onto it and a ball that bounces: made with the mouse only. Everything you did is a **Rigid body** and a **Collider** on a shape: the same two things the code lessons make with `physics.box { static = true }` and friends.

> [!NOTE]
> [Lesson 1](lesson-1-3d-base.md) makes a floor, steps and a character with a few lines of code. [Lesson 0c](lesson-0c-what-is-a-cube-made-of.md) opens the cube up and shows what it is made of, and makes a real triangle.

## The other way: the Node Graph (no editor menus)

If your editor is older than build b41, or you like wires, the same world is three nodes in the **Node Graph** (this is the route this lesson used before + Add existed; it is checked against the node library, the clicks are **[theory]**):

1. Open the **Node Graph** and click **New graph**. Press **Space** to add a node. <!-- source: engine/src/modules/EditorViews.cpp:214,220; EditorGraphUi.cpp:742 -->
2. Add **When the game starts**, then **Make a box** for the floor (**Where** `0 -0.25 0`, **Size** `20 0.5 20`, **Stays put** on), then another **Make a box** for the cube (**Where** `0 3 0`, **Stays put** off), then **Make a ball** (**Where** `2 4 0`). Wire the white **>** pins one after another. <!-- source: engine/src/NodeGraph.cpp:62; GameNodes.cpp:464-470 -->
3. Press **Ctrl+S** and then **Play** (F5). <!-- source: EditorGraphUi.cpp:873; EditorShellUi.cpp:1591 --> **Stays put** plays the part of the rigid body's **Type**: on is **Static**, off is **Dynamic**. A floor with **Stays put** off falls away; a cube with it on hangs in the air: the same two mistakes as below.

## Still [theory], and what would change

- The Node Graph way above (no click of it has been done).
- Physics working after **Turn on physics** and opening the game again.

Next: [Lesson 0c: what is a cube made of?](lesson-0c-what-is-a-cube-made-of.md) and [Lesson 0d: make the cube a player](lesson-0d-make-the-cube-a-player.md).
