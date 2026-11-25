# Lesson 0b: make a floor, a cube and a ball, and watch physics (no code)

**[theory]** Every step below is **[theory]**: nobody has followed these steps with the mouse yet. A step becomes **[proven]** only after a mouse-driven run did it and its pictures were looked at.
What is checked is the wording: each button and node name comes from the editor's source (the file and line are in a hidden comment after the step, so the next person can look it up).

You will make a floor, a cube that falls and lands on it, and a ball that falls and lands. **No typed code, no terminal.** Time: about 20 minutes.

> [!NOTE]
> An earlier draft of this page told you to use **+ Add** and **+ Add component**. The editor has no such menus today, so that draft was wrong and is gone. The way to make a box or a ball without code *today* is
> the **Node Graph**: a node called **Make a box** and a node called **Make a ball**. Where a step will get better, a box says "Coming soon" and what to do for now.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Physics** | The part of the engine that pulls things down and lets them bump into each other, like in real life. |
| **Body** | One thing the physics looks after: a box, a ball. The editor calls what you make here a *box* or a *ball*; the engine calls both a *body*. |
| **Stays put** | The switch on **Make a box** and **Make a ball**. On: the thing never moves, whatever hits it (a floor, a wall). Off: gravity pulls it and it can be pushed. |
| **Node, wire** | A node is one box on the canvas that does one small thing; a wire joins two of them. [Series 2](lessons-series2-nodes.md) explains them in full. |
| **Shape** | The outline physics uses to know where a thing's surface is. A box made by **Make a box** has a box shape and a ball a sphere shape. You do not pick it: it comes with the node. |

> Coming soon (G41): a body's shape, weight, grip and bounce will be rows in the Inspector that you can change. **For now:** the Inspector only *shows* a body's rows (step 14), and the node gives you the size, the place, the colour and **Stays put**.

## Start

1. **Start the editor** and click **New project**. <!-- source: engine/src/modules/EditorStartUi.cpp:674 -->
2. In the box that opens, type a name in the **Name** field, for example `my_shapes`.
3. Under **Start with**, click **Blank**. <!-- source: EditorStartUi.cpp:718 (the "Start with" band), the tile's name is the kit's title in kits/blank/kit.json -->
4. Click **Make and open**. <!-- source: EditorStartUi.cpp:746 --> The editor opens on your empty project. The Scene list shows only a **Camera**, a **Mood** and the **Lights** (a **Sun** and **Light 1**).

## Open the Node Graph

5. Open the **Node Graph** (its tab, or the **Node Graph** row in the views list) and click **New graph**. <!-- source: EditorViews.cpp:214 "Node Graph", EditorViews.cpp:220 and EditorGraphUi.cpp:742 "New graph" --> You get an empty canvas.
6. **Add a node:** press **Space** (or right-click on the empty canvas). A search box opens: type part of the name, press the arrow keys and **Enter**. <!-- source: EditorGraphUi.cpp:742 (its tip: "Space (or a right click on the canvas) adds a node") --> The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 5 0` is a place: across 0, up 5, along 0).

## The floor

7. **Add** **When the game starts** (it is green: it starts a chain). <!-- source: engine/src/NodeGraph.cpp:62 -->
8. **Add** **Make a box** (section **Make**). <!-- source: engine/src/GameNodes.cpp:464 --> Type **Where** `0 -0.25 0`, **Size** `20 0.5 20`, **Colour** `0.35 0.45 0.35`. Leave **Stays put** on (it is on by default): the floor must never move. <!-- source: GameNodes.cpp:466 -->
9. **Wire it:** drag from the white **>** pin of **When the game starts** to the white **>** pin of **Make a box**. A box that is not joined to a green node never runs: the graph checker says so under the node.

## A cube that falls

10. **Add** another **Make a box**. Type **Where** `0 5 0`, **Size** `1 1 1`, **Colour** `0.8 0.5 0.2`, and **turn Stays put off**. Wire its white **>** pin after the floor's: drag from the floor box's **>** output to this one's **>** input.
11. **Add** **Make a ball** (section **Make**). <!-- source: GameNodes.cpp:468 --> Type **Where** `2 4 0`, **Radius** `0.5`, **Colour** `0.8 0.3 0.3`. **Stays put** is already off for a ball. Wire it after the cube's box.

## Save it and watch

12. Press **Ctrl+S** (or click the floppy-disk **Save** button beside the graph's name). <!-- source: EditorGraphUi.cpp:873 --> The graph goes into your project's `graphs/` folder and the game loads it by itself. The game view shows the grey-green floor, and the orange cube and the red ball have already fallen onto it: **When the game starts** runs again when you change the graph. <!-- source: NodeGraph.cpp:62 tip -->
13. Click **Play** (F5): the game gets the whole window. The cube and the ball fall again from where you put them, hit the floor and stop (the ball may bounce a little). Press **F2** to come back to the editor. <!-- source: EditorShellUi.cpp:1591 --> What you made is unchanged: the game only *plays*.
14. **Look at them in the Scene list.** While the game runs, the list holds entries named like `Body 3 (dynamic)` and `Body 2 (static)`: the number and how each one moves. <!-- source: EditorModule.cpp:911 --> Click one: the Inspector shows its **Physics body** rows: **Moves**, **Centre**, **Half size**, **Velocity**, **Spin**, **Mass**. <!-- source: EditorInspector.cpp:714-729 --> They are only shown, not editable (the Inspector says editing "comes with the physics tools").

> Coming soon (G40): a **View source** button on a selected body, and a **Made by** row (a model has one; a body does not yet). **For now:** the Scene list's body number is the order the graph made them in: floor first, cube second, ball third.

## A ramp or a tilted floor?

15. **Not with these nodes.** **Make a box** has no turn: a box is always flat. A rolling ball needs a slope, and a slope needs a tilted box or a wedge.

> Coming soon (G42, code route done): build b40 and newer can make a wedge, a hull and a capsule and turn any body from a script (`physics.wedge`, `physics.hull`, `physics.capsule`, `rot`). The editor buttons and the node for them come with G44. For now: **Make a box** has no turn; [Lesson 0c](lesson-0c-what-is-a-cube-made-of.md) section 7 makes a real slope with a line of code, and shows the **Level** panel's **Wedge**, which only draws.

## Make a mistake on purpose, and fix it

The most common physics mistake with these nodes is **Stays put** being the wrong way round.

1. Click the **floor's** **Make a box**. Turn **Stays put** **off**. <!-- source: GameNodes.cpp:466 --> The graph changes, so it starts again.
2. Look at the game view: the floor is just another box. It falls, taking the cube with it, and everything drops away out of sight. Nothing says "wrong": the file is fine, the floor simply is not fixed.
3. Turn **Stays put** back **on**. Everything lands again.

The opposite mistake (cube's **Stays put** on) leaves the cube hanging in the air. When something does not fall, or everything falls, look at **Stays put** first.

> Coming soon (G43): collision layers: a picker so that, say, a ball can pass through the cube. **For now:** every box and ball meets every other one; the engine has layers but nothing lets you choose them.

## What you have

A floor that never moves, a cube that falls onto it and a ball that lands: made with the mouse only, from three nodes. The same three things the code lessons make with `physics.box { static = true }`, `physics.box` and `physics.sphere`.

> [!NOTE]
> [Lesson 1](lesson-1-3d-base.md) makes a floor, steps and a character with a few lines of code instead. [Lesson n1](lesson-n1-3d-base-nodes.md) makes the same world with nodes from this page's start.

## Still [theory], and what would change

- Every click above (Node Graph tab, **New graph**, Space, **Ctrl+S**, **Play**, **F2**): wording from the source, not yet clicked.
- Whether the Scene list shows `Body N (...)` while the game runs in the editor's own view, and what the number of the first body is.
- The numbers `0 -0.25 0`, `20 0.5 20` etc. are from Series 2 lesson 1 (a floor 0.4 thick); a floor that thin is checked there, this one is not run.
- **Colour** of a shape is a place with three numbers from 0 to 1: that is in the node's own tip.
