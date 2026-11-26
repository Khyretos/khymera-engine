# Series 2, lesson 1: the 3D base with the node editor

**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the build 49 editor. The graph was named **walk** and saved as `graphs/walk.graph.json`, matching this page (23 of 23 nodes, 32 of 32 wires, no wrong values); the graph panel said **No problems** and **Problems** showed 0 errors and 0 warnings before and after Play; the camera stayed behind the mannequin; the pictures were looked at. **[proven]** too, on 2026-11-26 in the batch 59 download: the same steps again (23 of 23 nodes, 32 of 32 wires) and then the three mistakes on purpose, with the results written below. **[theory]**: a pin fading while you drag, and the message for a file changed by hand.
What is also proven, without the mouse, is the graph itself: a test builds it with the editor's own node library <!-- tests/test_node_lesson.cpp -->,
and a test script <!-- tools/lessons/check_node_lessons.py --> runs it in a real Blank project (see "A real run" below). Every node name, pin and message on this page comes from that.

**Needs build b49 or newer** (a graph can be named, and the search puts an exact name first).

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
| **Place** | Three numbers together: across, up, along (a 2D game uses the first two). *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (the hero, a list of coins) so later chains can use it. |

## Start

1. **[proven]** **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. **[proven]** In the box that opens, click the **Name** field and type `my_first_3d`.
3. **[proven]** Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. **[proven]** Click **Make and open**. The editor opens on your empty project, with the game view in the middle. The Scene list on the left shows your project's name and, under it, a **Camera** (a **Sun** appears under **Lights** once there is something to light).

The editor opens on your empty project. You will not use the Code view in this lesson.

## Build the graph

5. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas.
6. **Name the graph.** In the **Inspector** on the right, click the box beside **Name** (it says `New graph`), press **Ctrl+A**, type `walk` and press **Enter**. The name shows above the facts, and Save will use it for the file. (The **Name** box shows while no single node is picked: click an empty spot of the canvas if it is gone.)

Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: remember where you put each one. If the nodes do not fit, move the canvas by dragging with the right mouse button (**[proven]** in lesson n2). For a wire too long to see both of its ends, roll the wheel out one step, drag the wire, and roll back (**[proven]** in lesson n2). Roll the mouse wheel to zoom, but keep the number above the canvas at **57%** or more while you type and wire: below that the nodes hide their pin names and value boxes, and nothing says so (**[proven]** at 50%, gap G95). Zoomed too far? Roll the wheel the other way and they come back. You can also click a node and type its values in the **Inspector** on the right (bring it back with its button at the top right if you hid it) (**[theory]**).

### The world

The first chain runs once, when the game starts: it makes the floor, the five steps (the **Do it again** node runs its **Each** way five times, and its **Count** says which step it is on, 1 to 5), then loads the mannequin, shows it, and remembers it.

7. **Add When the game starts** (section **When**).
8. **Add Make a box (the floor)** (section **Make**). Type: **Where** `0 -0.2 0`; **Size** `40 0.4 40`; **Colour** `0.35 0.45 0.35`.
9. **Add Do it again** (section **Then**). Type: **Times** `5`.
10. **Add Times (step: up)** (section **Values**). Type: **B** `0.1`.
11. **Add Times (step: height)** (section **Values**). Type: **B** `0.2`.
12. **Add Times (step: forward)** (section **Values**). Type: **B** `0.8`.
13. **Add Take away (step: along)** (section **Values**). Type: **A** `-3`.
14. **Add Place (step: where)** (section **Values**). Type: **Across** `0`.
15. **Add Place (step: size)** (section **Values**). Type: **Across** `3`; **Along** `0.8`.
16. **Add Make a box (a step)** (section **Make**). Type: **Colour** `0.8 0.5 0.2`.
17. **Add Load a model** (section **Models**).
18. **Add Show a model** (section **Models**). Type: **Where** `0 0 3`.
19. **Add Remember** (section **Remember**). Type: **Name** `man`.

Now the wires for **the world**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

20. Drag from the white pin of **When the game starts** to the white pin of **Make a box (the floor)**.
21. Drag from the white pin of **Make a box (the floor)** to the white pin of **Do it again**.
22. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: up)**.
23. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: height)**.
24. Drag from the **Count** pin of **Do it again** to the **A** pin of **Times (step: forward)**.
25. Drag from the **Result** pin of **Times (step: forward)** to the **B** pin of **Take away (step: along)**.
26. Drag from the **Result** pin of **Times (step: up)** to the **Up** pin of **Place (step: where)**.
27. Drag from the **Left** pin of **Take away (step: along)** to the **Along** pin of **Place (step: where)**.
28. Drag from the **Result** pin of **Times (step: height)** to the **Up** pin of **Place (step: size)**.
29. Drag from the white **Each** pin of **Do it again** to the white pin of **Make a box (a step)**.
30. Drag from the **Place** pin of **Place (step: where)** to the **Where** pin of **Make a box (a step)**.
31. Drag from the **Place** pin of **Place (step: size)** to the **Size** pin of **Make a box (a step)**.
32. Drag from the white **Done** pin of **Do it again** to the white pin of **Load a model**.
33. Drag from the white pin of **Load a model** to the white pin of **Show a model**.
34. Drag from the **Model** pin of **Load a model** to the **Model** pin of **Show a model**.
35. Drag from the white pin of **Show a model** to the white pin of **Remember**.
36. Drag from the **Copy** pin of **Show a model** to the **Value** pin of **Remember**.

### Walking

The second chain runs every frame (about 60 times a second). **Walk a model on the ground** does the whole walk: you give it the mannequin, the way the keys point, a speed and the time the last frame took, and it stands the mannequin on the floor, stops it at walls and lifts it up steps (as high as half a metre).

37. **Add Every frame** (section **When**).
38. **Add Remembered (the model)** (section **Remember**). Type: **Name** `man`.
39. **Add Walk direction (W A S D)** (section **Keys**).
40. **Add Walk a model on the ground (the mannequin)** (section **Models**). Type: **Speed** `3`.

Now the wires for **walking**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

41. Drag from the white pin of **Every frame** to the white pin of **Walk a model on the ground (the mannequin)**.
42. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Walk a model on the ground (the mannequin)**.
43. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Direction** pin of **Walk a model on the ground (the mannequin)**.
44. Drag from the **Seconds** pin of **Every frame** to the **Seconds** pin of **Walk a model on the ground (the mannequin)**.

### Animation and camera

The same every-frame chain goes on: if you are pointing anywhere (the length of the direction is more than 0.1) play the walk animation, otherwise the idle one, then the camera follows the mannequin.

45. **Add Length of a place** (section **Values**).
46. **Add Is more than** (section **Values**). Type: **B** `0.1`.
47. **Add If** (section **Then**).
48. **Add Play animation (walking)** (section **Models**). Type: **Animation** `Walk_Loop`.
49. **Add Play animation (standing)** (section **Models**). Type: **Animation** `Idle_Loop`.
50. **Add Camera follows** (section **Camera**).

Now the wires for **animation and camera**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.

51. Drag from the **Direction** pin of **Walk direction (W A S D)** to the **Place** pin of **Length of a place**.
52. Drag from the **Length** pin of **Length of a place** to the **A** pin of **Is more than**.
53. Drag from the white pin of **Walk a model on the ground (the mannequin)** to the white pin of **If**.
54. Drag from the **More?** pin of **Is more than** to the **Is it so?** pin of **If**.
55. Drag from the white **Yes** pin of **If** to the white pin of **Play animation (walking)**.
56. Drag from the white **No** pin of **If** to the white pin of **Play animation (standing)**.
57. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Play animation (walking)**.
58. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Play animation (standing)**.
59. Drag from the white pin of **Play animation (walking)** to the white pin of **Camera follows**.
60. Drag from the white pin of **Play animation (standing)** to the white pin of **Camera follows**.
61. Drag from the **Value** pin of **Remembered (the model)** to the **Copy** pin of **Camera follows**.

62. Press **Ctrl+S**. The graph is saved as `graphs/walk.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)).
63. Press **Play** (**F5**). If the game's title menu shows, choose **Play** on it (or press **Enter**). The game gets the whole window: the green floor and the mannequin. You may not see the steps at first. Hold **W**: the mannequin walks off towards the steps, its legs moving; **A**, **S** and **D** walk the other ways. Let go: it stands still, breathing. The camera follows behind it. **F2** brings the editor back.

## What it looked like (the click-through)

![The Name box in the Inspector after Enter: the graph is called walk](lessons-media/lesson-n1-b49-named.jpg)
*The Name box in the Inspector after Enter: the graph is called walk*

![The finished graph after Ctrl+S: No problems; the status line at the bottom names the saved file](lessons-media/lesson-n1-b49-graph.jpg)
*The finished graph after Ctrl+S: No problems; the status line at the bottom names the saved file*

![Play: the mannequin on the green floor, before any key; the steps are not in view yet](lessons-media/lesson-n1-b49-play-start.jpg)
*Play: the mannequin on the green floor, before any key; the steps are not in view yet*

![After W for a second: the steps come into view ahead, the camera behind the mannequin](lessons-media/lesson-n1-b49-play-walk.jpg)
*After W for a second: the steps come into view ahead, the camera behind the mannequin*

![After more W: the mannequin on the orange steps](lessons-media/lesson-n1-b49-play-steps.jpg)
*After more W: the mannequin on the orange steps*

![After D: the mannequin beside the steps, the camera behind it](lessons-media/lesson-n1-b49-play-side.jpg)
*After D: the mannequin beside the steps, the camera behind it*

## A real run, on a Blank project

A test script <!-- tools/lessons/check_node_lessons.py --> writes this graph, puts it in a Blank project's `graphs/` folder, runs the game headless (software graphics) <!-- tools/check_game --> with an input tape that holds **W** for a number of *game frames* (the game runs 1/60 s a frame, so a busy computer can not change what happens) and takes pictures. It fails if the run reports an error or the first and last pictures are the same. Looked at on 2026-11-25 (build 49):

![frame 60 (W held since frame 30): the orange-and-purple mannequin walks across the green floor towards the five orange steps, the camera close behind it](lessons-media/lesson-n1-walk-1.jpg)
*frame 60 (W held since frame 30): the orange-and-purple mannequin walks across the green floor towards the five orange steps, the camera close behind it*

![frame 200: the mannequin is on the steps, part of the way up, the camera following behind and above](lessons-media/lesson-n1-walk-2.jpg)
*frame 200: the mannequin is on the steps, part of the way up, the camera following behind and above*

![frame 330 (W let go at frame 226): the mannequin stands on the top step, feet on the step top: the steps lifted it up](lessons-media/lesson-n1-walk-3.jpg)
*frame 330 (W let go at frame 226): the mannequin stands on the top step, feet on the step top: the steps lifted it up*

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
| **Walk a model on the ground** (step) | Models | A character controller made of rays: the model stands on the floor, is stopped by walls, slides along them and climbs steps up to half a metre; give it a direction (Walk direction), a speed in metres a second and Seconds | in: **flow in**, **Copy**, **Direction**, **Speed**, **Seconds**; out: **flow out** |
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
  node.walkModel(recall(me, "man", 0), node.walkDirection(), 3, e14.dt) -- Walk a model on the ground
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
- `node.walkDirection()` is **Walk direction (W A S D)**; `node.walkModel(model, direction, 3, dt)` is **Walk a model on the ground** (the `3` is its **Speed**); `node.playClip(..., "Walk_Loop", true)` is **Play animation**; `node.cameraBehind(...)` is **Camera follows**.
- The `-- Make a box`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every frame** and **Walk a model on the ground**: **Alt+click** it (or right-click it).
2. The 5 nodes that used to hang on it (**Walk a model on the ground**, **If**, both **Play animation** nodes and **Camera follows**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Save with **Ctrl+S** (the game runs the graph as it is saved), then press **Play**: you see the floor and the steps from a camera that stays where it is (the mannequin may be out of view), and **W** does nothing.
3. Drag a wire from **Every frame** to **Walk a model on the ground** again. The bulbs go out. Save with **Ctrl+S** again.

**Mistake 2: words in a number box.**

1. Click the box next to **Speed** on **Walk a model on the ground** and type `fast` instead of `3`.
2. Press **Enter**. The box does not take it: a red line under the box says **Not a number: A number (3, 0.5, -2).** and the graph stays as it was.

   In plain words: *Speed wants a number, and `fast` is words.*
3. Press **Esc** to close the box. The old number is still there.

   A graph file changed by hand could still hold such a value; then the list under the canvas says (as the test checked):

   ```
   error G004: "fast" is not a number (Speed)
   ```

**Mistake 3: a wire that does not fit.**

1. Drag from the **More?** pin of **Is more than** (a yes/no) to the **Direction** pin of **Walk a model on the ground** (a place).
2. The wire does not stay, and the line at the bottom of the window says **Those two pins don't fit together**. (While you drag, a pin that cannot take it fades **[theory]**.) The editor does not let a yes/no into a place slot.
   (The test checked it too: the connection is refused.) Nothing needs fixing.

## What you have

A Blank project with one graph, `graphs/walk.graph.json`: a floor, five steps, a mannequin that walks, climbs the steps, animates and is followed by the camera, with no typed code. Built by mouse on build 49.

## What is not there yet (so you are not surprised)

- **No jumping, no gravity you can steer.** The mannequin climbs steps up to half a metre and stops at walls, but there is no jump node for a 3D model.
- **Remember instead of a variable.** The Node Graph tab's inspector can now make variables (nodes bundle 2), but this lesson keeps **Remember** / **Remembered**: one name, no setting up.
- **2D** is partly there (sprites, bodies, 2D camera), but not the dungeon: [Lesson 2](lesson-n2-top-down-nodes.md) shows how far the nodes get towards a dungeon game, in 3D seen from above.
