# Series 2: the same games with the node editor (draft)

**[theory]** This is a draft and a gap list, not a lesson. Nothing here has been clicked. It was written on 2026-11-25 after reading
the node editor's code (`engine/src/NodeGraph.cpp`, `engine/src/PlayScript.cpp`, [EDITOR.md](../EDITOR.md) "The node graph view") to
find out what the editor can make *today*. The short answer: **not these games yet**. Below is what it can do, what each game needs,
what is missing, and the plan for the lessons once it is not.

Series 1 ([lesson 1](lesson-1-3d-base.md), [2](lesson-2-top-down.md), [3](lesson-3-isometric.md), [4](lesson-4-side-scroller.md))
teaches the same games by typing Lua. Series 2 is for people who would rather wire boxes than type: the same games, the same
kits to start from, but built in the **Node Graph** tab. Every graph can show the Lua it becomes (**Show Lua**), so the person
can look inside whenever they want, and the two series end on the same kit scripts.

## What the node editor can do today

A node graph is boxes and wires. An **event** (green) starts a chain, **steps** (blue) run along white flow wires, values travel on
coloured wires. The nodes come from two places:

| Source | What it gives |
|---|---|
| Built in (`builtinNodes()`) | Events **When the game starts** and **Every few seconds**; steps **Wait**, **If**, **Do it again**, **One after another**, **Only the first time**, **Remember**; values **Add, Take away, Times, Divide, Random number, Chance, Is less than, Is more than, Is the same, Both, Either, Not, How far, Place, Join words, Me, Remembered**. |
| The `play.*` functions (`engine/src/PlayScript.cpp`) | **Things**: Bring out, Take away, Put at, Push, Where is, What is, Facing, Open, Shut, Is open. **People**: Knock over, Shove, Look at, Look away, Stand up, Swing the bat at, Is down. **Sound**: Play sound. **Score**: Add points, Score, Set the score. **Show**: Say. |
| Events from `play` | When someone is hit, When tapped, When put down, When someone falls over, When someone gets up, When touched. |

A function becomes a node only if the engine gives it a label in that table. **None of `twod.*`, `input.*`, `ui.*`, `camera.*` or the
frame hooks (`Tick`, `Think`) have one**, so none of them is a node.

## What each series 1 game needs, and what is missing

Every line is something the kit script does with a Lua call. "Node today" says whether a box exists for it.

| The game does | Lua call it uses | Node today? | What would be needed |
|---|---|---|---|
| Runs every frame | `hook.Add("Tick", ...)` | Only **Every few seconds** (smallest sensible step, not a frame) | An event node **Every frame** (`Think`) and **Every game step** (`Tick`) with `dt` as a value |
| Set the paper colour, tile size | `twod.background`, `twod.pixelsPerUnit` | No | Nodes for both, in a **2D** section |
| Load a picture | `twod.atlas` | No | **Load picture** node (name, file, columns, rows, smooth) |
| Make the dungeon's rooms known | `twod.dungeon` | No | **The dungeon** node returning start, exit, coins, enemies as lists |
| Hero body and picture | `twod.body`, `twod.sprite` | No | **Make a body**, **Make a picture** nodes (and a thing/id pin type for them) |
| Move, read position | `twod.velocity`, `twod.position`, `twod.set` | No | **Set speed**, **Where is** (2D), **Change picture** |
| Keys | `input.define`, `input.held`, `input.pressed` | No | **When a key is pressed**, **Is key held**, and a way to name actions |
| For every enemy / coin | `for ... in ipairs(list)` | No: nodes can not hold lists (play.blocks is "Lua only" for that reason) | A **For each** flow node and a **list** pin type |
| Distance tests | `(a - b):length()` | Partly: **How far** works on 3D things | **How far** for two 2D points |
| Jump only on the ground | `twod.state(hero).ground` | No | **Is standing on something** value node |
| Screen words, the credit, the door label | `ui.open`, `ui.text`, `ui.property` | Partly: **Say** shows a line of text | A **HUD** node set: open a page, set a text, move an element |
| Camera follows | `twod.camera` | No | **Camera look at** node |
| Isometric drawing | `twod.isoScreen` | No | **Where is it drawn** node (turns a flat place into a screen place) |
| Win only with 5 coins | `if missing <= 0` | Yes: **If**, **Is less than**, **Remember** (a number) | Nothing: this part works today |

**Counting it up:** about 25 Lua functions the kits use have no node, plus two kinds of thing the editor does not have at all:
**lists** (so no "for every red bean") and **per-frame events**. Those two are the real blockers; the rest is labelling functions the
engine already has.

## Other limits of the node editor that matter here

From [EDITOR.md](../EDITOR.md), "Known limits of the graph view":

- Variables and your own blocks' pins are still edited in play-to-make, not in the Node Graph tab. A game with a coin counter, a
  "hint" timer and a flag `won` needs those.
- Watching values move along the wires while the game runs is not built yet. For series 2 that is what the **Output** line is for in
  series 1: a person needs to *see* the count change.
- A graph made from a scene or block file saves as a copy in `graphs/`, never back into the file.

## The lesson plan once the nodes exist

Each lesson starts from the same **Blank** project as its series 1 twin, builds the world the same way (tile picture, **Make dungeon**,
colours), and then wires instead of types. The deliberate mistakes are wiring mistakes: a wire from the wrong output, a node left
unwired. The checker draws the node's border red and the list under the canvas names the problem (EDITOR.md, "The checker").

| # | Lesson | Wires | Deliberate mistake |
|---|---|---|---|
| 1 | 3D base | **When the game starts** → Bring out (floor, stairs, mannequin); **Every frame** → read keys → **Push** | An event node with nothing wired to it: the checker shows the hint "not wired to an event yet" and nothing happens in the game. |
| 2 | Top-down | Every frame → keys → **Set speed**; **For each** red bean → **How far** → **If** near → Take away; coins; the door **If** `coins = 5` | A coin counted twice: a **Remember** wired in two places; the number on screen is wrong. |
| 3 | Isometric | The same, plus **Where is it drawn** between every body and its picture | A picture wired to the flat place: it floats away from the walls. |
| 4 | Side-scroller | The same, plus **Is standing on something** → **If** → jump; **If** falling and above a red bean → jump-kill | A jump node not behind **Is standing on something**: the bean flies up forever. |

**Show Lua** closes every lesson: the person opens it and sees (nearly) the series 1 script, so the two series meet.

## Order of work (proposal, nothing started)

1. **Per-frame event and lists** in the node engine (the two blockers): *editor/engine thread*. Without them no game above can be wired.
2. **Label the existing `twod`, `input`, `ui` and `camera` functions** so they become nodes: engine, small, mostly one table per module (like `PlayScript.cpp`).
3. **Editor: variables and own-block pins in the Node Graph tab** so a counter and a timer can be made there.
4. Then the lesson pages, written from a real click-through, never before.

Since 2026-11-25 the node editor has key, every-frame, list, box, model and camera nodes (docs/NODES.md), and series 2 lesson 1 is written on them: [lesson-n1-3d-base-nodes.md](lesson-n1-3d-base-nodes.md), with lesson 2 as far as they go ([lesson-n2-top-down-nodes.md](lesson-n2-top-down-nodes.md)). The table above is the state *before* that bundle: the `twod`, `ui` and 2D-input rows are still true; the "every frame", "keys" and "for each" rows are now solved (gap G20). This page changes only when one of these lands; until then series 2 stays a plan.
