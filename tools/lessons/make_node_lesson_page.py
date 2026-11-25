#!/usr/bin/env python3
"""Writes the series 2 node lessons: docs/manual/lesson-n1-3d-base-nodes.md and docs/manual/lesson-n2-top-down-nodes.md.

Everything on a page comes from tools/lessons/node_lesson/, the files tests/test_node_lesson.cpp writes (the graph built with the
editor's own node titles and pin names, the Lua it compiles to, the checker's messages for the deliberate mistakes). The first steps
(new Blank project) are copied from lesson 1. tools/lessons/check_node_lessons.py runs the same graphs in a real Blank project.

  python3 tools/lessons/make_node_lesson_page.py            write the pages
  python3 tools/lessons/make_node_lesson_page.py --check    fail when a page differs from what this would write
  python3 tools/lessons/make_node_lesson_page.py --check-snapshot DIR
        fail when DIR (a fresh run: KKE_WRITE_LESSON_DIR=DIR kke_tests --gtest_filter='NodeLesson.*') differs from the snapshot
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SNAP = ROOT / "tools" / "lessons" / "node_lesson"
MANUAL = ROOT / "docs" / "manual"
MEDIA = MANUAL / "lessons-media"

if "--check-snapshot" in sys.argv:
    fresh = pathlib.Path(sys.argv[sys.argv.index("--check-snapshot") + 1])
    bad = [f.name for f in SNAP.iterdir() if not (fresh / f.name).exists() or (fresh / f.name).read_text() != f.read_text()]
    print("snapshot differs from the real node library in: " + ", ".join(bad) if bad else "snapshot matches the real node library")
    sys.exit(1 if bad else 0)


def lines_of(path, start, stop):
    t = (MANUAL / path).read_text().split("\n")
    i = next(n for n, l in enumerate(t) if l.startswith(start))
    j = next(n for n, l in enumerate(t) if l.startswith(stop))
    return "\n".join(t[i + 1:j]).strip("\n")


WORDS = """| Word | Plain meaning |
|---|---|
| **Node** | One box on the canvas that does one small thing. Its name says what. |
| **Pin** | A dot on the edge of a node. Dots on the left take things in; dots on the right give things out. |
| **Wire** | A line from one pin to another. A white wire says *then do this*; a coloured wire carries a number, a place, a yes/no or a thing. |
| **Event** | A green node that starts a chain: *When the game starts*, *Every frame*. |
| **Step** | A blue node that does something: *Make a box*, *Play animation*. |
| **Value** | A grey node that only works something out: *Times*, *Place*, *Length of a place*. |
| **Place** | Three numbers together: across, up, along. *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (here the mannequin, under the name `man`) so later chains can use it. |"""


def page(cfg):
    p = cfg["prefix"]
    nodes = json.loads((SNAP / cfg["nodes"]).read_text())
    graph = json.loads((SNAP / f"{p}.graph.json").read_text())
    lua = (SNAP / f"{p}.lua").read_text().rstrip("\n")
    pre = cfg["mistake_prefix"]
    unwired_all = (SNAP / f"{pre}unwired.txt").read_text().strip().split("\n")
    unwired = sorted(set(unwired_all))
    typed = (SNAP / f"{pre}typed.txt").read_text().strip()
    assert (SNAP / f"{pre}refused.txt").read_text().strip() == "refused"
    by_id = {n["id"]: n for n in nodes}

    def label(node_id, pin, side):
        n = by_id[node_id]
        for q in n[side]:
            if q["name"] == pin:
                return None if q["type"] == "flow" else (q["label"] or q["name"])
        raise SystemExit(f"{n['title']} has no {side[:-1]} pin {pin}")

    def name(node_id):
        n = by_id[node_id]
        return f"{n['title']} ({n['role']})" if n["role"] else n["title"]

    out = []
    w = out.append
    w(f"# {cfg['title']}")
    w("")
    w("**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and")
    w("its pictures were looked at. What *is* proven is the graph itself: a test builds it with the editor's own node library (`tests/test_node_lesson.cpp`),")
    w("and `tools/lessons/check_node_lessons.py` runs it in a real Blank project (see \"A real run\" below). Every node name, pin and message on this page comes from that.")
    w("")
    for line in cfg["intro"]:
        w(line)
    w("")
    w("## What the words mean")
    w("")
    w(WORDS)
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
    for g in groups:
        w(f"### {g}")
        w("")
        w(cfg["groups"][g])
        w("")
        for n in [n for n in nodes if n["group"] == g]:
            line = f"{step}. **Add {name(n['id'])}** (section **{n['category']}**)."
            typedv = [q for q in n["inputs"] if q["typed"]]
            if typedv:
                line += " Type: " + "; ".join(f"**{q['label']}** `{q['typed']}`" for q in typedv) + "."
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
    w(f"{step}. Press **Ctrl+S**. Name the graph `{cfg['file']}`: it is saved as `graphs/{cfg['file']}.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)). **[theory]**: the editor's save window is the first thing a click-through must confirm.")
    step += 1
    w(f"{step}. Press **Play** (**F5**). {cfg['play']}")
    w("")
    w("## A real run, on a Blank project")
    w("")
    w(cfg["run"])
    w("")
    for pic, text in cfg["pictures"]:
        if (MEDIA / f"{pic}.jpg").exists():
            w(f"![{text}](lessons-media/{pic}.jpg)")
            w(f"*{text}*")
            w("")
    w("## What each node does, in plain words")
    w("")
    w("The words in the third column are the node's own tooltip in the editor.")
    w("")
    w("| Node | Section | What it does | Pins (what you see on it) |")
    w("|---|---|---|---|")
    seen = set()
    for n in nodes:
        if n["title"] in seen:
            continue
        seen.add(n["title"])
        ins = ", ".join(f"**{q['label'] or 'flow in'}**" for q in n["inputs"]) or "none"
        outs = ", ".join(f"**{q['label'] or 'flow out'}**" for q in n["outputs"]) or "none"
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
    for b in cfg["read"]:
        w(b)
    w("")
    w("## Make a mistake on purpose, and fix it")
    w("")
    w("The editor tells you about a mistake in two ways: a *ring or coloured border on the node*, and a *list under the canvas*. Make three on purpose.")
    w("")
    w("**Mistake 1: a missing wire.**")
    w("")
    w(f"1. {cfg['m1_take']}")
    w(f"2. The {len(unwired_all)} nodes that used to hang on it ({cfg['m1_who']}) now show a faded light bulb: a hint, not an error. The list under the canvas says, for each of them:")
    w("")
    w("   ```")
    for l in unwired:
        w(f"   {l}")
    w("   ```")
    w("")
    w(f"   In plain words: *this node is not joined to a green node, so it never runs.* {cfg['m1_effect']}")
    w(f"3. {cfg['m1_fix']}")
    w("")
    w("**Mistake 2: words in a number box.**")
    w("")
    w(f"1. {cfg['m2_do']}")
    w("2. The node's border turns red and its icon lists the problem; the list under the canvas, and the top right (\"1 error\"), say:")
    w("")
    w("   ```")
    w(f"   {typed}")
    w("   ```")
    w("")
    w(f"   In plain words: {cfg['m2_plain']} Click the problem to jump to the node.")
    w(f"3. {cfg['m2_fix']}")
    w("")
    w("**Mistake 3: a wire that does not fit.**")
    w("")
    w(f"1. {cfg['m3_do']}")
    w(f"2. Nothing happens: the pin faded while you dragged and the wire refused to stay. {cfg['m3_why']}")
    w("   (This is what the test checked: the connection is refused.) Nothing needs fixing; you learned what a faded pin means.")
    w("")
    w("## What you have")
    w("")
    w(cfg["have"])
    w("")
    w("## What is not there yet (so you are not surprised)")
    w("")
    for b in cfg["missing"]:
        w(b)
    w("")
    return "\n".join(out).rstrip("\n") + "\n"


N1 = dict(
    prefix="walk", nodes="nodes.json", mistake_prefix="", file="walk", page="lesson-n1-3d-base-nodes.md",
    title="Series 2, lesson 1: the 3D base with the node editor",
    intro=[
        "This is the node-editor twin of [Lesson 1](lesson-1-3d-base.md). **No typed code at all:** the floor, five steps, the mannequin, walking with W A S D,",
        "the walk and idle animations and a camera that follows are all nodes. The game turns the graph into Lua and runs it (you can look: **Show Lua**).",
        "",
        "You start from an empty **Blank** project. Time: about 60 minutes (it is a lot of wires, but each one is a single drag). No terminal.",
    ],
    groups={
        "The world": "The first chain runs once, when the game starts: it makes the floor, the five steps (the **Do it again** node runs its **Each** way five times, and its **Count** says which step it is on, 1 to 5), then loads the mannequin, shows it, and remembers it.",
        "Walking": "The second chain runs every frame (about 60 times a second). It asks the keys which way you point, works out the next place the mannequin should stand, and moves it there.",
        "Animation and camera": "The same every-frame chain goes on: if you are pointing anywhere (the length of the direction is more than 0.1) play the walk animation, otherwise the idle one, then the camera follows the mannequin.",
    },
    play="A green floor, five orange steps and the mannequin appear. Hold **W**: the mannequin walks forward, its legs move, and the camera follows. Let go: it stands still, breathing. **[theory]** for the clicks; the game itself is proven below.",
    run="`tools/lessons/check_node_lessons.py` writes this graph with the test, puts it in a Blank project's `graphs/` folder, runs the game headless with **W** held (`tools/check_game`, software graphics) and takes pictures. It fails if the run reports an error or the pictures are the same. Looked at on 2026-11-25:",
    pictures=[
        ("lesson-n1-walk-1", "frame 100: a green floor, five orange steps at the top right, and the orange-and-purple mannequin large at the left in a mid-stride pose: the camera is still settling behind it"),
        ("lesson-n1-walk-2", "frame 330: the camera has settled behind the mannequin, which walks away from it towards the five steps, mid-stride, on the green floor"),
        ("lesson-n1-walk-3", "frame 1300, W held in many short presses: the mannequin has walked into the front of the steps; it still stands at floor height and the steps neither stop nor lift it (gap G25)"),
    ],
    read=[
        "- `start1()` is the first chain (**When the game starts**). `node.makeBox(...)` is **Make a box**: place, size, colour, and whether it stays put.",
        "- `for i3 = 1, ... do ... end` is **Do it again**: `i3` is its **Count**. Each step's height is `i3 * 0.2`, how far up it sits `i3 * 0.1`, how far along `-3 - (i3 * 0.8)`: the same numbers as Lesson 1's typed `for` loop.",
        "- `remember(me, \"man\", n12)` is **Remember**; `recall(me, \"man\", 0)` is **Remembered** (the `0` is its *Else*, used before anything was remembered).",
        "- `hook.Add(\"Think\", ..., function(dt) ... end)` is **Every frame**; `dt` is its **Seconds**.",
        "- `node.walkDirection()` is **Walk direction (W A S D)**; `node.moveModel(...)` is **Move a model**; `node.playClip(..., \"Walk_Loop\", true)` is **Play animation**; `node.cameraBehind(...)` is **Camera follows**.",
        "- The `-- Make a box`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.",
    ],
    m1_take="Take off the wire between **Every frame** and **Move a model**: **Alt+click** it (or right-click it).",
    m1_who="**Move a model**, **If**, both **Play animation** nodes and **Camera follows**",
    m1_effect="Press **Play**: you can still see the world, but **W** does nothing and the mannequin never moves.",
    m1_fix="Drag a wire from **Every frame** to **Move a model** again. The bulbs go out.",
    m2_do="Click the box next to **B** on the **Times** node labelled *metres this frame* and type `fast` instead of `3`.",
    m2_plain="*B wants a number, and `fast` is words.*",
    m2_fix="Type `3` again. The red goes away.",
    m3_do="Drag from the **More?** pin of **Is more than** (a yes/no) to the **Where** pin of **Move a model** (a place).",
    m3_why="The editor does not let a yes/no into a place slot.",
    have="A Blank project with one graph, `graphs/walk.graph.json`: a floor, five steps, a mannequin that walks, animates and is followed by the camera, with no typed code. **[theory]** for the clicks, proven for the graph.",
    missing=[
        "- **The mannequin does not climb the steps or stop at them** (the last picture above shows it standing in them). **Move a model** puts it where you say; nothing gives it a body that the boxes can stop, and there is no node for jumping or gravity. Lesson 1 (typed) steers an invisible ball for that reason. Gap G25 in [the gaps list](../lessons/EDITOR-GAPS.md).",
        "- **Remember instead of a variable.** A graph variable would be neater, but the Node Graph tab can not create variables yet (gap G20), so this lesson uses **Remember** / **Remembered**.",
        "- **2D is not covered:** no `twod` or `ui` nodes yet. [Lesson 2](lesson-n2-top-down-nodes.md) shows how far the nodes get towards a dungeon game, in 3D seen from above.",
    ],
)

N2 = dict(
    prefix="dungeon", nodes="dungeon.nodes.json", mistake_prefix="dungeon.", file="dungeon", page="lesson-n2-top-down-nodes.md",
    title="Series 2, lesson 2: a dungeon room seen from above, with nodes (as far as they go today)",
    intro=[
        "This is the node-editor twin of [Lesson 2](lesson-2-top-down.md), **with a big honest difference**: the editor has no nodes for the 2D tile",
        "world (`twod`) or for words on the screen (`ui`) yet (gap G20). So this lesson builds the *same game idea* in 3D, **seen from above**: a room with",
        "walls, a door and five coins; a hero you walk with **W A S D**; each coin counts when you touch it; and the door only opens when you have all five and press **E**.",
        "Everything is nodes, no typed code. What the nodes can not do is listed at the end, so you know exactly where they stop.",
        "",
        "You start from an empty **Blank** project. Time: about 90 minutes (it is a big graph). No terminal.",
    ],
    groups={
        "The room": "The first chain runs once. It makes the floor, four walls and a door (boxes), builds a list of five coin places and remembers it, makes a yellow ball at every place in the list (**For each**), then loads the mannequin, shows it at the near end of the room and remembers it.",
        "Walking": "The every-frame chain: ask the keys which way you point, work out the next place the hero stands, move it there.",
        "Animation and the camera from above": "Still every frame: play the walk or idle animation, and hold the camera 8 metres above the hero looking down at them. That is what makes it a top-down game.",
        "Coins": "Still every frame, **Do it again** five times, once per coin. For each coin: if the hero is closer than 0.8 metres and that coin has not been taken yet, mark it taken (a remembered `c1`, `c2`...) and add one to the coins so far (a remembered `got`).",
        "The door": "Last, once per frame: if **E** was just pressed, the hero is within 2 metres of the door and the coins so far are more than 4.5 (all five), make a big green ball above the door as the win signal.",
    },
    play="A cream floor with brown walls, a dark door at the far end, five yellow balls in a line and the mannequin at the near end, all seen from above. **W** walks the hero along the line of coins; **E** at the door with all five coins makes a green ball appear. **[theory]** for the clicks; the game itself is proven below.",
    run="`tools/lessons/check_node_lessons.py` runs this graph too: in a Blank project, headless, with **W** held and then **E**. It fails if the run reports an error. The headless key presses move the hero only a little each, so the pictures show the room and the hero on the line of coins, not the door opening; **the rules themselves (all five coins, E at the door, the door shut without them) are proven frame by frame by the test `NodeLesson.TheDungeonRulesWorkInTheLuaItBecomes`**, which plays the Lua the graph becomes. Looked at on 2026-11-25:",
    pictures=[
        ("lesson-n2-room-1", "frame 600: the room seen from above while the camera is still settling: cream floor, brown walls, five yellow balls in a line and the orange mannequin among them"),
        ("lesson-n2-room-2", "frame 1400: the camera has settled 8 metres above the hero: the dark door at the top, five yellow coins in a line, and the mannequin (head, shoulders and arms) standing among them; the brown walls frame the room"),
    ],
    read=[
        "- The first chain is `start1()`: `node.makeBox(...)` for the floor, the walls and the door; `node.listAdd(node.newList(), ...)` builds the coin list one place at a time; `remember(me, \"coins\", ...)` keeps it; the `for _, it21 in ipairs(...)` loop is **For each**.",
        "- `hook.Add(\"Think\", ...)` is **Every frame**. `node.cameraLook(modelPosition + Vec(0, 8, 0.5), modelPosition)` is **Camera looks from**: 8 metres up, half a metre back, looking at the hero.",
        "- `for i42 = 1, 5 do ... end` is **Do it again**, and `i42` is the number of the coin. `(\"c\" .. tostring(i42))` is **Join words**: the name `c1`, `c2`... under which each taken coin is remembered.",
        "- `recall(me, \"got\", 0) > 4.5` is **Is more than** on the coins so far: more than 4.5 means all five. `node.keyPressed(\"E\")` is **Key was just pressed**.",
        "- You will see the same `if ... then ... else ... end` appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.",
    ],
    m1_take="Take off the wire between **Camera looks from** and **Do it again**: **Alt+click** it (or right-click it).",
    m1_who="**Do it again**, its **If**, both **Remember** nodes and the door's **If** and **Make a ball**",
    m1_effect="Press **Play**: the room and the hero are there and **W** works, but no coin ever counts and the door never opens.",
    m1_fix="Drag a wire from **Camera looks from** to **Do it again** again. The bulbs go out.",
    m2_do="Click the box next to **Times** on **Do it again** (labelled *once per coin*) and type `many` instead of `5`.",
    m2_plain="*Times wants a number, and `many` is words.*",
    m2_fix="Type `5` again. The red goes away.",
    m3_do="Drag from the **Both?** pin of **Both** (labelled *and all five coins*, a yes/no) to the **Radius** pin of **Make a ball** (labelled *the win signal*, a number).",
    m3_why="The editor does not let a yes/no into a number slot.",
    have="A Blank project with one graph, `graphs/dungeon.graph.json`, that plays the idea of Lesson 2 in 3D: a room, a door, five coins you touch, and a door that opens only with all five. **[theory]** for the clicks, proven for the graph.",
    missing=[
        "What Lesson 2 (typed) does that this one can not, and the gap each one is:",
        "",
        "| Lesson 2 has | Here | Why |",
        "|---|---|---|",
        "| The Kenney 2D art, tile pictures, **Make dungeon** | a 3D room of boxes | no `twod` nodes (G20) |",
        "| Words on the screen (coins 0/5, \"Need 2 more coins\", \"Level won!\") | a green ball | no node shows words in a project without the sandbox's world (G24: the `Say` and score nodes need it) |",
        "| A coin disappears when taken | it stays; it is only counted once | no node removes or moves a ball (G26) |",
        "| Walls stop the hero | the hero walks through them | a model moved by nodes has no body (G25) |",
        "| Red beans that chase, sword, bow | not made | possible with lists of models and **For each**, but it would double this lesson; the pieces exist (**For each**, **Move a model**, **How far**) |",
        "| The door locked with a hint | the door simply does nothing | no words; the same G24 |",
        "",
        "Gap G26 is new: **Make a ball** gives back a ball, but no node can remove it, move it or change its colour, so a coin can not vanish. See [the gaps list](../lessons/EDITOR-GAPS.md).",
    ],
)

PAGES = [N1, N2]
bad = 0
for cfg in PAGES:
    text = page(cfg)
    path = MANUAL / cfg["page"]
    if "--check" in sys.argv:
        if not path.exists() or path.read_text() != text:
            print(f"{cfg['page']}: differs from the generator")
            bad += 1
    else:
        path.write_text(text)
        print("wrote", path.relative_to(ROOT))
if "--check" in sys.argv:
    print("pages match" if not bad else "")
sys.exit(1 if bad else 0)
