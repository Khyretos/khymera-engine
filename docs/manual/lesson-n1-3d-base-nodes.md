# Series 2, lesson 1: the 3D base with the node editor

**[theory]** Nobody has followed these steps in the editor yet. Every step becomes **[proven]** only after a mouse-driven run did it and
its pictures were looked at. The node names, pin names, boxes and the messages below are not guesses: a test builds this graph with the
editor's own node library (`tests/test_node_lesson.cpp`), and this page is written from what the test saw.

This is the node-editor twin of [Lesson 1](lesson-1-3d-base.md). **Read this first, so you are not surprised:** the editor's boxes can not
yet make everything Lesson 1 makes. The floor, the steps and the mannequin, and walking with the keys, still need the typed lines of
Lesson 1. What the node editor *can* do today is wire **events, scores, words and decisions**, so this lesson builds the world the Lesson 1
way, then adds a small **clock** made only of nodes, and ends with the exact list of boxes missing for walking (see the end).

You start from an empty **Blank** project. Time: about 40 minutes. No terminal.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Node** | One box on the canvas that does one small thing. Its name says what. |
| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |
| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number or words. |
| **Event** | A green node that starts a chain: *when the game starts*, *every few seconds*. |
| **Step** | A blue node that does something: *Say*, *Add points*. |
| **Value** | A grey node that only works something out: *Score*, *Join words*, *Is more than*. |
| **Graph** | The whole picture of nodes and wires. The game turns it into Lua and runs that. |

## Start and build the world (the same as Lesson 1)

1. **Start the editor** and look at the launcher (the page called Kreative Kompas). Click **New project**.
2. In the box that opens, click the **Name** field and type `my_first_3d`.
3. Under **Start with**, click **Blank**. (Blank means no character and no world: exactly what we want.)
4. Click **Make and open**. The editor opens on your empty project. The Scene list on the left shows only a sun and a camera.
5. **Open the script.** Click the `</>` icon at the left edge (the Code view), find `scripts` in the file list and double-click
   **main.lua**. It holds a few comment lines and a `hook.Add("Init"...)` that prints a hello.


6. **Make the floor.** Delete everything in the file (click in the text, press **Ctrl+A**, press **Delete**) and type:

   ```lua
   -- The floor: a wide, flat, solid box.
   physics.box { pos = Vec(0, -0.2, 0), size = Vec(40, 0.4, 40), static = true, color = Vec(0.35, 0.45, 0.35) }
   ```

   - `physics.box` makes a box that things bump into.
   - `pos = Vec(0, -0.2, 0)` is where its middle is: nothing left or right, a little below zero, nothing forward or back.
   - `size = Vec(40, 0.4, 40)` is how big: 40 wide, 0.4 tall, 40 deep. Wide and thin: a floor.
   - `static = true` means it never moves (a floor must not fall).
   - `color = Vec(...)` is its colour as red, green and blue between 0 and 1: a soft green.
   Press **Ctrl+S** to save. The game reloads by itself; the game view shows a green floor.

7. **Make the steps.** Press **Enter** twice at the end and type:

   ```lua
   -- Five steps up, each a little taller than the one before.
   for i = 1, 5 do
     physics.box { pos = Vec(0, i * 0.1, -3 - i * 0.8), size = Vec(3, i * 0.2, 0.8), static = true, color = Vec(0.8, 0.5, 0.2) }
   end
   ```

   - `for i = 1, 5 do ... end` means "do what is between these words five times, with `i` counting 1, 2, 3, 4, 5".
   - Each box is `i * 0.2` tall (0.2, 0.4, 0.6, ...) and sits so its bottom touches the floor: its middle is half its height up, `i * 0.1`.
   - `-3 - i * 0.8` puts each step a little further forward (negative is forward), so they form a staircase.
   Save with **Ctrl+S**: orange steps appear.


8. **Put the mannequin in.** Press **Enter** twice and type:

   ```lua
   -- The character: the mannequin and its animations.
   local model = models.load("assets/animations/UAL1_Standard.fbx")
   local clips = {}
   for _, full in ipairs(models.clips(model)) do clips[full:match("[^|]+$")] = full end
   local man = models.spawn(model, { pos = Vec(0, 0, 3) })
   ```

   - `models.load(...)` reads the mannequin file (it comes with the engine).
   - `local clips = {}` makes an empty list we fill next. A **clip** is one animation: standing, walking, jumping.
   - The `for` line gives every clip a short name: the file calls one `Armature|Walk_Loop`, we want to say just `Walk_Loop`.
   - `models.spawn(model, ...)` puts one mannequin into the world, three metres back from the middle.
   Save. The mannequin stands on the floor, but it does not move yet.

> [!NOTE]
> These typed lines make the floor, the steps and the mannequin because **no node makes a box or loads a model yet** (gap G22 in [the gaps list](../lessons/EDITOR-GAPS.md)).
> For walking with W A S D, do Lesson 1 step 9 after this lesson: the graph below and that script run side by side.

## Make the clock with nodes

The graph is called **Clock**. It says a line when the game starts, then every 2 seconds adds a point, says the score, and, once the score
is more than 4, says one more line. Ten nodes and nine wires.

9. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Look at the picker at its top left and pick **New graph**: an empty canvas. **[theory]**: the exact icon and picker words are what [the editor's guide](../EDITOR.md) says; the first click-through confirms them.

Add each node the same way: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was.

10. **Add the node called When the game starts** (it is in the **When** section; the search finds it by name). 
11. **Add the node called Say** (it is in the **Show** section; the search finds it by name). 
   Click the box next to **Words** and type `The clock is ticking`.
12. **Add the node called Every few seconds** (it is in the **When** section; the search finds it by name). 
   Click the box next to **Seconds** and type `2`.
13. **Add the node called Add points** (it is in the **Score** section; the search finds it by name). 
14. **Add the node called Say** (it is in the **Show** section; the search finds it by name). 
15. **Add the node called Join words** (it is in the **Values** section; the search finds it by name). 
   Click the box next to **A** and type `Ticks: `.
16. **Add the node called Score** (it is in the **Score** section; the search finds it by name). 
17. **Add the node called If** (it is in the **Then** section; the search finds it by name). 
18. **Add the node called Is more than** (it is in the **Values** section; the search finds it by name). 
   Click the box next to **B** and type `4`.
19. **Add the node called Say** (it is in the **Show** section; the search finds it by name). 
   Click the box next to **Words** and type `More than four ticks!`.

There are ten nodes now. **Drag them** into the order below, so the wires will not cross (drag a node by its title).

### Wire them

Drag from a pin to another pin to make a wire. A pin that cannot take the wire fades while you drag; that is the editor saying *no*.

20. Drag from the white pin of **When the game starts** to the white pin of **Say (the first one)**.
21. Drag from the white pin of **Every few seconds** to the white pin of **Add points**.
22. Drag from the white pin of **Add points** to the white pin of **Say (the second one)**.
23. Drag from the **Score** pin of **Score** to the **B** pin of **Join words**.
24. Drag from the **Words** pin of **Join words** to the **Words** pin of **Say (the second one)**.
25. Drag from the white pin of **Say (the second one)** to the white pin of **If**.
26. Drag from the **Score** pin of **Score** to the **A** pin of **Is more than**.
27. Drag from the **More?** pin of **Is more than** to the **Is it so?** pin of **If**.
28. Drag from the white pin of **If** to the white pin of **Say (the third one)**.

29. Press **Ctrl+S** to save the graph. **[theory]**: the editor writes a `.graph.json` file; how a saved graph joins the running game
   is one of the questions the first click-through must answer (gap G23 in [the gaps list](../lessons/EDITOR-GAPS.md)).
30. Press **Play** (**F5**). The screen says *The clock is ticking*; every 2 seconds it says *Ticks: 1*, *Ticks: 2* and so on; from *Ticks: 5* on it also says *More than four ticks!*. **[theory]**

## What each node does, in plain words

| Node | Section | What it does | Pins (what you see on it) |
|---|---|---|---|
| **When the game starts** (event) | When | The start of a chain. Whatever is wired after it happens once, when the game starts (and again each time you change the graph). | in: none; out: **flow out** |
| **Say** (step) | Show | Puts words on the screen. The **Words** box is what it says; wire another node in to say something that changes. | in: **flow in**, **Words**; out: **flow out** |
| **Every few seconds** (event) | When | The start of another chain. It runs again and again, as many seconds apart as the **Seconds** box says. | in: **Seconds**; out: **flow out** |
| **Add points** (step) | Score | Adds to the score. **Points** is how many (a minus number takes away). It also hands the new score out, which we do not use. | in: **flow in**, **Points**; out: **flow out**, **Score** |
| **Join words** (value) | Values | Sticks two bits of words together: `Ticks: ` and the score 3 make `Ticks: 3`. | in: **A**, **B**; out: **Words** |
| **Score** (value) | Score | Hands out the score right now. It has no white flow pin: it is a *value*, worked out where it is used. | in: none; out: **Score** |
| **If** (flow) | Then | A fork. If the answer wired into **Is it so?** is yes, the chain goes on out of **Yes**; if not, out of **No**. | in: **flow in**, **Is it so?**; out: **Yes**, **No** |
| **Is more than** (value) | Values | Answers yes when **A** is bigger than **B**. | in: **A**, **B**; out: **More?** |

## The Lua your graph became

Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.

```lua
-- Made from the node graph "Clock": change the graph, not this text.
local me = nil
local function start1() -- When the game starts
  play.say("The clock is ticking") -- Say
end
timer.Create("graph:clock#3", math.max(0.1, 2), 0, function() -- Every few seconds
  local n4 = play.addScore(1) -- Add points
  play.say(("Ticks: " .. tostring(play.score()))) -- Say
  if (play.score() > 4) then -- If
    play.say("More than four ticks!") -- Say
  else
  end
end)
start1()
```

How to read it:

- `-- When the game starts` and the lines under it are the first chain. `start1()` at the end runs it once.
- `timer.Create(..., 2, 0, function() ... end)` is **Every few seconds**: the **2** is your *Seconds* box; the `0` means *again and again*.
- `play.addScore(1)` is **Add points**, `play.say(...)` is **Say**, `play.score()` is **Score**, `..` sticks words together (that is **Join words**).
- `if (play.score() > 4) then ... end` is **If** with **Is more than** wired in.
- The `-- Say`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.

## Make a mistake on purpose, and fix it

The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.

**Mistake 1: a missing wire.**

1. Take off the wire between **Every few seconds** and **Add points**: **Alt+click** it (or right-click it).
2. The four nodes that used to hang on it (**Add points**, both later **Say** nodes and **If**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:

   ```
   hint G003: Not connected to a "When" yet, so it never runs
   ```

   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: the clock does not count, because nothing starts that chain.
3. Drag a wire from **Every few seconds** to **Add points** again. The bulbs go out.

**Mistake 2: words in a number box.**

1. Click the box next to **Points** on **Add points** and type `lots` instead of `1`.
2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right ("1 error"), say:

   ```
   error G004: "lots" is not a number (Points)
   ```

   In plain words: *Points wants a number, and `lots` is words.* Click the problem to jump to the node.
3. Type `1` again. The red goes away.

**Mistake 3: a wire that does not fit.**

1. Drag from the **More?** pin of **Is more than** (a yes/no) to the **Points** pin of **Add points** (a number).
2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a number slot.
   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.

## What you have

A world typed from Lesson 1, and a graph of ten nodes that counts and speaks. **[theory]** until a click-through.

## What is not there yet: walking with nodes, and the boxes it needs

Checked in the code on 2026-11-25 (`engine/src/NodeGraph.cpp`, `engine/src/PlayScript.cpp`): the editor's nodes are the built-in ones used above plus
the `play.*` functions and six events. Nothing in it reads a key, moves a body that is not a *play thing*, makes a box, loads a model, plays an animation
or moves the camera. For Lesson 1's mannequin, these boxes would have to exist (**none does today**, none is invented here):

| Lesson 1 does | Lua it uses | The box that is missing |
|---|---|---|
| Makes the floor and the steps | `physics.box` | **Make a box** (place, size, solid, colour) |
| Puts the mannequin in | `models.load`, `models.spawn` | **Load a model**, **Put a model in the world** |
| Reads W A S D and Space | `input.held`, `input.pressed` | **Is key held**, **When a key is pressed** |
| Runs every frame | `hook.Add("Tick", ...)` | an event **Every frame** (the nearest today is **Every few seconds**, at least 0.1 seconds) |
| Moves the body, jumps | `physics` body speed | **Set speed**, **Is standing on something** |
| Plays Walk, Idle, Jump | `models.play` | **Play an animation** |
| Camera follows | `camera.*` | **Camera follow** |

The `play` nodes **Push**, **Put at**, **Facing**, **Where is** move *things made with Bring out* from the sandbox's palette (people, crates, barrels). Those blocks
use art packs that a Blank project does not have, and the mannequin of Lesson 1 is not one of them. Whether a graph can be joined to a thing the editor
places is gap G23. The missing boxes are gap G20 and G22 in [the gaps list](../lessons/EDITOR-GAPS.md); the series 2 plan is [lessons-series2-nodes.md](lessons-series2-nodes.md).
