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
| **Place** | Three numbers together: across, up, along (a 2D game uses the first two). *Place* (0, 1, 0) is one metre up. |
| **Remember** | A step that keeps something under a name (the hero, a list of coins) so later chains can use it. |"""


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
                if q["type"] != "flow":
                    return q["label"] or q["name"]
                # a node with two white pins on one side (Do it again: Each, Done; If: Yes, No): say which one
                return (q["label"] or q["name"]) + "\x00" if q["label"] and sum(o["type"] == "flow" for o in n[side]) > 1 else None
        raise SystemExit(f"{n['title']} has no {side[:-1]} pin {pin}")

    def plain_name(n):
        return f"{n['title']} ({n['role']})" if n["role"] else n["title"]

    # two nodes may be called the same: the later ones get "copy 2", "copy 3" in the order the page adds them, so a step means one node
    copies, count = {}, {}
    for gr in dict.fromkeys(n["group"] for n in nodes):
        for n in nodes:
            if n["group"] == gr:
                count[plain_name(n)] = count.get(plain_name(n), 0) + 1
                copies[n["id"]] = count[plain_name(n)]

    def name(node_id):
        n = by_id[node_id]
        base, k = plain_name(n), copies[node_id]
        if k == 1:
            return base
        return f"{base[:-1]}, copy {k})" if n["role"] else f"{base} (copy {k})"

    out = []
    w = out.append
    w(f"# {cfg['title']}")
    w("")
    if cfg.get("clicked"):
        w(cfg["clicked"])
    else:
        w("**[theory]** for every click: nobody has followed these steps in the editor yet. A step becomes **[proven]** only after a mouse-driven run did it and")
        w("its pictures were looked at.")
    w("What is also proven, without the mouse, is the graph itself: a test builds it with the editor's own node library <!-- tests/test_node_lesson.cpp -->,")
    w("and a test script <!-- tools/lessons/check_node_lessons.py --> runs it in a real Blank project (see \"A real run\" below). Every node name, pin and message on this page comes from that.")
    w("")
    w("**Needs build b49 or newer** (a graph can be named, and the search puts an exact name first).")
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
    keep = [l for l in first_steps.split("\n") if not l.startswith("5. ") and not l.startswith("   **main.lua**") and "code-view" not in l and "The Code view: main.lua is open" not in l]
    w("\n".join(keep).strip("\n").replace("my_first_3d", cfg.get("name", "my_first_3d")))
    w("")
    w("The editor opens on your empty project. You will not use the Code view in this lesson.")
    w("")
    step = 5
    if cfg.get("world"):
        w("## Make the ground (clicking)")
        w("")
        for line in cfg["world"]:
            if line.startswith("-"):
                w(line)
            else:
                w(f"{step}. {line}")
                step += 1
        w("")
    w("## Build the graph")
    w("")
    w(f"{step}. **Open the Node Graph.** Click the **Graph** icon in the strip at the left edge. The **Node Graph** tab opens in the middle. Pick **New graph** in the picker at its top left: an empty canvas." + ("" if cfg.get("clicked") else " **[theory]**: these words are from [the editor's guide](../EDITOR.md); the first click-through confirms them."))
    step += 1
    w(f"{step}. **Name the graph.** In the **Inspector** on the right, click the box beside **Name** (it says `New graph`), press **Ctrl+A**, type `{cfg['file']}` and press **Enter**. The name shows above the facts, and Save will use it for the file. (The **Name** box shows while no single node is picked: click an empty spot of the canvas if it is gone.)")
    step += 1
    if len(nodes) > 40:
        w(f"{step}. **Make room.** This graph is big. Click the three small buttons at the top right, **Side bar**, **Bottom panel** and **Inspector**, to hide them: the canvas gets the whole window (**[proven]** in batch 54; in batches 49 to 51 the **Project** and **Assistant** panels stayed, gap G88). The same buttons bring them back.")
        step += 1
    w("")
    w("Add a node: press **Space** (or Tab, or right-click on empty canvas). A search box opens. Type part of the node's name, use the arrow keys and press **Enter**. The node appears where the mouse was. To type a value, click the box next to a pin and type it (`0 -0.2 0` means a place: across 0, up -0.2, along 0). Nodes with the same name are told apart by the words in brackets: remember where you put each one. If the nodes do not fit, move the canvas by dragging with the right mouse button (**[proven]** in lesson n2). For a wire too long to see both of its ends, roll the wheel out one step, drag the wire, and roll back (**[proven]** in lesson n2). Roll the mouse wheel to zoom, but keep the number above the canvas at **57%** or more while you type and wire: below that the nodes hide their pin names and value boxes, and nothing says so (**[proven]** at 50%, gap G95). Zoomed too far? Roll the wheel the other way and they come back. You can also click a node and type its values in the **Inspector** on the right (bring it back with its button at the top right if you hid it) (**[theory]**).")
    w("")
    groups = []
    for n in nodes:
        if n["group"] not in groups:
            groups.append(n["group"])
    added = set()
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
        added |= ids
        for l in graph["links"]:
            f, t = l["from"], l["to"]
            # a wire is made as soon as both of its nodes are on the canvas, never before (some run back into an earlier group)
            if not (f[0] in added and t[0] in added) or not (f[0] in ids or t[0] in ids):
                continue
            a, b = label(f[0], f[1], "outputs"), label(t[0], t[1], "inputs")
            def pin(x):
                return "white pin" if x is None else f"white **{x[:-1]}** pin" if x.endswith("\x00") else f"**{x}** pin"
            w(f"{step}. Drag from the {pin(a)} of **{name(f[0])}** to the {pin(b)} of **{name(t[0])}**.")
            step += 1
        w("")
    w(f"{step}. Press **Ctrl+S**. The graph is saved as `graphs/{cfg['file']}.graph.json` in your project, and the game loads every graph in that folder by itself ([NODES.md](../NODES.md)).")
    step += 1
    w(f"{step}. Press **Play** (**F5**). If the game\'s title menu shows, choose **Play** on it (or press **Enter**). {cfg['play']}")
    w("")
    if cfg.get("clicked_pictures"):
        w("## What it looked like (the click-through)")
        w("")
        for pic, text in cfg["clicked_pictures"]:
            w(f"![{text}](lessons-media/{pic}.jpg)")
            w(f"*{text}*")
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
    if cfg.get("reload_note"):
        w(f"**After every saved change here, open the project again (build 60 and older).** The editor keeps the game running while you work. This graph writes text on the screen, and saving a change while the game runs breaks that game: **Play** shows only the level, and **Problems** shows errors (gap G97). So after you save, close the editor, open your project again, then press **Play**. The saved graph is fine. {cfg['reload_note']} Build 61 fixes this, so there you do not need to reopen: **[proven]** on 2026-11-26 with a small graph that writes text, saved twice while the game ran.")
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
    assert "Press **Play**" in cfg["m1_effect"]
    again = ", on build 60 and older close the editor and open your project again" if cfg.get("reload_note") else ""
    effect = cfg["m1_effect"].replace("Press **Play**", f"Save with **Ctrl+S** (the game runs the graph as it is saved){again}, then press **Play**", 1)
    w(f"   In plain words: *this node is not joined to a green node, so it never runs.* {effect}")
    w(f"3. {cfg['m1_fix']} Save with **Ctrl+S** again.")
    w("")
    w("**Mistake 2: words in a number box.**")
    w("")
    w(f"1. {cfg['m2_do']}")
    w("2. Press **Enter**. The box does not take it: a red line under the box says **Not a number: A number (3, 0.5, -2).** and the graph stays as it was.")
    w("")
    w(f"   In plain words: {cfg['m2_plain']}")
    w("3. Press **Esc** to close the box. The old number is still there.")
    w("")
    w("   A graph file changed by hand could still hold such a value; then the list under the canvas says (as the test checked):")
    w("")
    w("   ```")
    w(f"   {typed}")
    w("   ```")
    w("")
    w("**Mistake 3: a wire that does not fit.**")
    w("")
    w(f"1. {cfg['m3_do']}")
    w(f"2. The wire does not stay, and the line at the bottom of the window says **Those two pins don't fit together**. (While you drag, a pin that cannot take it fades **[theory]**.) {cfg['m3_why']}")
    w("   (The test checked it too: the connection is refused.) Nothing needs fixing.")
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


def import_steps(platformer, dungeons):
    """The Import route of lessons 2 and 5 (build 48): pictures into assets/textures/, found by their bare names."""
    return [
        "**Get Kenney's pictures** (build 48 or newer; once, if you did not do it for another lesson). In your web browser open [Scribble Dungeons](https://kenney.nl/assets/scribble-dungeons), click **Download** and unpack the zip file; do the same with [Scribble Platformer](https://kenney.nl/assets/scribble-platformer). Both are free for anyone (CC0, public domain). You need: " + "; ".join(([f"from *Scribble Dungeons* {dungeons}"] if dungeons else []) + ([f"from *Scribble Platformer* (folder `PNG/Default`) {platformer}"] if platformer else [])) + ".",
        "**Import them.** Click the **Assets** view (the box icon on the left edge), then **Import**. In the window that opens, go to a folder, select its files (hold **Ctrl** and click each) and click **Open**; a small **Import** window lists them: click its **Import** button. Do this once for each folder. (Or drag the files from your file manager onto the editor window.) They land in your project's `assets/textures/` folder. Keep their names: the graph asks for them by name.",
    ]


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
        "Walking": "The second chain runs every frame (about 60 times a second). **Walk a model on the ground** does the whole walk: you give it the mannequin, the way the keys point, a speed and the time the last frame took, and it stands the mannequin on the floor, stops it at walls and lifts it up steps (as high as half a metre).",
        "Animation and camera": "The same every-frame chain goes on: if you are pointing anywhere (the length of the direction is more than 0.1) play the walk animation, otherwise the idle one, then the camera follows the mannequin.",
    },
    play="The game gets the whole window: the green floor and the mannequin. You may not see the steps at first. Hold **W**: the mannequin walks off towards the steps, its legs moving; **A**, **S** and **D** walk the other ways. Let go: it stands still, breathing. The camera follows behind it. **F2** brings the editor back.",
    clicked="**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the build 49 editor. The graph was named **walk** and saved as `graphs/walk.graph.json`, matching this page (23 of 23 nodes, 32 of 32 wires, no wrong values); the graph panel said **No problems** and **Problems** showed 0 errors and 0 warnings before and after Play; the camera stayed behind the mannequin; the pictures were looked at. **[proven]** too, on 2026-11-26 in the batch 59 download: the same steps again (23 of 23 nodes, 32 of 32 wires) and then the three mistakes on purpose, with the results written below. **[theory]**: a pin fading while you drag, and the message for a file changed by hand.",
    clicked_pictures=[
        ("lesson-n1-b49-named", "The Name box in the Inspector after Enter: the graph is called walk"),
        ("lesson-n1-b49-graph", "The finished graph after Ctrl+S: No problems; the status line at the bottom names the saved file"),
        ("lesson-n1-b49-play-start", "Play: the mannequin on the green floor, before any key; the steps are not in view yet"),
        ("lesson-n1-b49-play-walk", "After W for a second: the steps come into view ahead, the camera behind the mannequin"),
        ("lesson-n1-b49-play-steps", "After more W: the mannequin on the orange steps"),
        ("lesson-n1-b49-play-side", "After D: the mannequin beside the steps, the camera behind it"),
    ],
    run="A test script <!-- tools/lessons/check_node_lessons.py --> writes this graph, puts it in a Blank project's `graphs/` folder, runs the game headless (software graphics) <!-- tools/check_game --> with an input tape that holds **W** for a number of *game frames* (the game runs 1/60 s a frame, so a busy computer can not change what happens) and takes pictures. It fails if the run reports an error or the first and last pictures are the same. Looked at on 2026-11-25 (build 49):",
    pictures=[
        ("lesson-n1-walk-1", "frame 60 (W held since frame 30): the orange-and-purple mannequin walks across the green floor towards the five orange steps, the camera close behind it"),
        ("lesson-n1-walk-2", "frame 200: the mannequin is on the steps, part of the way up, the camera following behind and above"),
        ("lesson-n1-walk-3", "frame 330 (W let go at frame 226): the mannequin stands on the top step, feet on the step top: the steps lifted it up"),
    ],
    read=[
        "- `start1()` is the first chain (**When the game starts**). `node.makeBox(...)` is **Make a box**: place, size, colour, and whether it stays put.",
        "- `for i3 = 1, ... do ... end` is **Do it again**: `i3` is its **Count**. Each step's height is `i3 * 0.2`, how far up it sits `i3 * 0.1`, how far along `-3 - (i3 * 0.8)`: the same numbers as Lesson 1's typed `for` loop.",
        "- `remember(me, \"man\", n12)` is **Remember**; `recall(me, \"man\", 0)` is **Remembered** (the `0` is its *Else*, used before anything was remembered).",
        "- `hook.Add(\"Think\", ..., function(dt) ... end)` is **Every frame**; `dt` is its **Seconds**.",
        "- `node.walkDirection()` is **Walk direction (W A S D)**; `node.walkModel(model, direction, 3, dt)` is **Walk a model on the ground** (the `3` is its **Speed**); `node.playClip(..., \"Walk_Loop\", true)` is **Play animation**; `node.cameraBehind(...)` is **Camera follows**.",
        "- The `-- Make a box`, `-- If` comments name the node each line came from. Change the graph, not this text: it is made again every time.",
    ],
    m1_take="Take off the wire between **Every frame** and **Walk a model on the ground**: **Alt+click** it (or right-click it).",
    m1_who="**Walk a model on the ground**, **If**, both **Play animation** nodes and **Camera follows**",
    m1_effect="Press **Play**: you see the floor and the steps from a camera that stays where it is (the mannequin may be out of view), and **W** does nothing.",
    m1_fix="Drag a wire from **Every frame** to **Walk a model on the ground** again. The bulbs go out.",
    m2_do="Click the box next to **Speed** on **Walk a model on the ground** and type `fast` instead of `3`.",
    m2_plain="*Speed wants a number, and `fast` is words.*",
    m2_fix="Type `3` again. The red goes away.",
    m3_do="Drag from the **More?** pin of **Is more than** (a yes/no) to the **Direction** pin of **Walk a model on the ground** (a place).",
    m3_why="The editor does not let a yes/no into a place slot.",
    have="A Blank project with one graph, `graphs/walk.graph.json`: a floor, five steps, a mannequin that walks, climbs the steps, animates and is followed by the camera, with no typed code. Built by mouse on build 49.",
    missing=[
        "- **No jumping, no gravity you can steer.** The mannequin climbs steps up to half a metre and stops at walls, but there is no jump node for a 3D model.",
        "- **Remember instead of a variable.** The Node Graph tab's inspector can now make variables (nodes bundle 2), but this lesson keeps **Remember** / **Remembered**: one name, no setting up.",
        "- **2D** is partly there (sprites, bodies, 2D camera), but not the dungeon: [Lesson 2](lesson-n2-top-down-nodes.md) shows how far the nodes get towards a dungeon game, in 3D seen from above.",
    ],
)

N2 = dict(
    reload_note="**[theory]** for this lesson: seen in Lesson 3 of this series, which writes text the same way.",
    prefix="dungeon", nodes="dungeon.nodes.json", mistake_prefix="dungeon.", file="dungeon", page="lesson-n2-top-down-nodes.md",
    title="Series 2, lesson 2: a dungeon room seen from above, with nodes (as far as they go today)",
    intro=[
        "This is the node-editor twin of [Lesson 2](lesson-2-top-down.md), **with an honest difference**: the editor now has 2D sprite and body nodes, but no node",
        "for the dungeon itself (`twod.dungeon`: its rooms, coins and enemies) and its 2D bodies always fall, so a top-down game can not be wired in 2D yet (gap G20).",
        "So this lesson builds the *same game idea* in 3D, **seen from above**: a room with walls, a door and five coins; a hero you walk with **W A S D** (the walls stop it);",
        "each coin disappears when you touch it and a line in the corner counts them; and the door only opens when you have all five and press **E**.",
        "Everything is nodes, no typed code. What the nodes can not do is listed at the end, so you know exactly where they stop.",
        "",
        "You start from an empty **Blank** project. Time: about 90 minutes (it is a big graph). No terminal.",
    ],
    groups={
        "The room": "The first chain runs once. It makes the floor, four walls and a door (boxes), builds a list of five coin places and remembers it, makes an empty list for the coin balls and remembers that too, makes a yellow ball at every coin place (**For each**) and keeps each ball in the balls list, then loads the mannequin, shows it at the near end of the room and remembers it.",
        "Walking": "The every-frame chain: **Walk a model on the ground** walks the hero the way the keys point, on the floor, and the walls stop it.",
        "Animation and the camera from above": "Still every frame: play the walk or idle animation, hold the camera 8 metres above the hero looking down at them (that is what makes it a top-down game), and show the line `Coins: 0` in the corner of the screen, which changes as you pick them up.",
        "Coins": "Still every frame, **Do it again** five times, once per coin. For each coin: if the hero is closer than 0.8 metres and that coin has not been taken yet, mark it taken (a remembered `c1`, `c2`...), take its ball away so it vanishes, and add one to the coins so far (a remembered `got`).",
        "The door": "Last, once per frame: if **E** was just pressed and the hero is within 2 metres of the door, check the coins: more than 4.5 (all five) shows `Level won!`; fewer shows `The door is locked: collect all 5 coins first!`. Both go to the same line of text, called `status`.",
    },
    clicked="**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-26 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the batch 54 editor, adding and typing at **57%** and moving the canvas with a right drag. The saved graph `graphs/dungeon.graph.json` matched this page (71 of 71 nodes, 93 of 93 wires, no wrong values; one wire was long enough that the test rolled out to 50% to drag it), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play **W** collected the five coins and **E** at the door showed **Level won!**. **[theory]**: the mistakes on purpose further down, and typing in the **Inspector** instead.",
    clicked_pictures=[
        ("lesson-n2-b54-graph", "The finished graph at 57% after Ctrl+S: No problems; the status line at the bottom names graphs/dungeon.graph.json"),
        ("lesson-n2-b54-play-start", "Play: Coins: 0, five coins in a line ahead of the mannequin"),
        ("lesson-n2-b54-play-coins", "After W: the coins gone, Coins: 5, the mannequin at the door"),
        ("lesson-n2-b54-play-won", "After E at the door: Level won!"),
    ],
    play="A cream floor with brown walls, a dark door at the far end, five yellow balls in a line and the mannequin at the near end, all seen from above, and `Coins: 0` in the top left corner. **W** walks the hero along the line of coins: each ball vanishes as you touch it and the line counts up. **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five.",
    run="A test script <!-- tools/lessons/check_node_lessons.py --> runs this graph too: in a Blank project, headless, with **W** held and then **E**. It fails if the run reports an error. The tape holds **W** for 1.5 s and presses **E** at frame 150, so the pictures show the whole game: the coins gone, the line `Coins: 5` and `Level won!`. **The rules themselves also (all five coins, E at the door, the door shut without them) are proven frame by frame by a second test <!-- NodeLesson.TheDungeonRulesWorkInTheLuaItBecomes -->** (coins vanish and count, `Level won!`, `The door is locked`), which plays the Lua the graph becomes. Looked at on 2026-11-25:",
    pictures=[
        ("lesson-n2-room-1", "frame 90 (W held since frame 30): the hero has walked along the line of coins towards the dark door; `Coins: 5` in the top left and all five coin balls gone"),
        ("lesson-n2-room-2", "frame 330 (E pressed at frame 150): the hero stands at the door, and the top left says `Coins: 5` and `Level won!`"),
    ],
    read=[
        "- The first chain is `start1()`: `node.makeBox(...)` for the floor, the walls and the door; `node.listAdd(node.newList(), ...)` builds the coin list one place at a time; `remember(me, \"coins\", ...)` keeps it; the `for _, it21 in ipairs(...)` loop is **For each**.",
        "- `hook.Add(\"Think\", ...)` is **Every frame**. `node.cameraLook(modelPosition + Vec(0, 8, 0.5), modelPosition)` is **Camera looks from**: 8 metres up, half a metre back, looking at the hero.",
        "- `for i42 = 1, 5 do ... end` is **Do it again**, and `i42` is the number of the coin. `(\"c\" .. tostring(i42))` is **Join words**: the name `c1`, `c2`... under which each taken coin is remembered.",
        "- `node.walkModel(...)` is **Walk a model on the ground**; `node.removeBody(...)` is **Remove a box or ball** (it takes the coin's ball away); `node.hudText(\"coins\", ...)` is **Show text on screen**: the same name changes the same line.",
        "- `recall(me, \"got\", 0) > 4.5` is **Is more than** on the coins so far: more than 4.5 means all five. `node.keyPressed(\"E\")` is **Key was just pressed**.",
        "- You will see the same `if ... then ... else ... end` appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.",
    ],
    m1_take="Take off the wire between **Show text on screen (coins so far)** and **Do it again**: **Alt+click** it (or right-click it).",
    m1_who="**Do it again**, the coin **If**, **Remove a box or ball**, both **Remember** nodes, the door's two **If** nodes and both **Show text on screen** nodes",
    m1_effect="Press **Play**: the room and the hero are there and **W** works, but no coin ever vanishes and the door never answers.",
    m1_fix="Drag a wire from **Show text on screen (coins so far)** to **Do it again** again. The bulbs go out.",
    m2_do="Click the box next to **Times** on **Do it again** (labelled *once per coin*) and type `many` instead of `5`.",
    m2_plain="*Times wants a number, and `many` is words.*",
    m2_fix="Type `5` again. The red goes away.",
    m3_do="Drag from the **Both?** pin of **Both** (labelled *and all five coins*, a yes/no) to the **Radius** pin of **Make a ball** (labelled *the win signal*, a number).",
    m3_why="The editor does not let a yes/no into a number slot.",
    have="A Blank project with one graph, `graphs/dungeon.graph.json`, that plays the idea of Lesson 2 in 3D: a room with walls that stop you, five coins that vanish when touched and are counted on screen, and a door that opens only with all five. **[proven]** by a mouse run in batch 54.",
    missing=[
        "What Lesson 2 (typed) does that this one can not, and the gap each one is:",
        "",
        "| Lesson 2 has | Here | Why |",
        "|---|---|---|",
        "| The Kenney 2D art, tile pictures, **Make dungeon** | a 3D room of boxes | there are 2D nodes now (**Load a sprite sheet**, **Show a sprite**, **Make a 2D body**, **2D camera looks at**), but none gives the dungeon's rooms, coins and enemies, and a 2D body always falls, so it can not walk top-down (G20) |",
        "| Red beans that chase, sword, bow | not made | possible with lists of models and **For each** (the pieces exist: **For each**, **Walk a model on the ground**, **How far**), but it would double this lesson |",
        "| Words with the number of coins missing (\"Need 2 more coins\") | only `Coins: n` and the locked/won line | it would take another **If** with **Take away** and **Join words**; left out to keep the graph readable |",
        "",
        "Gaps G25 and G26 from the first version of this lesson are solved by nodes bundle 2, and G24 by bundle 3 (see [the gaps list](../lessons/EDITOR-GAPS.md)).",
    ],
)

N3 = dict(
    reload_note="**[proven]** here: seen in the batch 59 download; a fresh start with the wire off was checked without a mouse.",
    prefix="side", nodes="side.nodes.json", mistake_prefix="side.", file="side", page="lesson-n3-side-scroller-nodes.md", name="my_side_game",
    title="Series 2, lesson 3: a small 2D side game with nodes",
    intro=[
        "This is the node-editor twin of [Lesson 4](lesson-4-side-scroller.md), cut down to what the 2D nodes can do today: a green bean that **runs** and **jumps**,",
        "five coins that vanish and are **counted**, a red bean that sends you back to the start if you touch it, a camera that **follows** the bean, and Kenney's",
        "credit on the screen. Everything is nodes, no typed code.",
        "",
        "The ground is made by clicking in the 2D panel (the same **Make dungeon** as Lesson 4, in **Side-scroller** view). A node for tile maps is coming from the",
        "node builders and will replace the typed positions in this lesson; until then the bean's start, the coins and the red bean are typed places.",
        "",
        "You start from an empty **Blank** project. Time: about 90 minutes (it is a big graph). No terminal.",
    ],
    world=[
        *import_steps("`character_roundGreen.png` (the bean), `character_roundRed.png` (the red bean) and `tile_coin.png` (the coin)", "(folder `Tilesheet`) `tilesheet.png` (the tile sheet)"),
        "Only now press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the tab reads the list of pictures once, gap G78.)",
        "In **Tile picture**, click the **Picture** box, pick `assets/textures/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.",
        "Scroll to **Dungeon**. Click the round button **Side-scroller** beside **View**. Leave everything else as it is (**Seed** 1, **Floor tile** 1, **Wall tile** 7). Click **Make dungeon**: a row of chambers made of brown plank walls appears, with gravity on.",
        "Scroll the 2D tab back to the top and click **Save**. The ground is kept in `twod_project.json`. The first chamber has a flat floor at height 2 and the bean will start at 3.5 across.",
    ],
    groups={
        "The look": "The first chain runs once, when the game starts: the background colour, three sprite sheets (each picture is a sheet of one cell: 1 column, 1 row) and the Kenney credit as a line of text at the bottom of the screen.",
        "The hero and the red bean": "Still the start chain: a 2D body for the bean (a box that falls and slides along the walls), remembered under the name `hero`; its picture, remembered as `heroSprite`; the same for the red bean, but as a body that is *not solid*: it only senses touching.",
        "The coins": "Still the start chain: a list of five coin places, and two empty lists for the coins' bodies and pictures. **For each** coin place: make a body that is not solid, make its picture, and keep both numbers in their lists.",
        "Running and jumping": "The every-frame chain begins. **Run with a body** gives the bean the sideways speed the **move** controls ask for (A and D, the arrows or the stick), times 5. If **jump** (the space bar) was just pressed, **Jump with a body** throws the bean up, but only when it stands on the ground.",
        "The picture, the camera and the coin line": "Still every frame: the bean's picture is put where its body is (a picture does not follow a body by itself), the camera looks at the bean, and the line `Coins: n` is shown.",
        "Touching": "Still every frame, **Do it again** five times, once per coin. If the bean touches the coin and the coin is not taken yet: mark it taken, park the coin's body far away, take its picture away, add one to the coins so far.",
        "The red bean": "Last: if the bean touches the red bean, **Put a body at** sends it back to the start.",
    },
    play="The chamber of plank walls appears on a slate-blue background, the green bean stands on the floor, the red bean waits at the far end, the coins lie in a row, `Coins: 0` is at the top left and Kenney's credit low on the left. **A** and **D** (or the arrows) run, **Space** jumps; each coin vanishes when touched and the line counts up; touching the red bean sends the bean back to the start. ",
    run="A test script <!-- tools/lessons/check_node_lessons.py --> makes the ground with the same editor code that **Make dungeon** uses (a test writes the `twod_project.json`) <!-- TwoDFixtures -->, puts the graph in a Blank project, runs the game headless with an input tape (**D** held from frame 30 to 128, **Space** at frame 135) and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:",
    clicked="**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-25 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the build 50 editor. The pictures came in by dragging them onto the window (the **Import** button's own file window is **[theory]**; the download from kenney.nl was not tested). The saved graph `graphs/side.graph.json` matched this page (77 of 77 nodes, 103 of 103 wires, no wrong values), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play the bean walked right, picked up three coins (**Coins: 3**), jumped and walked back. Done again on 2026-11-26 in the batch 59 download (77 of 77 nodes, 103 of 103 wires), then the three mistakes: mistakes 2 and 3 **[proven]** as written; mistake 1 showed the hints, and showed that the running game breaks after the save (gap G97). **[theory]**: the red bean sending you home, and a pin fading while you drag.",
    clicked_pictures=[
        ("lesson-n3-b50-ground", "Make dungeon, Side-scroller view: chambers of plank walls in the game view"),
        ("lesson-n3-b50-graph", "The finished graph after Ctrl+S: No problems; the status line at the bottom names graphs/side.graph.json"),
        ("lesson-n3-b50-play-start", "Play: the green bean on the floor, five coins in a row, the red bean at the far end, Coins: 0"),
        ("lesson-n3-b50-play-coins", "After D: the camera followed the bean, three coins gone, Coins: 3; the white words have a dark edge"),
        ("lesson-n3-b50-play-jump", "Space: the bean in the air above the floor"),
        ("lesson-n3-b50-play-back", "After A: the bean walked back to the left; the red bean further off"),
    ],
    pictures=[
        ("lesson-n3-side-1", "frame 40: a floor of brown plank blocks on a slate-blue background; the green bean at the left, five coin discs in a row and the red bean at the far right; `Coins: 0` top left, Kenney's credit bottom left"),
        ("lesson-n3-side-2", "frame 100 (D held since frame 30): the camera has followed the bean along the floor; `Coins: 3`, two coin discs still ahead, the red bean beyond them"),
        ("lesson-n3-side-3", "frame 150: `Coins: 5`; the bean is in the air, jumping (Space at frame 135) beside the red bean, which it has not touched"),
    ],
    read=[
        "- `node.twodAtlas(...)` is **Load a sprite sheet**, `node.twodBody(pos, size, solid)` is **Make a 2D body**, `node.twodSprite(...)` is **Show a sprite**; they give back numbers that the graph remembers.",
        "- `node.twodRun(body, speed)` is **Run with a body**: it only sets the sideways speed and leaves falling alone. `node.twodJump(body, 9)` is **Jump with a body**: it does nothing in the air.",
        "- `node.actionPressed(\"jump\")` is **Action was just pressed**; `node.stick(\"move\")` is **Stick or arrows of an action**: `move` and `jump` are controls every game already has.",
        "- `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at** (10 is how many units fit top to bottom).",
        "- `node.twodTouching(a, b)` is **Two bodies touch**: yes when the bean overlaps a body that is not solid, such as a coin.",
        "- `node.twodMoveBody(hero, Vec(3.5, 2.5, 0))` is **Put a body at**. A taken coin's body is put at `-100, -100` instead of being removed, because removing a body is not possible yet (gap G19).",
        "- The same `if ... else ... end` appears twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.",
    ],
    m1_take="Take off the wire between **Every frame** and **Run with a body**: **Alt+click** it (or right-click it).",
    m1_who="all of the every-frame chain: the jump, the picture, the camera, the coin line, the coins and the red bean",
    m1_effect="Press **Play**: the chamber, the bean and the coins are there, but **A**, **D** and **Space** do nothing, nothing counts and the red bean does nothing.",
    m1_fix="Drag a wire from **Every frame** to **Run with a body** again. The bulbs go out.",
    m2_do="Click the box next to **Speed** on **Jump with a body** and type `high` instead of `9`.",
    m2_plain="*Speed wants a number, and `high` is words.*",
    m2_fix="Type `9` again. The red goes away.",
    m3_do="Drag from the **Touching** pin of **Two bodies touch (hero and this coin)** (a yes/no) to the **Across** pin of **Run with a body** (a number).",
    m3_why="The editor does not let a yes/no into a number slot.",
    have="A Blank project with the ground from the 2D panel and one graph, `graphs/side.graph.json`: a bean that runs and jumps with the Kenney art, five coins that vanish and count, a red bean that sends you home, a following camera and the credit on screen. Built by mouse on build 50.",
    missing=[
        "What Lesson 4 (typed) does that this one can not, and the gap each one is (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):",
        "",
        "| Lesson 4 has | Here | Why |",
        "|---|---|---|",
        "| The dungeon's start, coins and enemies come from `twod.dungeon` | typed places | no node gives the dungeon (G30); the tile map node that is coming is the first step |",
        "| Platforms and a floor from tiles | the ground comes from the 2D panel | **Make a 2D body** always falls: no `stays put` choice, so a floor can not be made from bodies (G31) |",
        "| Smooth, un-jagged pictures | the pictures are drawn with the plain filter | **Load a sprite sheet** has no `smooth` choice (G32) |",
        "| Sword, bow, spear; jump on the red bean to beat it; red beans that chase | not made | pieces exist (**For each**, **Run with a body**, **Speed of a body**), but it would double this lesson |",
        "| A body goes away when beaten | the body is parked far away | `twod.remove` can not take a body away, and a body and a sprite can share one number (G19) |",
        "| A picture that follows its body | **Move a sprite** every frame | **Show a sprite** has no `follow this body` choice (G33) |",
    ],
)

N4 = dict(
    reload_note="**[theory]** for this lesson: seen in Lesson 3 of this series, which writes text the same way.",
    prefix="iso", nodes="iso.nodes.json", mistake_prefix="iso.", file="iso", page="lesson-n4-isometric-nodes.md", name="my_iso_game",
    title="Series 2, lesson 4: the isometric game with nodes",
    intro=[
        "This is the node-editor twin of [Lesson 3](lesson-3-isometric.md): the real isometric dungeon from the 2D panel, a green bean that **walks on the dungeon's flat grid and is stopped by the walls**",
        "while it is **drawn on the diamond**, red beans placed where the dungeon puts them, five coins that vanish and are **counted**, a door that needs all five and **E**, a camera that follows,",
        "a **sword** held in front of the bean and an **arrow** (J) that flies the way it faces, both pointing along the diamond, a camera that follows, and Kenney's credit on the screen. Everything is nodes, no typed code. The red beans only stand there (see the end).",
        "",
        "**How the two grids fit.** The dungeon has a flat grid, where the walls are and where the bean's body lives, and the diamond picture drawn from it. A body walks on the flat grid; the node",
        "**Isometric screen place** turns a place on the grid into where it is *drawn* (across = column + row, up = (row - column) / 2 - Lift; the Lift of 18 is half the dungeon's height, 36 tiles here).",
        "So every picture is put at the screen place of its grid place, and everything that *touches* things (walls, coins, the door) is done on the grid.",
        "",
        "The ground is the isometric dungeon from the 2D panel, as in Lesson 3. You start from an empty **Blank** project. Time: about 2 hours (it is the biggest graph yet). No terminal.",
    ],
    world=[
        *import_steps("`tile_coin.png` (the coin) and `tile_door.png` (the door)", "`tilesheet.png` (folder `Tilesheet`), `green_character.png` and `red_character.png` (folder `PNG/Default (64px)/Characters`), `weapon_sword.png` and `weapon_arrow.png` (folder `PNG/Default (64px)/Items`)"),
        "Only now press **Ctrl+Shift+P**, type `2D` and press **Enter**. The **2D** tab opens at the bottom. (Import first: the tab reads the list of pictures once, gap G78.)",
        "In **Tile picture**, click the **Picture** box, pick `assets/textures/tilesheet.png`, leave **Tile size** at 64 and click **Add tile picture**.",
        "Scroll to **Dungeon**. Click the round button **Isometric** beside **View**. Leave everything else as it is (**Seed** 1, **Enemies per room** 2, **Coins** 5, **Floor tile** 1, **Wall tile** 7). Click **Make dungeon**: a diamond of rooms appears.",
        "Scroll the 2D tab back to the top and click **Save**. The ground is kept in `twod_project.json`: the nodes below ask it where the bean starts, where the coins and the red beans are and where the door is, so nothing about this dungeon is typed in the graph.",
    ],
    groups={
        "The look": "The first chain runs once, when the game starts: the background colour, four sprite sheets (`Smooth` is on: hand-drawn pictures look better blended) and the Kenney credit as a line of text at the bottom of the screen.",
        "The hero, the door and the red beans": "Still the start chain: **Make a 2D body** at the dungeon's start with **Gravity** 0 (a body that falls would fall off the map: from above nothing falls) and its picture at the screen place of the start. The door's picture is at the screen place of **Where the dungeon ends**. **For each** place in **Enemy places of a dungeon** a red bean's picture is made.",
        "The coins": "Still the start chain: **Coin places of a dungeon** are remembered; **For each** one a coin picture is made at its screen place, and its number is kept in a list.",
        "Walking on the grid, walls stop the bean": "The every-frame chain begins. The arrows the **move** controls point (A D W S, the arrows or the stick) times 4 give the body's speed across and up, and **Move a body** sets it. The engine does the rest: the walls of the dungeon's grid stop the body and let it slide along them.",
        "The picture, the camera and the coin line": "Still every frame: **Where is the body** says where the bean is on the grid; **Isometric screen place** says where that is drawn; the bean's picture is put there, leaned a little with the way it walks (**Turn a sprite**, in degrees), the camera looks there, and the line `Coins: n` is shown.",
        "The sword and the arrow": "Still every frame. First **which way the bean faces** is remembered whenever the arrows point anywhere. The **sword** is put 0.6 in front of the bean (at the screen place of that grid place) and turned with **Isometric angle of a direction**: that node says how a direction on the grid looks on the diamond, in degrees (0 right, 90 up); Kenney's sword points up, so 90 is taken away. **J** shoots an arrow when none is in the air: its place and direction are remembered, its picture is made (the sheet's name is typed: it was loaded when the game started) and its life is set to 1 second. While the arrow lives it flies 12 metres a second along its direction on the grid, is drawn at the screen place, turned the same way as the sword, ages, ends when the cell it is in is a wall (**Tile of a map** says so) and has its picture taken away when its time is up.",
        "Touching": "Still every frame, **Do it again** once per coin (how many coins there are is **How many in a list**): if the bean is closer than 0.8 metres to the coin's place on the grid and the coin is not taken yet, mark it taken, take its picture away and add one to the coins so far.",
        "The door": "Last: if **E** was just pressed and the bean is within 2 metres of the door on the grid, check the coins: more than 4.5 shows `Level won!`, fewer shows `The door is locked: collect all 5 coins first!`.",
    },
    play="The diamond dungeon appears on a slate-blue background, the green bean in the first room, red beans in the other rooms, `Coins: 0` at the top left and Kenney's credit at the bottom left. **A D W S** (or the arrows) walk the bean along the grid, so it moves diagonally on the screen, and the walls stop it; each coin vanishes when touched and the line counts up; **E** at the door says `The door is locked...` with fewer than five and `Level won!` with all five. **[theory]** for the clicks; the game itself is proven below.",
    run="A test script <!-- tools/lessons/check_node_lessons.py --> makes the isometric dungeon with the same editor code that **Make dungeon** uses, works out a walk over it (a path search over the dungeon's floor cells: the five coins, nearest first, then the door), plays it as an input tape (each step is 15 game frames, so a busy computer changes nothing), presses **E** at the door and fails on an error or when the first and last pictures are the same. Looked at on 2026-11-25:",
    clicked="**[proven]** every step from the launcher to **Ctrl+S** and **Play**: on 2026-11-26 a test that points, clicks and types inside the editor (not with a physical mouse) did them in this order in the batch 56 editor, adding and typing at **57%**; two long wires needed 50%. The pictures came in by dropping them onto the window. The saved graph `graphs/iso.graph.json` matched this page (135 of 135 nodes, 182 of 182 wires), **Problems** showed 0 errors and 0 warnings before and after Play, and in Play **D** and **W** walked the bean, the camera followed it and **J** shot; the pictures were looked at. **[theory]**: collecting coins and the door by hand, and the mistakes on purpose further down.",
    clicked_pictures=[
        ("lesson-n4-b56-graph", "The finished graph after Ctrl+S, in the batch 56 editor"),
        ("lesson-n4-b56-play-start", "Play: the bean in the first room of the diamond, Coins: 0, Kenney's credit"),
        ("lesson-n4-b56-play-walked", "After D and W: the camera followed the bean to the corridor; two red beans in the next room"),
    ],
    pictures=[
        ("lesson-n4-iso-1", "frame 40: the first room of the isometric dungeon on a slate-blue background, the green bean in it with a sword held ahead of it pointing along the room, a red bean at the edge; `Coins: 0` top left, Kenney's credit bottom left"),
        ("lesson-n4-iso-2", "after the first coin: the bean has turned and its sword points the other way along the diamond; two red beans stand in the room ahead"),
        ("lesson-n4-iso-3", "J pressed: an arrow flies away from the bean along the diagonal of the diamond, turned to point the way it goes, over the cream floor of a corridor"),
        ("lesson-n4-iso-4", "after the third coin: the camera has followed the bean through the dungeon's corridors; a coin disc is still on the floor and red beans stand around; the sword points the way it walks. The white `Coins: 3` is hard to read over the cream floor (gap G79)"),
        ("lesson-n4-iso-5", "after E at the door: `Coins: 5` and `Level won!` top left; the door stands in its diamond room with red beans in the room"),
    ],
    read=[
        "- `node.dungeonStart(\"dungeon\")`, `node.dungeonCoins(\"dungeon\")`, `node.dungeonEnemies(\"dungeon\")` and `node.dungeonExit(\"dungeon\")` are the four **dungeon** nodes: places, and lists of places for **For each**.",
        "- `node.twodBody(pos, size, true, false, 0)` is **Make a 2D body**: the last number is its **Gravity**, 0. `node.twodMove(body, across, up)` is **Move a body**.",
        "- `node.isoAngle(direction)` is **Isometric angle of a direction**; the sword and the arrow are turned to that angle minus 90. `node.listGet`, `remember`/`recall` keep the arrow's place, direction and life between frames.",
        "- `node.isoScreen(place, 18)` is **Isometric screen place**; `node.twodSpriteAt(...)` is **Move a sprite**; `node.twodSpriteTurn(sprite, degrees)` is **Turn a sprite**; `node.twodCamera(position, 10)` is **2D camera looks at**.",
        "- `(node.listGet(...) - node.twodBodyPosition(hero)):length() < 0.8` is **How far** and **Is less than** on the flat grid: all the touching is done on the grid, only the pictures use the diamond.",
        "- The same `if ... else ... end` can appear twice in the every-frame part: the editor repeats what comes after a fork in both of its ways. That is normal.",
    ],
    m1_take="Take off the wire between **Every frame** and **Move a body**: **Alt+click** it (or right-click it).",
    m1_who="the whole every-frame chain: the move, the picture, the camera, the coin line, the coins and the door",
    m1_effect="Press **Play**: the dungeon, the bean and the coins are there, but the bean does not move, nothing counts and **E** does nothing.",
    m1_fix="Drag a wire from **Every frame** to **Move a body** again. The bulbs go out.",
    m2_do="Click the box next to **B** on the **Times** node labelled *metres a second across* and type `fast` instead of `4`.",
    m2_plain="*B wants a number, and `fast` is words.*",
    m2_fix="Type `4` again. The red goes away.",
    m3_do="Drag from the **Less?** pin of **Is less than (close to the coin)** (a yes/no) to the **Left (pixels)** pin of **Show text on screen (won)** (a number).",
    m3_why="The editor does not let a yes/no into a number slot.",
    have="A Blank project with the isometric dungeon from the 2D panel and one graph, `graphs/iso.graph.json`: a bean that walks on the grid, is stopped by the walls and is drawn on the diamond, red beans where the dungeon puts them, five coins that vanish and count, a door that needs all five and E, a following camera and the credit on screen. **[theory]** for the clicks, proven for the graph.",
    missing=[
        "What Lesson 3 (typed) does that this one can not (all for the node builders; see [the gaps list](../lessons/EDITOR-GAPS.md)):",
        "",
        "| Lesson 3 has | Here | Why |",
        "|---|---|---|",
        "| Red beans that chase, a bow in hand, a spear, arrows that hit red beans | a sword for show and one arrow at a time; the red beans only stand | the pieces exist (**For each**, **How far**, **Move a body**, lists of arrows) but it would double this lesson |",
        "| Red beans hit you | not made | no health, as in Lesson 3 |",
    ],
)

PAGES = [N1, N2, N3, N4]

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
