# Series 2, lesson 1: the 3D base with the node editor

**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and
its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),
and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

This is the node-editor twin of [Lesson 1](lesson-1-3d-base.md). **No typed code at all:** the floor, five steps, the mannequin, walking with W A S D,
the walk and idle animations and a camera that follows are all nodes. The game turns the graph into Lua and runs it (you can look: **Show Lua**).

You start from an empty **Blank** project. Time: about 60 minutes (it is a lot of wires, but each one is a single drag). No terminal.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Node** | One box on the canvas that does one small thing. Its name says what. |
| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |
| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number, a place, a yes/no or a thing. |
| **Event** | A green node that starts a chain: *When the game starts*, *Every frame*. |
| **Step** | A blue node that does something: *Make a box*, *Play animation*. |
| **Value** | A grey node that only works something out: *Times*, *Place*, *Length of a place*. |
| **Place** | Three numbers together: across, up, along. *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (here the mannequin, under the name `man`) so later chains can use it. |

## Start

1. **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. In the box that opens, click the **Name** field and type `my_first_3d`.
3. Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. Click **Make and open**. The editor opens on your empty project. The Scene list on the left shows only a sun and a camera.

The editor opens on your empty project. You will not use the Code view in this lesson.

## Build the graph

5. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas. **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them.

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: drag a node near its label.

### The world

The first chain runs once, when the game starts: it makes the floor, the five steps (the **Do it again** node runs its **Each** way five times, and its **Count** says which step it is on, 1 to 5), then loads the mannequin, shows it, and remembers it.

6. **Add When the game starts** (section **When**).
7. **Add Make a box (the floor)** (section **Make**). Type: **Where** `0 -0.2 0`; **Size** `40 0.4 40`; **Colour** `0.35 0.45 0.35`.
8. **Add Do it again** (section **Then**). Type: **Times** `5`.
9. **Add Times (step: up)** (section **Values**). Type: **B** `0.1`.
10. **Add Times (step: height)** (section **Values**). Type: **B** `0.2`.
11. **Add Times (step: forward)** (section **Values**). Type: **B** `0.8`.
12. **Add Take away (step: along)** (section **Values**). Type: **A** `-3`.
13. **Add Place (step: where)** (section **Values**). Type: **Across** `0`.
14. **Add Place (step: size)** (section **Values**). Type: **Across** `3`; **Along** `0.8`.
15. **Add Make a box (a step)** (section **Make**). Type: **Colour** `0.8 0.5 0.2`.
16. **Add Load a model** (section **Models**).
17. **Add Show a model** (section **Models**). Type: **Where** `0 0 3`.
18. **Add Remember** (section **Remember**). Type: **Name** `man`.

Now the wires for **the world**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

19. Drag from the white pin of **When the game starts** to the white pin of **Make a box (the floor)**.
20. Drag from the white pin of **Make a box (the floor)** to the white pin of **Do it again**.
21. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: up)**.
22. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: height)**.
23. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: forward)**.
24. Drag from the **Result** pin of **Times (step: forward)** to the **B** pin of **Take away (step: along)**.
25. Drag from the **Result** pin of **Times (step: up)** to the **Up** pin of **Place (step: where)**.
26. Drag from the **Left** pin of **Take away (step: along)** to the **Along** pin of **Place (step: where)**.
27. Drag from the **Result** pin of **Times (step: height)** to the **Up** pin of **Place (step: size)**.
28. Drag from the white pin of **Do it again** to the white pin of **Make a box (a step)**.
29. Drag from the **Place** pin of **Place (step: where)** to the **Where** pin of **Make a box (a step)**.
30. Drag from the **Place** pin of **Place (step: size)** to the **Size** pin of **Make a box (a step)**.
31. Drag from the white pin of **Do it again** to the white pin of **Load a model**.
32. Drag from the white pin of **Load a model** to the white pin of **Show a model**.
33. Drag from the **Model** pin of **Load a model** to the **Model** pin of **Show a model**.
34. Drag from the white pin of **Show a model** to the white pin of **Remember**.
35. Drag from the **Copy** pin of **Show a model** to the **Value** pin of **Remember**.

### Walking

The second chain runs every frame (about 60 times a second). It asks the keys which way you point, works out the next place the mannequin should stand, and moves it there.

36. **Add Every frame** (section **When**).
37. **Add Remembered (the model)** (section **Remember**). Type: **Name** `man`.
38. **Add Walk direction (W A S D)** (section **Keys**).
39. **Add Times (metres this frame)** (section **Values**). Type: **B** `3`.
40. **Add Times (the step to take)** (section **Values**).
41. **Add Where is the model** (section **Models**).
42. **Add Add** (section **Values**).
43. **Add Move a model** (section **Models**).

Now the wires for **walking**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

44. Drag from the **Seconds** pin of **Every frame** to the **A** pin of **Times (metres this frame)**.
45. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **A** pin of **Times (the step to take)**.
46. Drag from the **Result** pin of **Times (metres this frame)** to the **B** pin of **Times (the step to take)**.
47. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Where is the model**.
48. Drag from the **Where** pin of **Where is the model** to the **A** pin of **Add**.
49. Drag from the **Result** pin of **Times (the step to take)** to the **B** pin of **Add**.
50. Drag from the white pin of **Every frame** to the white pin of **Move a model**.
51. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Move a model**.
52. Drag from the **Sum** pin of **Add** to the **Where** pin of **Move a model**.
53. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Facing** pin of **Move a model**.

### Animation and camera

The same every-frame chain goes on: if you are pointing anywhere (the length of the direction is more than 0.1) play the walk animation, otherwise the idle one, then the camera follows the mannequin.

54. **Add Length of a place** (section **Values**).
55. **Add Is more than** (section **Values**). Type: **B** `0.1`.
56. **Add If** (section **Then**).
57. **Add Play animation (walking)** (section **Models**). Type: **Animation** `Walk_Loop`.
58. **Add Play animation (standing)** (section **Models**). Type: **Animation** `Idle_Loop`.
59. **Add Camera follows** (section **Camera**).

Now the wires for **animation and camera**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

60. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Place** pin of **Length of a place**.
61. Drag from the **Length** pin of **Length of a place** to the **A** pin of **Is more than**.
62. Drag from the white pin of **Move a model** to the white pin of **If**.
63. Drag from the **More?** pin of **Is more than** to the **Is it so?** pin of **If**.
64. Drag from the white pin of **If** to the white pin of **Play animation (walking)**.
65. Drag from the white pin of **If** to the white pin of **Play animation (standing)**.
66. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Play animation (walking)**.
67. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Play animation (standing)**.
68. Drag from the white pin of **Play animation (walking)** to the white pin of **Camera follows**.
69. Drag from the white pin of **Play animation (standing)** to the white pin of **Camera follows**.
70. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Camera follows**.

71. Press **Ctrl+S**. Name the graph `walk`: it is saved as `graphs/walk.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.
72. Press **Play** (**F5**). A green floor, five orange steps and the mannequin appear. Hold **W**: the mannequin walks forward, its legs move, and the camera follows. Let go: it stands still, breathing. **[theory]** for the clicks; the game itself is proven below.

## A real run, on a Blank project

`tools/lessons/check_node_lessons.py` writes this graph with the test, puts it in a Blank project's `graphs/` folder, runs the game headless with **W** held (`tools/check_game`, software graphics) and takes pictures. It fails if the run reports an error or the pictures are the same. Looked at on 2026-11-25:

![frame 100: a green floor, five orange steps at the top right, and the orange-and-purple mannequin large at the left in a mid-stride pose: the camera is still settling behind it](lessons-media/lesson-n1-walk-1.jpg)
*frame 100: a green floor, five orange steps at the top right, and the orange-and-purple mannequin large at the left in a mid-stride pose: the camera is still settling behind it*

![frame 330: the camera has settled behind the mannequin, which walks away from it towards the five steps, mid-stride, on the green floor](lessons-media/lesson-n1-walk-2.jpg)
*frame 330: the camera has settled behind the mannequin, which walks away from it towards the five steps, mid-stride, on the green floor*

![frame 1300, W held in many short presses: the mannequin has walked into the front of the steps; it still stands at floor height and the steps neither stop nor lift it (gap G25)](lessons-media/lesson-n1-walk-3.jpg)
*frame 1300, W held in many short presses: the mannequin has walked into the front of the steps; it still stands at floor height and the steps neither stop nor lift it (gap G25)*

## What each node does, in plain words

The words in the third column are the node's own tooltip in the editor.

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | Runs once when the game starts (and again when you change this graph) | in: none; out: **flow out** |
| **Make a box** (step) | Make | Makes a solid box in the world; give it a place, a size and a colour (each between 0 and 1) | in: **flow in**, **Where**, **Size**, **Colour**, **Stays put**; out: **flow out**, **Box** |
| **Do it again** (flow) | Then | Does the Each way this many times, then goes on Done | in: **flow in**, **Times**; out: **Each**, **Count**, **Done** |
| **Times** (value) | Values | A times B (a place times a number makes it longer) | in: **A**, **B**; out: **Result** |
| **Take away** (value) | Values | A take away B, or the way from one place to another | in: **A**, **B**; out: **Left** |
| **Place** (value) | Values | A place: across, up, along | in: **Across**, **Up**, **Along**; out: **Place** |
| **Load a model** (step) | Models | Reads a model file (a path in the game or an asset name) so it can be shown; makes nothing appear yet | in: **flow in**, **File**; out: **flow out**, **Model** |
| **Show a model** (step) | Models | Puts one copy of a loaded model in the world at a place, turned by Turn degrees | in: **flow in**, **Model**, **Where**, **Turn**; out: **flow out**, **Copy** |
| **Remember** (step) | Remember | Keeps a value under a name until it changes (for each thing on its own) | in: **flow in**, **Name**, **Value**; out: **flow out** |
| **Every frame** (event) | When | Runs once for every picture the game draws (about 60 times a second); Seconds is how long the last one took | in: none; out: **flow out**, **Seconds** |
| **Remembered** (value) | Remember | What was remembered under this name (for this thing), or Else when nothing was | in: **Name**, **Else**; out: **Value** |
| **Walk direction (W A S D)** (value) | Keys | Where the walking keys or the left stick point: a place with across (right is plus) and along (forward is minus), up is 0 | in: none; out: **Direction** |
| **Where is the model** (value) | Models | Where a shown model stands now | in: **Copy**; out: **Where** |
| **Add** (value) | Values | Adds two numbers, or moves a place by another | in: **A**, **B**; out: **Sum** |
| **Move a model** (step) | Models | Puts a shown model at a place and turns it to face a direction (a zero direction keeps the way it faces) | in: **flow in**, **Copy**, **Where**, **Facing**; out: **flow out** |
| **Length of a place** (value) | Values | How long a place's arrow is (0 when it points nowhere) | in: **Place**; out: **Length** |
| **Is more than** (value) | Values | Yes if A is bigger than B | in: **A**, **B**; out: **More?** |
| **If** (flow) | Then | Goes one way if the answer is yes, the other way if not | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Play animation** (step) | Models | Plays an animation of the model by its short name (Idle_Loop, Walk_Loop); asking again for the one already playing does nothing | in: **flow in**, **Copy**, **Animation**, **Again and again**; out: **flow out** |
| **Camera follows** (step) | Camera | Holds the camera behind a shown model, this many metres back and up, looking at it | in: **flow in**, **Copy**, **Back**, **Up**; out: **flow out** |

## The Lua your graph became

Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.

```lua
-- Made from the node graph "Walk": change the graph, not this text.
local me = nil
local remembered = {} -- what this graph remembers, for each thing
local function recall(who, name, otherwise) local m = remembered[who or 0] if m == nil or m[name] == nil then return otherwise end return m[name] end
local function remember(who, name, value) local m = remembered[who or 0] or {} remembered[who or 0] = m m[name] = value end
local function start1() -- When the game starts
  local n2 = node.makeBox(Vec(0, -0.2, 0), Vec(40, 0.4, 40), Vec(0.35, 0.45, 0.35), true) -- Make a box
  for i3 = 1, math.min(1000, math.floor(5)) do -- Do it again
    local n10 = node.makeBox(Vec(0, (i3 * 0.1), (-3 - (i3 * 0.8))), Vec(3, (i3 * 0.2), 0.8), Vec(0.8, 0.5, 0.2), true) -- Make a box
  end
  local n11 = node.loadModel("assets/animations/UAL1_Standard.fbx") -- Load a model
  local n12 = node.showModel(n11, Vec(0, 0, 3), 0) -- Show a model
  remember(me, "man", n12) -- Remember
end
hook.Add("Think", "graph:Walk#14", function(dt) local e14 = { dt = dt } -- Every frame
  node.moveModel(recall(me, "man", 0), (node.modelPosition(recall(me, "man", 0)) + (node.walkDirection() * (e14.dt * 3))), node.walkDirection()) -- Move a model
  if (node.length(node.walkDirection()) > 0.1) then -- If
    node.playClip(recall(me, "man", 0), "Walk_Loop", true) -- Play animation
    node.cameraBehind(recall(me, "man", 0), 4, 2) -- Camera follows
  else
    node.playClip(recall(me, "man", 0), "Idle_Loop", true) -- Play animation
    node.cameraBehind(recall(me, "man", 0), 4, 2) -- Camera follows
  end
end)
start1()
```

How to read it:

- `start1()` is the first chain (**When the game starts**). `node.makeBox(...)` is **Make a box**: place, size, colour, and whether it stays put.
- `for i3 = 1, ... do ... end` is **Do it again**: `i3` is its **Count**. Each step's height is `i3 * 0.2`, how far up it sits `i3 * 0.1`, how far along `-3 - (i3 * 0.8)`: the same numbers as Lesson 1's typed `for` loop.
- `remember(me, "man", n12)` is **Remember**; `recall(me, "man", 0)` is **Remembered** (the `0` is its *Else*, used before anything was remembered).
- `hook.Add("Think", ..., function(dt) ... end)` is **Every frame**; `dt` is its **Seconds**.
- `node.walkDirection()` is **Walk direction (W A S D)**; `node.moveModel(...)` is **Move a model**; `node.playClip(..., "Walk_Loop", true)` is **Play animation**; `node.cameraBehind(...)` is **Camera follows**.
- The `-- Make a box`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Move a model**: **Alt+click** it (or right-click it).
2. The 5 nodes that used to hang on it (**Move a model**, **If**, both **Play animation** nodes and **Camera follows**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: you can still see the world, but **W** does nothing and the mannequin never moves.
3. Drag a wire from **Every frame** to **Move a model** again. The bulbs go out.

**Mistake 2: words in a number box.**

1. Click the box next to **B** on the **Times** node labelled *metres this frame* and type `fast` instead of `3`.
2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right ("1 error"), say:

   ```
   error G004: "fast" is not a number (B)
   ```

   In plain words: *B wants a number, and `fast` is words.* Click the problem to jump to the node.
3. Type `3` again. The red goes away.

**Mistake 3: a wire that does not fit.**

1. Drag from the **More?** pin of **Is more than** (a yes/no) to the **Where** pin of **Move a model** (a place).
2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a place slot.
   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.

## What you have

A Blank project with one graph, `graphs/walk.graph.json`: a floor, five steps, a mannequin that walks, animates and is followed by the camera, with no typed code. **[theory]** for the clicks, proven for the graph.

## What is not there yet (so you are not surprised)

- **The mannequin does not climb the steps or stop at them** (the last picture above shows it standing in them). **Move a model** puts it where you say; nothing gives it a body that the boxes can stop, and there is no node for jumping or gravity. Lesson 1 (typed) steers an invisible ball for that reason. Gap G25 in [the gaps list](../lessons/EDITOR-GAPS.md).
- **Remember instead of a variable.** A graph variable would be neater, but the Node Graph tab can not create variables yet (gap G20), so this lesson uses **Remember** / **Remembered**.
- **2D is not covered:** no `twod` or `ui` nodes yet. [Lesson 2](lesson-n2-top-down-nodes.md) shows how far the nodes get towards a dungeon game, in 3D seen from above.
