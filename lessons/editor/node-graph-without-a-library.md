---
id: editor/node-graph-without-a-library
title: A node graph editor in Dear ImGui without a node library
area: editor
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [editor, node graph, imgui]
what: Graphs on a canvas with pan, zoom, undo and the checker's findings.
why: No extra library to maintain.
how: See the body.
source: thread lesson file editor/phase3/lesson.md
---

## The lesson as written by its thread

**Goal.** Show a game's node graphs (events, steps, values, wires) on a canvas you can pan, zoom
and edit with the mouse, with the checker's findings on the nodes, undo for every change, and the
generated Lua beside it. No extra library: ImGui's draw list is enough.

**1. Split what can be tested from what is drawn.** Everything with an answer goes in a plain
header with no ImGui in it (`khy/EditorGraph.h`): the canvas maths (`toScreen`, `toCanvas`,
`zoomAround`, `fit`), a node's layout (where each pin sits, given a text-width function), hit
testing (pin, then node, then wire), the wire curve, reading graphs out of files, and the node
search. The tests pass a fake `textWidth` (8 units a character) so the sums are easy. The UI file
only calls these and draws.

**2. One invisible button covers the canvas.** `ImGui::InvisibleButton("##area", size, left |
right | middle)` gives hover and focus for the whole canvas. Then the mouse is handled by hand
with a small state machine: `Drag::{None, Nodes, Pan, Wire, Box}`, chosen on the press from what
the hit test says, finished on the release. A right press that never moved more than 4 px is a
click (open a menu); one that moved is a pan.

**3. Zoom around the mouse.** Keep the canvas point under the mouse fixed:

```cpp
const glm::vec2 under = toCanvas(mouse, origin);
zoom = clamp(zoom * pow(1.15f, notches), kMin, kMax);
pan = (mouse - origin) / zoom - under;
```

**4. Undo by snapshot.** A graph is small, so each edit stores its JSON before and after
(`pushGraphStep(label, before)`), and nothing is pushed when they match. The step holds a weak
pointer to the view and the graph's identity: undoing an edit of another graph shows that graph
again instead of writing over the open one. One drag, one step: take `before` on the press,
push on the release.

**5. Trap: fitting before the page has its size.** The page's size settles a frame or two after
it opens, so a fit on the first frame centres the graph in the wrong rectangle. Fit over three
frames.

**6. Trap: hover is not focus.** Keys like Space and Delete only worked after a click, because
the canvas child had no focus yet. Accept keys when the mouse is over the canvas *or* it has
focus, and never while text is being typed (`io.WantTextInput`) or a popup is open.

**7. Show the checker where the problem is.** Findings carry the node id (and pin) they are about,
so the canvas colours that node's border, rings the pin and puts an icon on the title; the list
under the canvas jumps to the node. The Lua panel keeps the compiler's line-to-node table, so a
line under the mouse lights its node up.

**Test it yourself.** Run the unit tests (`khy_tests --gtest_filter=EditorGraph.*`, 12 tests), then
drive the real UI with an input tape: drag from a pin to empty canvas, type in the search, press
Enter, and check the screenshot shows the new node wired.

From the thread lesson file editor/phase3/lesson.md.
