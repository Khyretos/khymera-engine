# Lesson 0b: make a cube and a ball, and give them physics (no code)

**[theory]** Nobody has followed these steps in the editor yet. They were written from what the editor thread described (the **+ Add** and **+ Add component** menus) and from Lesson 1's real first steps;
every menu word below is checked against the real editor at the first click-through, and the page changes where it differs. A step becomes **[proven]** only after a mouse-driven run did it and its pictures were looked at.

You will make a floor, a cube that falls and lands on it, and a ball that rolls down a tilted floor. **No code, no terminal.** Time: about 15 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Shape** | A plain 3D object the editor can make for you: a **cube**, a **sphere** (a ball) or a **plane** (a flat square). |
| **Physics** | The part of the engine that pulls things down and lets them bump into each other, like in real life. |
| **Rigid body** | A label you stick on a shape that says: *the physics should look after this one.* Gravity pulls it and it can be pushed. A shape with no rigid body just hangs in the air and nothing happens to it. |
| **Static** | A rigid body that **never moves**, whatever hits it. This is what a floor is. |
| **Collision shape** | The invisible outline physics uses to know where the object's surface is. **Without it, nothing can touch the object**: other things go straight through it. |
| **Component** | One thing you add to a shape to give it a power: a rigid body is a component, a collision shape is another. |

## Start

1. **Start the editor** and click **New project**. In the box type a name, for example `my_shapes`, and under **Start with** click **Blank**. Click **Make and open**. The editor opens on your empty project: the Scene list shows only a **Camera**, a **Mood** and the **Lights** (a **Sun** and **Light 1**).

## Make the floor

2. **Add a plane.** Click **+ Add** and, in the menu that opens, choose **Plane**. A flat square appears in the game view and in the Scene list.
3. **Give it a rigid body, and make it static.** With the plane picked (click it in the Scene list), click **+ Add component** and choose **Rigid body**. In the box that appears, change its type to **Static**: the floor must never move.
4. **Give it a collision shape.** Click **+ Add component** again and choose **Collision shape**. Pick **Box**. The plane can now be touched.

## Make a cube that falls

5. **Add a cube.** Click **+ Add** and choose **Cube**. It appears in the middle, half sunk into the floor.
6. **Lift it up.** With the cube picked, click the **move tool** (the arrows icon at the top of the game view) and drag the green arrow up, or type a bigger number in the **up** box of the cube's **Position** in the Inspector. Put it about 5 metres up.
7. **Give it a rigid body.** **+ Add component** > **Rigid body**. Leave its type as it is (the normal kind: gravity pulls it).
8. **Give it a collision shape.** **+ Add component** > **Collision shape** > **Box**.
9. **Press Play** (the green triangle at the top). The cube falls, hits the floor and stops there. Press **F2** to come back to the editor. The cube is back where you put it: the game only *plays*, it does not change what you made.

## A ball that rolls

10. **Add a sphere.** **+ Add** > **Sphere**. Lift it about 3 metres up and over to one side with the move tool.
11. **Give it a rigid body and a collision shape.** **+ Add component** > **Rigid body**, then **+ Add component** > **Collision shape** > **Sphere**.
12. **Tilt the floor.** Pick the plane and click the **rotate tool** (the curved arrows icon). Turn the plane a little, about 15 degrees. (Or type 15 in the **rotation** box of the plane's Inspector.) The floor is static, so it stays tilted.
13. **Press Play.** The ball lands on the tilted floor and **rolls down** it. A cube on a tilted floor slides and tips instead: try it.

## Make a mistake on purpose, and fix it

The most common mistake with physics is forgetting the **collision shape**.

1. Pick the cube. In the Inspector find its **Collision shape** and take it off (the small **x** or bin beside it).
2. Press **Play**. The cube still falls (it has a rigid body) but **goes straight through the floor** and keeps falling until it is out of sight. Nothing tells you why: there is no message, because nothing is wrong with the file. The cube simply has no outline for the floor to touch.
3. Press **F2**. Click **+ Add component** > **Collision shape** > **Box** on the cube again. Press **Play**: it lands on the floor.

The same happens if the *floor* has no collision shape: the cube falls through it. When something falls through, look first at **both** shapes' collision shapes.

## What you have

A floor that never moves, a cube that falls onto it and a ball that rolls down it, made with the mouse only. Everything you did is a rigid body and a collision shape on a shape: the same two things the code lessons make with `physics.box { static = true }` and friends.

> [!NOTE]
> [Lesson 1](lesson-1-3d-base.md) makes a floor, steps and a character with a few lines of code instead. You can make shapes without any code, as here; the code way is for when you want a whole level built by a loop.

## What is not there yet (so you are not surprised)

- The menu words **+ Add** and **+ Add component**, and the positions of the move and rotate tools, are from a description of work in progress: the first click-through confirms or corrects them.
- Nothing here changes how a shape *looks* (its colour): that is a later lesson.
