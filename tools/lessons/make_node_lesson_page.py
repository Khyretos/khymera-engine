#!/usr/bin/env python3
"""Writes docs/manual/lesson-n1-3d-base-nodes.md from what the real node library says.

The numbers on the page come from tools/lessons/node_lesson/, the files tests/test_node_lesson.cpp writes (the graph built with the
editor's own node titles and pin names, the Lua it compiles to, the checker's messages for the deliberate mistakes). The world
steps are copied from lesson 1, so the two lessons can not drift apart.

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
graph = json.loads((SNAP / "clock.graph.json").read_text())
lua = (SNAP / "clock.lua").read_text().rstrip("\n")
unwired = (SNAP / "unwired.txt").read_text().strip().split("\n")
typed = (SNAP / "typed.txt").read_text().strip()
assert (SNAP / "refused.txt").read_text().strip() == "refused"
by_id = {n["id"]: n for n in nodes}

PLAIN = {
    "When the game starts": "The start of a chain. Whatever is wired after it happens once, when the game starts (and again each time you change the graph).",
    "Every few seconds": "The start of another chain. It runs again and again, as many seconds apart as the **Seconds** box says.",
    "Say": "Puts words on the screen. The **Words** box is what it says; wire another node in to say something that changes.",
    "Add points": "Adds to the score. **Points** is how many (a minus number takes away). It also hands the new score out, which we do not use.",
    "Score": "Hands out the score right now. It has no white flow pin: it is a *value*, worked out where it is used.",
    "Join words": "Sticks two bits of words together: `Ticks: ` and the score 3 make `Ticks: 3`.",
    "If": "A fork. If the answer wired into **Is it so?** is yes, the chain goes on out of **Yes**; if not, out of **No**.",
    "Is more than": "Answers yes when **A** is bigger than **B**.",
}


def label(node_id, pin, side):
    n = by_id[node_id]
    for p in n[side]:
        if p["name"] == pin:
            return None if p["type"] == "flow" else (p["label"] or p["name"])
    raise SystemExit(f"{n['title']} has no {side[:-1]} pin {pin}")


def name(node_id):
    n = by_id[node_id]
    same = [m for m in nodes if m["title"] == n["title"]]
    return n["title"] if len(same) == 1 else f"{n['title']} (the {['first', 'second', 'third'][same.index(n)]} one)"


def lines_of(path, start, stop):
    t = (ROOT / "docs" / "manual" / path).read_text().split("\n")
    i = next(n for n, l in enumerate(t) if l.startswith(start))
    j = next(n for n, l in enumerate(t) if l.startswith(stop))
    return "\n".join(t[i + 1:j]).strip("\n")


out = []
w = out.append
w("# Series 2, lesson 1: the 3D base with the node editor")
w("")
w("**[theory]** Nobody has followed these steps in the editor yet. Every step becomes **[proven]** only after a mouse-driven run did it and")
w("its pictures were looked at. The node names, pin names, boxes and the messages below are not guesses: a test builds this graph with the")
w("editor's own node library (`tests/test_node_lesson.cpp`), and this page is written from what the test saw.")
w("")
w("This is the node-editor twin of [Lesson 1](lesson-1-3d-base.md). **Read this first, so you are not surprised:** the editor's boxes can not")
w("yet make everything Lesson 1 makes. The floor, the steps and the mannequin, and walking with the keys, still need the typed lines of")
w("Lesson 1. What the node editor *can* do today is wire **events, scores, words and decisions**, so this lesson builds the world the Lesson 1")
w("way, then adds a small **clock** made only of nodes, and ends with the exact list of boxes missing for walking (see the end).")
w("")
w("You start from an empty **Blank** project. Time: about 40 minutes. No terminal.")
w("")
w("## What the words mean")
w("")
w("| Word | Plain meaning |")
w("|---|---|")
w("| **Node** | One box on the canvas that does one small thing. Its name says what. |")
w("| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |")
w("| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number or words. |")
w("| **Event** | A green node that starts a chain: *when the game starts*, *every few seconds*. |")
w("| **Step** | A blue node that does something: *Say*, *Add points*. |")
w("| **Value** | A grey node that only works something out: *Score*, *Join words*, *Is more than*. |")
w("| **Graph** | The whole picture of nodes and wires. The game turns it into Lua and runs that. |")
w("")
w("## Start and build the world (the same as Lesson 1)")
w("")
w(lines_of("lesson-1-3d-base.md", "## Steps", "## Make it move").replace("\n## Build the world\n", "\n").replace("\n## Add the character\n", "\n"))
w("")
w("> [!NOTE]")
w("> These typed lines make the floor, the steps and the mannequin because **no node makes a box or loads a model yet** (gap G22 in [the gaps list](../lessons/EDITOR-GAPS.md)).")
w("> For walking with W A S D, do Lesson 1 step 9 after this lesson: the graph below and that script run side by side.")
w("")
w("## Make the clock with nodes")
w("")
w("The graph is called **Clock**. It says a line when the game starts, then every 2 seconds adds a point, says the score, and, once the score")
w("is more than 4, says one more line. Ten nodes and nine wires.")
w("")
step = 9
w(f"{step}. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Look at the picker at its top left and pick **New graph**: an empty canvas. **[theory]**: the exact icon and picker words are what [the editor's guide](../EDITOR.md) says; the first click-through confirms them.")
step += 1
w("")
w("Add each node the same way: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was.")
w("")
for n in nodes:
    w(f"{step}. **Add the node called {n['title']}** (it is in the **{n['category']}** section; the search finds it by name). ")
    typedv = [p for p in n["inputs"] if p["typed"]]
    if typedv:
        for p in typedv:
            w(f"   Click the box next to **{p['label']}** and type `{p['typed']}`.")
    step += 1
w("")
w("There are ten nodes now. **Drag them** into the order below, so the wires will not cross (drag a node by its title).")
w("")
w("### Wire them")
w("")
w("Drag from a pin to another pin to make a wire. A pin that cannot take the wire fades while you drag; that is the editor saying *no*.")
w("")
for l in graph["links"]:
    f, t = l["from"], l["to"]
    a, b = label(f[0], f[1], "outputs"), label(t[0], t[1], "inputs")
    w(f"{step}. Drag from the {'white pin' if a is None else f'**{a}** pin'} of **{name(f[0])}** to the {'white pin' if b is None else f'**{b}** pin'} of **{name(t[0])}**.")
    step += 1
w("")
w(f"{step}. Press **Ctrl+S** to save the graph. **[theory]**: the editor writes a `.graph.json` file; how a saved graph joins the running game")
w("   is one of the questions the first click-through must answer (gap G23 in [the gaps list](../lessons/EDITOR-GAPS.md)).")
step += 1
w(f"{step}. Press **Play** (**F5**). The screen says *The clock is ticking*; every 2 seconds it says *Ticks: 1*, *Ticks: 2* and so on; from *Ticks: 5* on it also says *More than four ticks!*. **[theory]**")
w("")
w("## What each node does, in plain words")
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
    w(f"| **{n['title']}** ({n['kind']}) | {n['category']} | {PLAIN[n['title']]} | in: {ins}; out: {outs} |")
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
w("- `-- When the game starts` and the lines under it are the first chain. `start1()` at the end runs it once.")
w("- `timer.Create(..., 2, 0, function() ... end)` is **Every few seconds**: the **2** is your *Seconds* box; the `0` means *again and again*.")
w("- `play.addScore(1)` is **Add points**, `play.say(...)` is **Say**, `play.score()` is **Score**, `..` sticks words together (that is **Join words**).")
w("- `if (play.score() > 4) then ... end` is **If** with **Is more than** wired in.")
w("- The `-- Say`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.")
w("")
w("## Make a mistake on purpose, and fix it")
w("")
w("The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.")
w("")
w("**Mistake 1: a missing wire.**")
w("")
w("1. Take off the wire between **Every few seconds** and **Add points**: **Alt+click** it (or right-click it).")
w("2. The four nodes that used to hang on it (**Add points**, both later **Say** nodes and **If**) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:")
w("")
w("   ```")
for l in sorted(set(unwired)):
    w(f"   {l}")
w("   ```")
w("")
w("   In plain words: *this node is not joined to a green node, so it never runs.* Press **Play**: the clock does not count, because nothing starts that chain.")
w("3. Drag a wire from **Every few seconds** to **Add points** again. The bulbs go out.")
w("")
w("**Mistake 2: words in a number box.**")
w("")
w("1. Click the box next to **Points** on **Add points** and type `lots` instead of `1`.")
w("2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right (\"1 error\"), say:")
w("")
w("   ```")
w(f"   {typed}")
w("   ```")
w("")
w("   In plain words: *Points wants a number, and `lots` is words.* Click the problem to jump to the node.")
w("3. Type `1` again. The red goes away.")
w("")
w("**Mistake 3: a wire that does not fit.**")
w("")
w("1. Drag from the **More?** pin of **Is more than** (a yes/no) to the **Points** pin of **Add points** (a number).")
w("2. Nothing happens: the pin faded while you dragged and the wire refused to stay. The editor does not let a yes/no into a number slot.")
w("   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.")
w("")
w("## What you have")
w("")
w("A world typed from Lesson 1, and a graph of ten nodes that counts and speaks. **[theory]** until a click-through.")
w("")
w("## What is not there yet: walking with nodes, and the boxes it needs")
w("")
w("Checked in the code on 2026-11-25 (`engine/src/NodeGraph.cpp`, `engine/src/PlayScript.cpp`): the editor's nodes are the built-in ones used above plus")
w("the `play.*` functions and six events. Nothing in it reads a key, moves a body that is not a *play thing*, makes a box, loads a model, plays an animation")
w("or moves the camera. For Lesson 1's mannequin, these boxes would have to exist (**none does today**, none is invented here):")
w("")
w("| Lesson 1 does | Lua it uses | The box that is missing |")
w("|---|---|---|")
w("| Makes the floor and the steps | `physics.box` | **Make a box** (place, size, solid, colour) |")
w("| Puts the mannequin in | `models.load`, `models.spawn` | **Load a model**, **Put a model in the world** |")
w("| Reads W A S D and Space | `input.held`, `input.pressed` | **Is key held**, **When a key is pressed** |")
w("| Runs every frame | `hook.Add(\"Tick\", ...)` | an event **Every frame** (the nearest today is **Every few seconds**, at least 0.1 seconds) |")
w("| Moves the body, jumps | `physics` body speed | **Set speed**, **Is standing on something** |")
w("| Plays Walk, Idle, Jump | `models.play` | **Play an animation** |")
w("| Camera follows | `camera.*` | **Camera follow** |")
w("")
w("The `play` nodes **Push**, **Put at**, **Facing**, **Where is** move *things made with Bring out* from the sandbox's palette (people, crates, barrels). Those blocks")
w("use art packs that a Blank project does not have, and the mannequin of Lesson 1 is not one of them. Whether a graph can be joined to a thing the editor")
w("places is gap G23. The missing boxes are gap G20 and G22 in [the gaps list](../lessons/EDITOR-GAPS.md); the series 2 plan is [lessons-series2-nodes.md](lessons-series2-nodes.md).")
w("")
PAGE_TEXT = "\n".join(out).rstrip("\n") + "\n"

if "--check" in sys.argv:
    ok = PAGE.exists() and PAGE.read_text() == PAGE_TEXT
    print("page matches" if ok else "lesson-n1-3d-base-nodes.md differs from the generator")
    sys.exit(0 if ok else 1)
PAGE.write_text(PAGE_TEXT)
print("wrote", PAGE.relative_to(ROOT))
