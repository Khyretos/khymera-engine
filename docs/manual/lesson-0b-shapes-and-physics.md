# Lesson 0b: make a floor, a cube and a ball, and watch physics (no code)

**Needs build b40 or newer** (the build with **+ Add**, **Add component** and the Collider in the editor).
**[proven]** on a step means: on 2026-11-25 a test that moves the real mouse and types on the real keyboard did that step in the build 40 editor, on a new Blank project, and the pictures it took were looked at. **[theory]** means nobody has done it with the mouse yet.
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

3. **[proven]** **That is the whole floor.** A new Plane already has a **Collider**, so things can land on it, and it never moves. Look at the **Inspector** on the right: **Placement** (**Position**, **Turn**, **Scale**, **Tint**, **Shown**), then **Components** (**Kind**, the shape's **Size** of 10 x 10 metres, and its **Collider**). <!-- source: EditorInspector.cpp; EditorAddUi.cpp -->
4. **[proven]** **Give the floor a colour.** Everything you add starts in the same flat grey, so a cube on a grey floor **cannot be seen** (this is a gap, G48). In **Placement** find **Tint**: three number boxes (red, green, blue, each from 0 to 1). Double-click the first one, type `0.2`, press **Enter**; then `0.3` in the second and `0.25` in the third. The floor turns dark green.

> From build 41 new shapes have their own colours and **Play** frames the scene (**[theory]**, from the source's description, not yet clicked). On build 40 the colour steps are needed to see anything; on a newer build you may skip them.

![Tint 0.2, 0.3, 0.25: a dark green floor](lessons-media/lesson0b-floor-coloured.jpg)
*Tint 0.2, 0.3, 0.25: a dark green floor*

> A game whose `game.json` has no `RigidBodies` module shows a **Turn on physics** button in **Components**: click it once, then close the game and open it again. **[theory]** <!-- source: EditorAddUi.cpp:570 -->

## Make a cube that falls

5. **[proven]** **Add a cube.** **+** > **Cube**. The Scene list shows **Cube**. It stands on the floor where the middle of the view looks, 1 metre wide, high and deep.
6. **[proven]** **Make it orange.** In its **Tint** boxes type `1`, `0.55` and `0.1`.

![The orange cube on the green floor](lessons-media/lesson0b-cube-coloured.jpg)
*The orange cube on the green floor*

7. **[proven]** **Lift it.** In **Placement**, double-click the middle box of **Position** (that is **Y**, up), type `3` and press **Enter**. The cube goes 3 metres up. It may leave the picture: it is above what the camera shows. (To look up at it: hold the right mouse button in the view, or press **F** to focus on it. **[theory]**)
8. **[proven]** **Give it a rigid body.** In the Inspector click **Add component** and choose **Rigid body**. New rows appear: **Type**, **Mass** (1.00 kg), **Friction** (0.60) and, a little further down, **Bounce** (0.10). Leave **Type** on **Dynamic**: gravity pulls it. <!-- source: EditorAddUi.cpp:273,393-418 -->

![Add component: Rigid body, Collider (already there), Trigger area, Script, Breakable, Sound](lessons-media/lesson0b-component-menu.jpg)
*Add component: Rigid body, Collider (already there), Trigger area, Script, Breakable, Sound*

![The Rigid body rows: Type Dynamic, Mass, Friction](lessons-media/lesson0b-rigid-body.jpg)
*The Rigid body rows: Type Dynamic, Mass, Friction*

**[proven]** While you are editing, the cube **holds still** in the air, even with a rigid body: that is on purpose, so you can place things high up. <!-- source: docs/EDITOR.md "Play and the editor" -->

9. **[proven]** **Press Play** (the green **Play** button, or the key **F5**). The game takes the whole window. The cube comes down from above, lands on the floor and stops. Press **F2** to come back to the editor: the cube is at 3 again. The game only *plays*, it does not change what you made. <!-- source: EditorShellUi.cpp:1591 -->

![Playing: the cube has fallen onto the floor](lessons-media/lesson0b-cube-landed.jpg)
*Playing: the cube has fallen onto the floor*

In the test run the cube's height went 2.94, 1.98, then 0.00 on the floor, and after **F2** it was 3.00 again.

## A ball that bounces

10. **[proven]** **Add a sphere.** **+** > **Sphere**. Type `0.6`, `0.3`, `0.9` in its **Tint** (purple), and `2`, `4`, `0` in its three **Position** boxes.
11. **[theory]** **Make its outline round.** Further down, under **Collider**, **Shape** says **Box**: a new sphere starts with a box-shaped outline (gap G50). Click the box beside **Shape** and choose **Sphere**.
12. **[proven]** **Add component** > **Rigid body**. Scroll the Inspector down to **Bounce**, double-click it, type `0.8` and press **Enter**. (**Bounce** 0 is a dead thud, 1 a superball.)

![Bounce set to 0.80](lessons-media/lesson0b-bounce.jpg)
*Bounce set to 0.80*

13. **[proven]** **Press Play.** The cube lands; the ball falls beside it, hits the floor and **bounces** several times. Press **F2** to come back. (In the test run, done with the outline still on **Box**, the ball's height went 1.79, 1.90, 0.70, 0.89, 0.17: down, up again, down, a smaller hop, down.)

![Playing: the cube resting, the ball bouncing beside it](lessons-media/lesson0b-ball.jpg)
*Playing: the cube resting, the ball bouncing beside it*

## Make a mistake on purpose, and fix it

The most common mistake is a **Type** left on **Static**.

1. **[proven]** Click **Cube** in the Scene list. In **Rigid body** click the box beside **Type** and choose **Static**. The **Mass** row disappears: a thing that never moves needs no weight.

![Type: Static, Dynamic or Kinematic](lessons-media/lesson0b-type-menu.jpg)
*Type: Static, Dynamic or Kinematic*

2. **[proven]** Press **Play**. The ball falls and bounces, but **no cube comes down**: it hangs in the air at 3 metres, above the picture, for as long as the game runs. Nothing tells you why, because nothing is wrong with the file: a static body is *meant* never to move.

![Playing with Type Static: only the ball; the cube never comes down](lessons-media/lesson0b-static-mistake.jpg)
*Playing with Type Static: only the ball; the cube never comes down*

3. **[proven]** Press **F2**. Click **Cube**, change **Type** back to **Dynamic** and press **Play**: the cube falls and lands.

![Fixed: the cube is back on the floor](lessons-media/lesson0b-fixed.jpg)
*Fixed: the cube is back on the floor*

**[theory]** The opposite happens to the floor: if the Plane gets a rigid body with **Type** **Dynamic**, it falls away with everything on it. When something does not fall, or everything falls, look at **Type** first. If something falls through the floor, look at the **Collider**: with no collider there is nothing for the other thing to touch.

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

- The Node Graph way above (no click of it has been done).
- Step 11 (choosing **Sphere** for the collider's **Shape**), the camera keys in step 7, the floor-falls and no-collider cases, and the **Turn on physics** button.
- Gaps this lesson found, in [the gaps list](../lessons/EDITOR-GAPS.md): G48 (every new shape is the same flat grey), G50 (a new sphere gets a box collider).
