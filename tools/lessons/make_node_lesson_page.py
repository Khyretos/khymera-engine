#!/usr/bin/env python3
"""Writes docs/manual/lesson-n1-3d-base-nodes.md from what the real node library says (series 2, lesson 1).

Everything on the page comes from tools/lessons/node_lesson/, the files tests/test_node_lesson.cpp writes (the graph built with the
editor's own node titles and pin names, the Lua it compiles to, the checker's messages for the deliberate mistakes). The first
steps (new Blank project) are copied from lesson 1. tools/lessons/check_node_lessons.py runs the same graph in a real Blank project.

  python3 tools/lessons/make_node_lesson_page.py            write the page
  python3 tools/lessons/make_node_lesson_page.py --check    fail when the page differs from what this would write
  python3 tools/lessons/make_node_lesson_page.py --check-snapshot DIR
        fail when DIR (a fresh run: KKE_WRITE_LESSON_DIR=DIR kke_tests --gtest_filter='NodeLesson.*') differs from the snapshot
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SNAP = ROOT / "tools" / "lessons" / "node_lesson"
PAGE = ROOT / "docs" / "manual" / "lesson-n1-3d-base-nodes.md"

if "--check-snapshot" in sys.argv:
    fresh = pathlib.Path(sys.argv[sys.argv.index("--check-snapshot") + 1])
    bad = [f.name for f in SNAP.iterdir() if not (fresh / f.name).exists() or (fresh / f.name).read_text() != f.read_text()]
    print("snapshot differs from the real node library in: " + ", ".join(bad) if bad else "snapshot matches the real node library")
    sys.exit(1 if bad else 0)

nodes = json.loads((SNAP / "nodes.json").read_text())
graph = json.loads((SNAP / "walk.graph.json").read_text())
lua = (SNAP / "walk.lua").read_text().rstrip("\n")
unwired = sorted(set((SNAP / "unwired.txt").read_text().strip().split("\n")))
unwired_count = len((SNAP / "unwired.txt").read_text().strip().split("\n"))
typed = (SNAP / "typed.txt").read_text().strip()
assert (SNAP / "refused.txt").read_text().strip() == "refused"
by_id = {n["id"]: n for n in nodes}
MEDIA = ROOT / "docs" / "manual" / "lessons-media"


def label(node_id, pin, side):
    n = by_id[node_id]
    for p in n[side]:
        if p["name"] == pin:
            return None if p["type"] == "flow" else (p["label"] or p["name"])
    raise SystemExit(f"{n['title']} has no {side[:-1]} pin {pin}")


def name(node_id):
    n = by_id[node_id]
    return f"{n['title']} ({n['role']})" if n["role"] else n["title"]


def lines_of(path, start, stop):
    t = (ROOT / "docs" / "manual" / path).read_text().split("\n")
    i = next(n for n, l in enumerate(t) if l.startswith(start))
    j = next(n for n, l in enumerate(t) if l.startswith(stop))
    return "\n".join(t[i + 1:j]).strip("\n")


out = []
w = out.append
w("# Series 2, lesson 1: the 3D base with the node editor")
w("")
w("**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and")
w("its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),")
w("and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see \"A real run\" below). Every node name, pin and message on this page comes from that.")
w("")
w("This is the node-editor twin of [Lesson 1](lesson-1-3d-base.md). **No typed code at all:** the floor, five steps, the mannequin, walking with W A S D,")
w("the walk and idle animations and a camera that follows are all nodes. The game turns the graph into Lua and runs it (you can look: **Show Lua**).")
w("")
w("You start from an empty **Blank** project. Time: about 60 minutes (it is a lot of wires, but each one is a single drag). No terminal.")
w("")
w("## What the words mean")
w("")
w("| Word | Plain meaning |")
w("|---|---|")
w("| **Node** | One box on the canvas that does one small thing. Its name says what. |")
w("| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |")
w("| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number, a place or a thing. |")
w("| **Event** | A green node that starts a chain: *When the game starts*, *Every frame*. |")
w("| **Step** | A blue node that does something: *Make a box*, *Play animation*. |")
w("| **Value** | A grey node that only works something out: *Times*, *Place*, *Length of a place*. |")
w("| **Place** | Three numbers together: across, up, along. *Place* (0, 1, 0) is one metre up. |")
w("| **Remember** | A step that keeps something under a name (here the mannequin, under the name `man`) so later chains can use it. |")
w("")
w("## Start")
w("")
first_steps = lines_of("lesson-1-3d-base.md", "## Steps", "## Build the world")
w("\n".join(l for l in first_steps.split("\n") if not l.startswith("5. ") and not l.startswith("   **main.lua**")))
w("")
w("The editor opens on your empty project. You will not use the Code view in this lesson.")
w("")
w("## Build the graph")
w("")
step = 5
w(f"{step}. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas. **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them.")
step += 1
w("")
w("Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: drag a node near its label.")
w("")
groups = []
for n in nodes:
    if n["group"] not in groups:
        groups.append(n["group"])
INTRO = {
    "The world": "The first chain runs once, when the game starts: it makes the floor, the five steps (the **Do it again** node runs its **Each** way five times, and its **Count** says which step it is on, 1 to 5), then loads the mannequin, shows it, and remembers it.",
    "Walking": "The second chain runs every frame (about 60 times a second). It asks the keys which way you point, works out the next place the mannequin should stand, and moves it there.",
    "Animation and camera": "The same every-frame chain goes on: if you are pointing anywhere (the length of the direction is more than 0.1) play the walk animation, otherwise the idle one, then the camera follows the mannequin.",
}
for g in groups:
    w(f"### {g}")
    w("")
    w(INTRO[g])
    w("")
    for n in [n for n in nodes if n["group"] == g]:
        line = f"{step}. **Add {name(n['id'])}** (section **{n['category']}**)."
        typedv = [p for p in n["inputs"] if p["typed"]]
        if typedv:
            line += " Type: " + "; ".join(f"**{p['label']}** `{p['typed']}`" for p in typedv) + "."
        w(line)
        step += 1
    w("")
    w(f"Now the wires for **{g.lower()}**. Drag from a pin to another pin. A pin that cannot take the wire fades while you drag: that is the editor saying *no*.")
    w("")
    ids = {n["id"] for n in nodes if n["group"] == g}
    for l in graph["links"]:
        f, t = l["from"], l["to"]
        if t[0] not in ids:
            continue
        a, b = label(f[0], f[1], "outputs"), label(t[0], t[1], "inputs")
        w(f"{step}. Drag from the {'white pin' if a is None else f'**{a}** pin'} of **{name(f[0])}** to the {'white pin' if b is None else f'**{b}** pin'} of **{name(t[0])}**.")
        step += 1
    w("")
w(f"{step}. Press **Ctrl+S**. Name the graph `walk`: it is saved as `graphs/walk.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.")
step += 1
w(f"{step}. Press **Play** (**F5**). A green floor, five orange steps and the mannequin appear. Hold **W**: the mannequin walks forward, its legs move, and the camera follows. Let go: it stands still, breathing. **[theory]** for the clicks; the game itself is proven below.")
w("")
w("## A real run, on a Blank project")
w("")
w("`tools/lessons/check_node_lessons.py` writes this graph with the test, puts it in a Blank project's `graphs/` folder, runs the game headless with **W** held (`tools/check_game`, software graphics) and takes two pictures. It fails if the run reports an error or the pictures are the same. Looked at on 2026-11-25:")
w("")
for pic, text in (("lesson-n1-walk-1", "frame 100: a green floor, five orange steps at the top right, and the orange-and-purple mannequin large at the left in a mid-stride pose: the camera is still settling behind it"),
                  ("lesson-n1-walk-2", "frame 330: the camera has settled behind the mannequin, which walks away from it towards the five steps, mid-stride, on the green floor"),
                  ("lesson-n1-walk-3", "frame 1300, W held in many short presses: the mannequin has walked into the front of the steps; it still stands at floor height and the steps neither stop nor lift it (gap G25)")):
    if (MEDIA / f"{pic}.jpg").exists():
        w(f"![{text}](lessons-media/{pic}.jpg)")
        w(f"*{text}*")
        w("")
w("## What each node does, in plain words")
w("")
w("The words in the second column are the node's own tooltip in the editor.")
w("")
w("| Node | Section | What it does | Pins (what you see on it) |")
w("|---|---|---|---|")
seen = set()
for n in nodes:
    if n["title"] in seen:
        continue
    seen.add(n["title"])
    ins = ", ".join(f"**{p['label'] or 'flow in'}**" for p in n["inputs"]) or "none"
    outs = ", ".join(f"**{p['label'] or 'flow out'}**" for p in n["outputs"]) or "none"
    w(f"| **{n['title']}** ({n['kind']}) | {n['category']} | {n['doc']} | in: {ins}; out: {outs} |")
w("")
w("## The Lua your graph became")
w("")
w("Every graph is turned into Lua before it runs. Click **Show Lua** (the button next to the canvas) and you see this. Rest the mouse on a line and the node it came from lights up.")
w("")
w("```lua")
w(lua)
w("```")
w("")
w("How to read it:")
w("")
w("- `start1()` is the first chain (**When the game starts**). `node.makeBox(...)` is **Make a box**: place, size, colour, and whether it stays put.")
w("- `for i3 = 1, ... do ... end` is **Do it again**: `i3` is its **Count**. Each step's height is `i3 * 0.2`, how far up it sits `i3 * 0.1`, how far along `-3 - (i3 * 0.8)`: the same numbers as Lesson 1's typed `for` loop.")
w("- `remember(me, \"man\", n12)` is **Remember**; `recall(me, \"man\", 0)` is **Remembered** (the `0` is its *Else*, used before anything was remembered).")
w("- `hook.Add(\"Think\", ..., function(dt) ... end)` is **Every frame**; `dt` is its **Seconds**.")
w("- `node.walkDirection()` is **Walk direction (W A S D)**; `node.moveModel(...)` is **Move a model**; `node.playClip(..., \"Walk_Loop\", true)` is **Play animation**; `node.cameraBehind(...)` is **Camera follows**.")
w("- The `-- Make a box`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.")
w("")
w("## Make a mistake on purpose, and fix it")
w("")
w("The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.")
w("")
w("**Mistake 1: a missing wire.**")
w("")
w("1. Take off the wire between **Every frame** and **Move a model**: **Alt+click** it (or right-click it).")
w(f"2. The {unwired_count} nodes that used to hang on it (**Move a model**, **If**, both **Play animation** nodes and **Camera follows**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:")
w("")
w("   ```")
for l in unwired:
    w(f"   {l}")
w("   ```")
w("")
w("   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: you can still see the world, but **W** does nothing and the mannequin never moves.")
w("3. Drag a wire from **Every frame** to **Move a model** again. The bulbs go out.")
w("")
w("**Mistake 2: words in a number box.**")
w("")
w("1. Click the box next to **B** on the **Times** node labelled *metres this frame* and type `fast` instead of `3`.")
w("2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right (\"1 error\"), say:")
w("")
w("   ```")
w(f"   {typed}")
w("   ```")
w("")
w("   In plain words: *B wants a number, and `fast` is words.* Click the problem to jump to the node.")
w("3. Type `3` again. The red goes away.")
w("")
w("**Mistake 3: a wire that does not fit.**")
w("")
w("1. Drag from the **More?** pin of **Is more than** (a yes/no) to the **Where** pin of **Move a model** (a place).")
w("2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a place slot.")
w("   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.")
w("")
w("## What you have")
w("")
w("A Blank project with one graph, `graphs/walk.graph.json`: a floor, five steps, a mannequin that walks, animates and is followed by the camera, with no typed code. **[theory]** for the clicks, proven for the graph.")
w("")
w("## What is not there yet (so you are not surprised)")
w("")
w("- **The mannequin does not climb the steps or stop at them** (the last picture above shows it standing in them). **Move a model** puts it where you say; nothing gives it a body that the boxes can stop, and there is no node for jumping or gravity. Lesson 1 (typed) steers an invisible ball for that reason. Gap G25 in [the gaps list](../lessons/EDITOR-GAPS.md).")
w("- **Remember instead of a variable.** A graph variable would be neater, but the Node Graph tab can not create variables yet (gap G20), so this lesson uses **Remember** / **Remembered**.")
w("- **2D is not covered:** no `twod` or `ui` nodes yet, so lesson 2 (top-down) can only be part nodes (see [lessons-series2-nodes.md](lessons-series2-nodes.md)).")
w("")
PAGE_TEXT = "\n".join(out).rstrip("\n") + "\n"

if "--check" in sys.argv:
    ok = PAGE.exists() and PAGE.read_text() == PAGE_TEXT
    print("page matches" if ok else "lesson-n1-3d-base-nodes.md differs from the generator")
    sys.exit(0 if ok else 1)
PAGE.write_text(PAGE_TEXT)
print("wrote", PAGE.relative_to(ROOT))
