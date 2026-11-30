#!/usr/bin/env python3
"""Pictures for the beginner lessons (docs/manual/lesson-*.md), made by clicking like a person.

    tools/editor/lessons_shots.py LESSON OUT_DIR --uitest DIR --root DIR --repo SCRATCH

LESSON is 0, 1 or 3 (lesson 2 is a long build; see docs/lessons/EDITOR-GAPS.md for what stops it).
It uses the editor UI test harness (tools/editor/uitest: kkui.py and driver.py's Session, lock and DP-3 rule),
so every click is real input at a control that is under the pointer. Run it through the same wrapper as
uitest/run.sh (ws7.sh keeps the window on DP-3). One mouse user at a time: it takes /tmp/khy-mouse.lock.

Pictures are named lessonN-STEP.png, labelled "driver-clicked" in the lessons. A step that a person could not
do (no such control, covered, nothing changed) is written to OUT_DIR/gaps.json with the reason, for
docs/lessons/EDITOR-GAPS.md. Nothing is skipped silently.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import signal
import sys


OPENED = []  # programs started by Open in editor: closed when the run ends


class Run:
    def __init__(self, ed, out, lesson):
        self.ed, self.out, self.lesson, self.gaps = ed, pathlib.Path(out), lesson, []
        self.n = 0

    def banner(self, text):
        """The on-screen "this is a test" line (kkui.Editor.banner, builds with the test banner only; older builds do nothing)."""
        b = getattr(self.ed, "banner", None)
        if b:
            try:
                b("lessons_shots - " + text)
            except Exception:
                pass

    def shot(self, name):
        self.banner("picture: " + name)
        self.n += 1
        src = self.ed.shot(f"lesson{self.lesson}-{name}")
        dst = self.out / f"lesson{self.lesson}-{self.n:02d}-{name}.png"
        shutil.move(str(src), dst)
        print("picture", dst, flush=True)
        return dst

    def gap(self, step, expected, actual):
        self.gaps.append({"lesson": self.lesson, "step": step, "expected": expected, "actual": actual})
        print("GAP", step, "-", actual, flush=True)

    def click(self, text, window=None, kind=None, double=False, exact=True, step=None):
        self.banner("click " + (step or text))
        fr = self.ed.frame()
        hits = fr.find(text=text, window=window, kind=kind, exact=exact)
        if not hits:
            self.gap(step or f"click '{text}'", f"a control named '{text}' on screen",
                     "no such visible control (names seen: " + ", ".join(sorted({i.text for i in fr.dedup() if i.visible and i.text})[:25]) + ")")
            return False
        ok, why = self.ed.click(hits[0], double=double)
        if not ok:
            self.gap(step or f"click '{text}'", "the control can be pressed", why)
        return ok

    def wait_text(self, text, seconds=15):
        got, _ = self.ed.wait_for(lambda fr: fr.find(text=text, exact=False), seconds)
        return bool(got)


def lesson0(r):
    r.shot("projects-page")
    if r.click("Starter Game", exact=False, step="pick a project in the list"):
        r.ed.settle(10)
        r.shot("project-picked")
    if r.click("Open in editor", step="press Open in editor on a project that is not built yet"):
        r.ed.settle(60)
        r.shot("open-in-editor")
    # the lesson's own steps: View menu > Files, then the cube icon (Assets), then the first icon (Scene)
    if r.click("View", step="open the View menu") and r.click("Files", step="View > Files"):
        r.ed.settle(20)
        r.shot("left-files")
    for label in ("Assets", "Scene"):
        if r.click(label, step=f"click {label} in the left bar"):
            r.ed.settle(20)
            r.shot(f"left-{label.lower()}")


def lesson1(r):
    r.shot("projects-page")
    if not r.click("New game", step="click New game next to the search box"):
        return
    r.ed.settle(10)
    r.shot("new-game-box")
    # the name box is the grey field under the New game note: a person points at it and clicks
    r.ed.click_at(890, 132)
    r.ed.type("my_first")
    r.ed.settle(5)
    r.shot("name-typed")
    if r.click("Make", step="press Make"):
        r.ed.settle(30)
        r.shot("game-made")
    r.gap("open the new game and drag a character in",
          "double-click my_first: it starts in the editor",
          "a new game must be built first (./khy build my_first); the editor has no Build button here (confirm by hand)")


def lesson1b(r):
    """Lesson 1 after Make: open a BUILT project (the template, program starter_game), drag a character in,
    move it, Play. The opened project is a second program: its live link is on the next free port."""
    import kkui
    first = r.ed.port
    r.click("Starter Game", exact=False, step="pick Starter Game in the list")
    r.ed.settle(10)
    if not r.click("Open in editor", step="press Open in editor"):
        return
    child = None
    import time
    t = time.time()
    while time.time() - t < 180 and child is None:
        for port in range(7350, 7440):  # the live link starts at 7357 when KHY_LIVE=1 (seen 2026-11-24)
            if port == first:
                continue
            e = kkui.Editor(port, r.out)
            if e.alive():
                child = e
                break
        time.sleep(1)
    if child is None:
        r.gap("open the project", "the project opens with the editor around it", "no second editor came up in 3 minutes")
        return
    r.ed = child
    import re
    import subprocess
    out = subprocess.run(["ss", "-ltnp"], capture_output=True, text=True).stdout
    m = re.search(rf"127\.0\.0\.1:{child.port}\b.*pid=(\d+)", out)
    if m:
        OPENED.append(int(m.group(1)))
    child.settle(120)
    r.shot("opened")
    fr = child.frame()
    print("items after open:", sorted({i.text for i in fr.dedup() if i.visible and i.text})[:60], flush=True)
    if r.click("Assets", step="click the Assets icon"):
        child.settle(40)
        r.shot("assets-view")
        fr = child.frame()
        print("assets items:", sorted({i.text for i in fr.dedup() if i.visible and i.text})[:80], flush=True)


def lesson3(r):
    r.shot("start")
    if r.click("File", step="open the File menu"):
        r.ed.settle(5)
        r.shot("file-menu")
        if r.click("Export Game", step="choose File > Export Game", exact=False):
            r.ed.settle(15)
            r.shot("export-window")
            fr = r.ed.frame()
            names = sorted({i.text for i in fr.dedup() if i.visible and i.window.lower().startswith("export") and i.text})
            print("export window controls:", names, flush=True)
            if not any("include" in n.lower() for n in names):
                r.gap("tick Include assets in the Export window", "a checkbox about including art and sounds",
                      "none in the window: " + ", ".join(names))


def open_starter(r):
    """Pick Starter Game, press the real Open in editor, and drive the program it starts (second live link). False when it fails."""
    import re
    import subprocess
    import time
    import kkui
    first = r.ed.port
    r.click("Starter Game", exact=False, step="pick Starter Game in the list")
    r.ed.settle(10)
    if not r.click("Open in editor", step="press Open in editor"):
        return False
    child = None
    t = time.time()
    while time.time() - t < 180 and child is None:
        for port in range(7350, 7440):
            if port == first:
                continue
            e = kkui.Editor(port, r.out)
            if e.alive():
                child = e
                break
        time.sleep(1)
    if child is None:
        r.gap("open the project", "the project opens with the editor around it", "no second editor came up in 3 minutes")
        return False
    r.ed = child
    out = subprocess.run(["ss", "-ltnp"], capture_output=True, text=True).stdout
    m = re.search(rf"127\.0\.0\.1:{child.port}\b.*pid=(\d+)", out)
    if m:
        OPENED.append(int(m.group(1)))
    child.settle(120)
    return True


def click_at_item(r, text, window=None, step=None, exact=True):
    return r.click(text, window=window, step=step, exact=exact)


def lesson2d(r):
    """The 2D panel's new tools: Tile picture and New tilemap (G1, G2)."""
    if not open_starter(r):
        return
    two_d_steps(r)


def two_d_steps(r, undo=True, final="Top-down"):
    """The 2D panel in an open editor: palette 2D, Tile picture, New tilemap, Dungeon, Save, Undo."""
    ed = r.ed
    r.shot("opened")
    if not r.click("View", step="open the View menu"):
        return
    ed.settle(5)
    r.shot("view-menu")
    fr = ed.frame()
    print("view menu:", sorted({i.text for i in fr.dedup() if i.visible and i.popup and i.text}), flush=True)
    if not fr.find(text="2D", popup=True):
        r.gap("View > 2D", "a 2D entry in the View menu", "the View menu has no 2D entry; it opens only from the command box (Ctrl+Shift+P, type 2D)")
        r.click("View", step="close the View menu again")
        ed.settle(5)
        ed.key("p", "ctrl", "shift")
        ed.settle(10)
        ed.type("2D")
        ed.settle(10)
        r.shot("palette-2d")
        ed.key("Return")
    else:
        r.click("2D", step="View > 2D")
    ed.settle(30)
    # a person drags the top edge of the bottom panel up to give the 2D panel room
    ed.drag(940, 744, 940, 470)
    ed.settle(20)
    r.shot("2d-empty")
    # the panel starts with its tools showing (nothing to paint yet): Tile picture, then New tilemap
    fr = ed.frame()
    print("2D items:", sorted({i.text for i in fr.dedup() if i.visible and i.text})[:80], flush=True)
    r.shot("2d-tools")
    # Tile picture: pick the picture in the list, leave the tile size at 64, Add.
    # The probe lists buttons and list rows but not boxes (gap G11): a person points at the Picture box, two rows above Add tile picture.
    smooth = ed.frame().find(text="Smooth")   # the Picture box is the row two above the Filter row (Smooth / Pixel)
    if smooth:
        x, y = smooth[0].centre
        ed.click_at(1000, y - 58)
        ed.settle(10)
        r.shot("picture-list")
        pics = sorted({i.text for i in ed.frame().dedup() if i.visible and i.popup and i.text})
        print("picture list:", pics, flush=True)
        if pics:
            r.click(pics[0], step="pick the tile sheet in the list")
            ed.settle(20)
            r.shot("picture-picked")
    if r.click("Add tile picture", step="press Add tile picture"):
        ed.settle(20)
        r.shot("picture-added")
    # the panel is low: scroll it down to New tilemap, like a person with the mouse wheel
    used = 0
    for dy in (-8, 8):
        if ed.frame().find(text="Make tilemap"):
            break
        ed.wheel(940, 900, dy)
        ed.settle(10)
        used = dy
    r.shot("scrolled")
    if r.click("Make tilemap", step="press Make tilemap"):
        ed.settle(30)
        r.shot("tilemap-made")
    # Dungeon: once a map exists the tools sit in a folded section at the bottom of the 2D panel
    for _ in range(8):
        if ed.frame().find(text="Tile pictures, tilemaps and dungeons"):
            break
        ed.wheel(940, 700, used or -8)
        ed.settle(8)
    if r.click("Tile pictures, tilemaps and dungeons", step="open the section Tile pictures, tilemaps and dungeons"):
        ed.settle(15)
        for _ in range(8):
            if ed.frame().find(text="Make dungeon"):
                break
            ed.wheel(940, 700, used or -8)
            ed.settle(8)
        r.shot("dungeon-section")
        print("dungeon controls:", sorted({i.text for i in ed.frame().dedup() if i.visible and i.text}), flush=True)
        for view in ("Top-down", "Isometric", "Side-scroller"):
            if view != "Top-down":
                r.click(view, step=f"choose the view {view}")
                ed.settle(10)
            if r.click("Make dungeon", step=f"press Make dungeon ({view})"):
                ed.settle(60)
                r.shot("dungeon-" + view.lower())
    # Paint by hand: choose a tile in the palette, drag across the map in the panel.
    if r.click(final, step=f"choose the view {final} again"):
        ed.settle(5)
        r.click("Make dungeon", step=f"press Make dungeon ({final}) again")
        ed.settle(40)
    # Paint by hand: pick a tile in the palette (top of the panel), then drag across the map (bottom of the panel).
    for _ in range(12):
        if ed.frame().find(text="Save"):
            break
        ed.wheel(940, 700, -used or 8)
        ed.settle(8)
    r.shot("palette")
    ed.click_at(524, 573)  # the third tile of the palette
    ed.settle(10)
    r.shot("tile-picked")
    for _ in range(14):
        ed.wheel(940, 700, used or -8)
        ed.settle(4)
    r.shot("canvas")
    # the map in the panel is small: zoom it with the mouse wheel over it, then drag across it (the tile is laid along the stroke)
    ed.wheel(934, 1000, 6)
    ed.settle(10)
    r.shot("canvas-zoomed")
    ed.drag(800, 1000, 1070, 1000)
    ed.settle(15)
    r.shot("painted")
    # back to the top of the panel (opposite wheel turns), where Save and Undo are
    for _ in range(6):
        if ed.frame().find(text="Save"):
            break
        ed.wheel(940, 900, -used or 8)
        ed.settle(8)
    if r.click("Save", step="press Save"):
        ed.settle(30)
        r.shot("saved")
    saved = pathlib.Path("/tmp/khy-lessons-repo/games/template/twod_project.json")
    print("project file:", saved, "exists" if saved.exists() else "MISSING", flush=True)
    if saved.exists():
        import json
        j = json.loads(saved.read_text())
        print("project dungeons:", [(d["name"], len(d["roomList"]), len(d["enemyCells"]), len(d["coinCells"])) for d in j.get("dungeons", [])], flush=True)
        if not j.get("dungeons"):
            r.gap("Save keeps the dungeon in the project", "a dungeons entry in twod_project.json", "none after Make dungeon and Save")
    if not saved.exists():
        r.gap("Save keeps the tilemap in the project", "twod_project.json appears in the project folder", "no such file after Save")
    if undo and r.click("Undo", step="press Undo"):
        ed.settle(20)
        r.shot("undone")


def lessonB(r):
    """Exploring New project (the launcher's own page): what a beginner is offered."""
    ed = r.ed
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    r.shot("new-project")
    print("new project items:", sorted({i.text for i in ed.frame().dedup() if i.visible and i.text}), flush=True)
    for name in ("2D base",):
        if r.click(name, exact=False, step=f"pick the kit {name}"):
            ed.settle(15)
            r.shot("kit-2d-base")
            print("after kit pick:", sorted({i.text for i in ed.frame().dedup() if i.visible and i.text}), flush=True)


def find_child(r, first, needle):
    """The program Open started for the project whose folder name holds `needle` (a second live link, from port 7350 up).
    Other threads' editors answer on those ports too: only the one whose KHY_PROJECT_DIR names this project counts. None when none comes in 3 minutes."""
    import re
    import subprocess
    import time
    import kkui
    t = time.time()
    while time.time() - t < 180:
        listing = subprocess.run(["ss", "-ltnp"], capture_output=True, text=True).stdout
        # the opened project's program inherits the launcher's KHY_LIVE port (7600-7899, private to this run) or takes one from 7350 up;
        # only the program whose KHY_PROJECT_DIR names this project counts, so the launcher's own port is allowed too (it quits once the project opens)
        for port in list(range(first, first + 16)) + list(range(7350, 7440)):
            m = re.search(rf"127\.0\.0\.1:{port}\b.*pid=(\d+)", listing)
            if not m:
                continue
            try:
                env = open(f"/proc/{m.group(1)}/environ", "rb").read().decode(errors="replace")
            except OSError:
                continue
            if f"KHY_PROJECT_DIR=" in env and needle in env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0]:
                e = kkui.Editor(port, r.out)
                if e.alive():
                    OPENED.append(int(m.group(1)))
                    return e
        time.sleep(1)
    return None


def lessonK(r):
    """New project > 2D base > Make and open: the Kenney bean kit, its weapons by key."""
    import shutil
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)        # the Name box
    ed.type("kenney_beans")
    ed.settle(5)
    if not r.click("2D base", exact=False, step="pick the kit 2D base"):
        return
    ed.settle(10)
    r.shot("new-project-2d-base")
    import kkui
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass  # the launcher closes itself once the project opens in its own window
    child = find_child(r, first, "kenney_beans")
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return
    r.ed = ed = child
    ed.settle(150)
    r.shot("opened")
    fr = ed.frame()
    print("items:", sorted({i.text for i in fr.dedup() if i.visible and i.text})[:60], flush=True)
    # the editor holds the keys while it is on top: Play gives the game the window, the keys and the mouse (F2 comes back)
    r.click("Play", step="press the green Play button")
    ed.settle(60)
    r.shot("playing")
    # the weapons: 1 sword (in hand at the start), 2 bow, 3 spear; J attacks
    for key, name in (("1", "sword"), ("2", "bow"), ("3", "spear")):
        ed.key(key)
        ed.settle(30)
        r.shot("weapon-" + name)
        ed.key("j")
        ed.settle(6)
        r.shot("attack-" + name)
        ed.settle(30)
    ed.key("F2")
    ed.settle(30)
    r.shot("back-in-the-editor")


def lessonT(r):
    """New project > 2D top-down dungeon kit > the 2D panel's Tile picture and Make dungeon > Save > Play."""
    import kkui
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type("scribble_dungeon_top_down")
    ed.settle(5)
    if not r.click("top-down", exact=False, step="pick the kit 2D top-down dungeon"):
        return
    ed.settle(10)
    r.shot("new-project-kit")
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, "scribble_dungeon_top_down")
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return
    r.ed = child
    child.settle(150)
    r.shot("opened")
    two_d_steps(r, undo=False)   # the last dungeon made (top-down again) stays: the game plays in it
    r.click("Play", step="press the green Play button")
    r.ed.settle(90)
    r.shot("playing")
    import shutil


def lesson_code_blocks():
    """The Lua blocks of docs/manual/lesson-1-3d-base.md in order, up to (not including) the one that makes the deliberate mistake."""
    import re
    text = (pathlib.Path(__file__).resolve().parents[2] / "docs" / "manual" / "lesson-1-3d-base.md").read_text()
    blocks = [re.sub(r"^   ", "", b, flags=re.M) for b in re.findall(r"^ *```lua\n(.*?)\n *```", text, flags=re.S | re.M)]
    return blocks


def lessonL1(r):
    """Lesson 1 (coding), as a beginner does it: New project > Blank > Make and open > Code view > main.lua > type the lesson's code
    > Ctrl+S > Play > walk. Prints what it finds on screen at each stage (the lesson's names are [theory] until this run)."""
    import kkui
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type("my_first_3d")
    ed.settle(5)
    if not r.click("Blank", exact=False, step="pick the kit Blank"):
        return
    ed.settle(10)
    r.shot("new-project-blank")
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, "my_first_3d")
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return
    r.ed = ed = child
    ed.settle(150)
    r.shot("opened")
    print("items after open:", sorted({i.text for i in ed.frame().dedup() if i.visible and i.text})[:80], flush=True)
    # the Code view: the </> icon on the left edge
    if not (r.click("Code", step="click the Code view (the </> icon)") or r.click("</>", step="click the </> icon", exact=False)):
        return
    ed.settle(30)
    r.shot("code-view")
    print("items in the Code view:", sorted({i.text for i in ed.frame().dedup() if i.visible and i.text})[:80], flush=True)
    # the Files tree: assets, scripts (a folder, closed), game.json, README.md. Open scripts, then double-click main.lua.
    fr = ed.frame()
    print("left items:", sorted({(i.text, int(i.centre[0]), int(i.centre[1])) for i in fr.dedup() if i.visible and i.text and i.centre[0] < 520}), flush=True)
    game, readme = fr.find(text="game.json"), fr.find(text="README.md")
    if game and readme:
        gx, gy = game[0].centre
        sy = gy - (readme[0].centre[1] - gy)       # the scripts row sits right above game.json
        for dx in (0, -26):
            if ed.frame().find(text="main.lua"):
                break
            ed.click_at(gx + dx, sy)
            ed.settle(10)
    r.shot("scripts-open")
    print("after opening scripts:", sorted({(i.text, int(i.centre[0]), int(i.centre[1])) for i in ed.frame().dedup() if i.visible and i.text and i.centre[0] < 520}), flush=True)
    if not r.click("main.lua", step="double-click main.lua in the file list", double=True):
        return
    ed.settle(30)
    r.shot("main-lua-open")
    if ed.frame().find(text="No file open", exact=False):
        r.gap("open main.lua", "the file opens in the Code view", "the Code view still says No file open")
        return
    ed.click_at(900, 380)         # a click in the text puts the cursor there
    ed.settle(5)
    ed.key("a", "ctrl")
    ed.key("Delete")
    ed.settle(5)
    for n, block in enumerate(lesson_code_blocks()[:4]):
        ed.type(block + "\n\n")
        ed.settle(10)
        ed.key("s", "ctrl")
        ed.settle(30)
        r.shot(f"typed-{n + 1}")
    r.click("Play", step="press the green Play button")
    ed.settle(90)
    r.shot("playing")
    for _ in range(6):
        ed.key("w")
        ed.settle(20)
    r.shot("walked")
    ed.key("F2")
    ed.settle(30)
    r.shot("back-in-the-editor")


def lessonD(r, view, name):
    """Lesson 5 in one view: New project > Scribble Dungeon in three views > Make and open > the 2D panel (Tile picture, Dungeon with this View, Save) > Play."""
    import kkui
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type(name)
    ed.settle(5)
    if not r.click("three views", exact=False, step="pick the kit Scribble Dungeon in three views"):
        return
    ed.settle(10)
    r.shot("new-project-kit")
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, name)
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return
    r.ed = child
    child.settle(150)
    r.shot("opened")
    two_d_steps(r, undo=False, final=view)
    r.click("Play", step="press the green Play button")
    r.ed.settle(120)
    r.shot("playing")
    r.ed.settle(120)
    r.shot("playing-later")
    r.ed.key("F2")
    r.ed.settle(30)
    r.shot("back-in-the-editor")


def lessonD1(r):
    lessonD(r, "Top-down", "scribble_top_down")


def lessonD2(r):
    lessonD(r, "Isometric", "scribble_isometric")


def lessonD3(r):
    lessonD(r, "Side-scroller", "scribble_side")


class Lab:
    """Small helpers for the build b40 lessons (+ Add, Add component): find a control, read where an added thing is, type a number."""

    def __init__(self, r):
        self.r, self.facts, self.switching = r, [], False

    @property
    def ed(self):
        return self.r.ed

    def vis(self):
        return [i for i in self.ed.frame().dedup() if i.visible]

    def say(self, text):
        self.facts.append(text)
        print("FACT", text, flush=True)

    def dump(self, name):
        rows = [{"window": i.window, "label": i.label, "text": i.text, "kind": i.kind, "rect": list(i.rect), "popup": i.popup, "tip": i.tip[:160]} for i in self.vis()]
        (self.r.out / f"items-{name}.json").write_text(json.dumps(rows, indent=1))

    def lua(self, code):
        r = self.ed.ask("lua", code, timeout=20.0)
        return " ".join(str(x) for x in r.get("output", []))

    def where(self, inst=None):
        import re
        sel = str(inst) if inst else "editor.selected()"
        out = self.lua(f"local i = {sel}; local p = i and editor.where(i); if p then print('UT', i, p.x, p.y, p.z) else print('UT none') end")
        m = re.search(r"UT[\s,]+(\d+)(?:\.0)?[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)", out)
        return (int(m.group(1)), float(m.group(2)), float(m.group(3)), float(m.group(4))) if m else None

    def press(self, items, step, what, double=False):
        if not items:
            self.dump("missing-" + "".join(c if c.isalnum() else "-" for c in step)[:40])
            self.r.gap(step, what, "no such control on screen")
            return False
        self.r.banner(step)
        ok, why = self.ed.click(items[0], double=double)
        if not ok:
            self.r.gap(step, what, why)
        elif items[0].tip.startswith("Play the game on its own"):
            self.past_title()
        return ok

    def past_title(self):
        """Batch 58 on: the game's title menu waits for the first Play, and a player chooses Play on it (Enter). Older builds
        do not log the menu, and nothing is pressed."""
        self.ed.settle(60)
        said = [str(l.get("text")) for l in self.ed.log_lines(2000) if str(l.get("text")) in ("menu shown", "menu hidden")]
        if said and said[-1] == "menu shown":
            self.r.shot("play-title")
            self.ed.input([{"keydown": "Return"}, {"wait": 2}, {"keyup": "Return"}, {"wait": 30}])
            self.say("the title menu showed on Play: chose Play with Enter")

    def add(self, word, step):
        plus = [i for i in self.vis() if not i.popup and i.tip.startswith("+ Add")]
        if not self.press(plus, step, "a + (Add) button on the Scene tree"):
            return None
        self.ed.settle(12)
        self.r.shot(f"add-menu-{word.lower()}")
        if not self.press([i for i in self.vis() if i.popup and i.text.strip() == word], step, f"'{word}' in the Add menu"):
            return None
        self.ed.settle(40)
        got = self.where()
        self.say(f"+ Add > {word}: instance and place {got}")
        return got

    def triple(self, row):
        """The number boxes of the Inspector row whose boxes have this tip start (Position), left to right."""
        its = [i for i in self.vis() if "inspector" in i.window.lower() and not i.popup and i.kind not in ("button", "tree row", "tab", "menu")]
        rows = {}
        for i in its:
            rows.setdefault(round(i.centre[1] / 6), []).append(i)
        for key in sorted(rows):
            line = sorted(rows[key], key=lambda i: i.centre[0])
            if len(line) >= 3 and (row is None or any(row in i.tip for i in line)):
                return line[:3]
        return []

    def number(self, item, value, step):
        if item and os.environ.get("LESSONS_PRIVATE"):
            # Ctrl+click types in a box too, and does not depend on how fast the screen draws (a double click does, at a few frames a second)
            x, y = item.centre
            self.r.banner(step)
            self.ed.input([{"move": [x, y]}, {"wait": 3}, {"keydown": "Left Ctrl"}, {"wait": 2}, {"down": 1}, {"wait": 2}, {"up": 1}, {"wait": 2}, {"keyup": "Left Ctrl"}, {"wait": 3}])
        elif not self.press([item] if item else [], step, "a number box to type in", double=True):
            return False
        self.ed.settle(8)
        self.ed.key("a", "ctrl")
        self.ed.type(value)
        self.ed.key("Return")
        self.ed.settle(30)
        return True

    def field(self, name):
        """The Inspector's box for the row called `name` (its tip begins "name. ...")."""
        return [i for i in self.vis() if "inspector" in i.window.lower() and not i.popup and i.tip.startswith(name + ".")]

    def row(self, text=None, begins=None, ends=None):
        """Rows of the Scene tree by their name."""
        got = [i for i in self.vis() if i.window.lower().find("scene") >= 0 and not i.popup and i.centre[0] < 360 and i.centre[1] > 150
               and (text is None or i.text == text) and (begins is None or i.text.startswith(begins)) and (ends is None or i.text.endswith(ends))]
        return sorted(got, key=lambda i: -(i.rect[2] - i.rect[0]))

    def named(self, text, popup=None, window=None, exact=True):
        return [i for i in self.vis() if (i.text.strip() == text if exact else text in i.text) and (popup is None or i.popup == popup)
                and (window is None or window in i.window.lower())]

    def to_top(self):
        """The Inspector scrolled back to its first row."""
        insp = [i for i in self.vis() if "inspector" in i.window.lower()]
        if insp:
            self.ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 400, 40)
            self.ed.settle(10)

    def triples(self):
        """Every Inspector row of three number boxes, top to bottom (batch 56 on, a box's tip no longer names its row): in a
        thing's Placement the first is Position, the second Scale."""
        its = [i for i in self.vis() if "inspector" in i.window.lower() and not i.popup and i.kind not in ("button", "tree row", "tab", "menu", "section", "checkbox")]
        rows = {}
        for i in its:
            rows.setdefault(round(i.centre[1] / 6), []).append(i)
        return [sorted(rows[k], key=lambda i: i.centre[0])[:3] for k in sorted(rows) if len(rows[k]) >= 3]

    def scroll_to(self, text, step):
        """Scrolls the Inspector down until a control with this text shows."""
        for _ in range(8):
            if self.named(text, popup=False):
                return True
            insp = [i for i in self.vis() if "inspector" in i.window.lower()]
            if not insp:
                break
            x = sum(i.centre[0] for i in insp) / len(insp)
            self.ed.wheel(x, 500, -3)
            self.ed.settle(10)
        return bool(self.named(text, popup=False))

    def scroll_field(self, name):
        """The Inspector's box for the row `name`: from the top of the Inspector, scrolling down a little at a time until it shows."""
        insp = [i for i in self.vis() if "inspector" in i.window.lower()]
        if insp:
            self.ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 500, 40)
            self.ed.settle(10)
        for _ in range(12):
            got = self.field(name)
            if got:
                return got
            insp = [i for i in self.vis() if "inspector" in i.window.lower()]
            if not insp:
                break
            self.ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 500, -2)
            self.ed.settle(10)
        return self.field(name)

    def project_file(self, *parts):
        """A file of the project the opened editor works in (read only)."""
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        return pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0]).joinpath(*parts)

    def tint(self, rgb, step):
        """The Inspector's Tint row (three numbers beside the "0-1" button): types a colour."""
        if os.environ.get("LESSONS_NOTINT"):
            return False
        marks = [i for i in self.vis() if "inspector" in i.window.lower() and i.text == "0-1"]
        if not marks:
            self.scroll_field("Mass")
            marks = [i for i in self.vis() if "inspector" in i.window.lower() and i.text == "0-1"]
        if not marks:
            self.dump("no-tint")
            self.r.gap(step, "a Tint row in the Inspector", "not on screen")
            return False
        if os.environ.get("LESSONS_PICK"):   # the page: click the Tint colour and pick one (the swatch left of the 0-1 button)
            return self.pick_colour(marks[0], rgb, step)
        for n, value in enumerate(rgb):
            y = marks[0].centre[1]
            row = sorted((i for i in self.vis() if "inspector" in i.window.lower() and not i.popup and i.kind != "button" and abs(i.centre[1] - y) < 8
                          and i.centre[0] < marks[0].centre[0]), key=lambda i: i.centre[0])
            if len(row) < 3 or not self.number(row[n], value, step):
                return False
        return True

    def pick_colour(self, mark, rgb, step):
        """A colour picked by mouse in the picker the swatch opens: the hue bar, then the square, near the wanted colour; then a click outside."""
        import colorsys
        h, s, v = colorsys.rgb_to_hsv(*(float(x) for x in rgb))
        self.r.banner(step)
        self.ed.click_at(int(mark.rect[0] - 16), int(mark.centre[1]))
        self.ed.settle(15)
        part = {i.text: i for i in self.vis() if i.popup and i.text in ("sv", "hue")}
        if len(part) != 2:
            self.r.gap(step, "a colour picker opens from the Tint swatch", "no picker on screen")
            return False
        hx0, hy0, hx1, hy1 = part["hue"].rect
        self.ed.click_at(int((hx0 + hx1) / 2), int(hy0 + 2 + h * (hy1 - hy0 - 4)))
        self.ed.settle(8)
        x0, y0, x1, y1 = part["sv"].rect
        self.ed.click_at(int(x0 + 2 + max(s, 0.85) * (x1 - x0 - 4)), int(y0 + 2 + (1 - v) * (y1 - y0 - 4)))
        self.ed.settle(15)
        self.r.shot("picked-" + "-".join(str(x).replace(".", "_") for x in rgb))
        self.ed.click_at(600, 1068)   # the status bar: closes the picker
        self.ed.settle(15)
        still = [i for i in self.vis() if i.popup and i.text in ("sv", "hue")]
        self.say(f"{step}: picked by mouse (hue {h:.2f}, saturation {s:.2f}); the picker closed: {not still}")
        return True

    def type_box(self, step):
        """Opens the Rigid body's Type list: the box one row above Mass (the list box does not tell its name to the test link)."""
        mass = self.scroll_field("Friction")   # a Static body has no Mass row; Friction is always there
        if not mass:
            self.dump("no-mass")
            self.r.gap(step, "the Rigid body rows", "no Friction box on screen")
            return False
        self.r.banner(step)
        self.ed.click_at(mass[0].centre[0], mass[0].centre[1] - (58 if self.field("Mass") else 29))
        return True

    def rigid_body(self, step):
        self.scroll_to("Add component", step)
        if not self.press(self.named("Add component", popup=False), step, "'Add component' in the Inspector"):
            return False
        self.ed.settle(12)
        self.r.shot("component-menu")
        if not self.press(self.named("Rigid body", popup=True), step, "'Rigid body' in the Add component menu"):
            return False
        self.ed.settle(40)
        return True

    def play(self, tag, watch, step):
        """F5, pictures while it runs and the heights of the watched things, then F2."""
        play = [i for i in self.vis() if i.tip.startswith("Play the game on its own")]
        if not self.press(play, step, "the green Play button"):
            return
        samples = []
        import time
        for n, wait in enumerate((2, 10, 20, 40, 90, 120)):
            self.ed.settle(wait)
            row = [(name, (self.where(i) or (0, 0, None, 0))[2]) for name, i in watch]
            samples.append(row)
            if n in (0, 2, 5):
                self.r.shot(f"{tag}-playing-{n}")
        self.say(f"{tag}: heights while playing: " + " | ".join(", ".join(f"{a} y={b:.2f}" if b is not None else f"{a} ?" for a, b in row) for row in samples))
        self.ed.key("F2")
        self.ed.settle(40)
        self.r.shot(f"{tag}-back")
        self.say(f"{tag}: heights after F2: " + ", ".join(f"{a} y={(self.where(i) or (0, 0, float('nan'), 0))[2]:.2f}" for a, i in watch))


def pick_row(lab, name, step):
    """Clicks a Scene tree row by its icon end: the middle of a picked row is a rename box."""
    row = lab.row(text=name)
    if not row:
        lab.dump("no-row-" + name)
        lab.r.gap(step, f"a '{name}' row in the Scene tree", "no such row on screen")
        return False
    lab.r.banner(step)
    lab.ed.click_at(row[0].rect[0] + 28, row[0].centre[1])
    return True


def new_blank(r, name):
    """New project > Blank > Make and open; returns True with r.ed the new project's editor."""
    import kkui
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return False
    ed.settle(20)
    r.shot("new-project-box")
    ed.click_at(1072, 104)
    ed.type(name)
    ed.settle(5)
    if not r.click("Blank", exact=False, step="pick Blank under Start with"):
        return False
    ed.settle(10)
    r.shot("new-project-blank")
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, name)
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return False
    r.ed = child
    child.settle(150)
    r.shot("opened")
    return True


def lessonB40(r):
    """Lesson 0b on a build with + Add: plane, cube at 3, Rigid body, Play, F2; a bouncing sphere; the Static mistake and its fix."""
    lab = Lab(r)
    if not new_blank(r, "lesson_0b_shapes"):
        return
    lab.say("scene after open: " + str([o.get("name") for o in r.ed.objects("").get("objects", [])][:12]))
    plane = lab.add("Plane", "step 2: + Add > Plane")
    if not plane:
        return
    r.shot("plane-added")
    lab.dump("plane-inspector")
    if lab.tint(("0.2", "0.3", "0.25"), "step 3: colour the floor (Tint)"):
        r.shot("plane-coloured")
    cube = lab.add("Cube", "step 4: + Add > Cube")
    if not cube:
        return
    r.shot("cube-added")
    if lab.tint(("1", "0.55", "0.1"), "step 4b: colour the cube (Tint)"):
        r.shot("cube-coloured")
    three = lab.triple(None)
    lab.dump("cube-inspector")
    if three and lab.number(three[1], "3", "step 5: type 3 into Position Y"):
        lab.say(f"after typing 3: cube at {lab.where(cube[0])}")
        r.shot("cube-at-3")
    if lab.rigid_body("step 6: Add component > Rigid body"):
        r.shot("rigid-body-added")
        lab.dump("rigid-body")
        r.ed.settle(60)
        lab.say(f"editor, 60 frames later: cube at {lab.where(cube[0])}")
        r.shot("holds-still")
    lab.play("step7", [("cube", cube[0])], "step 7: Play")
    sphere = lab.add("Sphere", "step 8: + Add > Sphere")
    if sphere:
        for axis, value in ((0, "2"), (1, "4"), (2, "0")):
            three = lab.triple(None)
            if three:
                lab.number(three[axis], value, f"step 8: sphere Position {'XYZ'[axis]} = {value}")
        lab.say(f"sphere placed at {lab.where(sphere[0])}")
        fit = lab.scroll_field("Fit to the model")
        if fit:
            r.banner("step 11: Collider Shape = Sphere")
            r.ed.click_at(1704, fit[0].centre[1] - 29)   # the Shape list sits one row above the tick box (a list box does not tell its name)
            r.ed.settle(10)
            r.shot("collider-menu")
            if lab.press(lab.named("Sphere", popup=True), "step 11: choose Sphere", "'Sphere' in the Collider Shape list"):
                r.ed.settle(40)
                r.shot("collider-sphere")
        else:
            lab.dump("no-fit")
            r.gap("step 11: Collider Shape", "the Collider rows", "no 'Fit to the model' found")
        try:
            lab.say("prefabs/sphere.prefab.json collider: " + str(json.loads(lab.project_file("prefabs", "sphere.prefab.json").read_text()).get("collider")))
        except (OSError, ValueError) as why:
            lab.say(f"could not read the sphere's prefab: {why}")
        if lab.tint(("0.6", "0.3", "0.9"), "step 8b: colour the sphere (Tint)"):
            r.shot("sphere-coloured")
        r.shot("sphere-placed")
        if lab.rigid_body("step 9: sphere Rigid body"):
            lab.dump("sphere-rigid-body")
            bounce = lab.scroll_field("Bounce")
            if bounce and lab.number(bounce[0], "0.8", "step 9: Bounce 0.8"):
                r.shot("sphere-bounce")
            elif not bounce:
                lab.dump("no-bounce")
                r.gap("step 9: Bounce", "a Bounce number in the Rigid body rows", "not found")
        lab.play("step10", [("cube", cube[0]), ("sphere", sphere[0])], "step 10: Play")
    # the mistake: the cube's Type on Static
    if pick_row(lab, "Cube", "mistake 1: click the cube in the Scene tree"):
        r.ed.settle(20)
        if lab.type_box("mistake 1: the Type box"):
            r.ed.settle(10)
            r.shot("type-menu")
            if lab.press(lab.named("Static", popup=True), "mistake 1: choose Static", "'Static' in the Type list"):
                r.ed.settle(30)
                r.shot("type-static")
                lab.play("mistake", [("cube", cube[0])], "mistake 2: Play")
                pick_row(lab, "Cube", "mistake 3: click the cube again")
                r.ed.settle(20)
                if lab.type_box("mistake 3: the Type box"):
                    r.ed.settle(10)
                    if lab.press(lab.named("Dynamic", popup=True), "mistake 3: choose Dynamic", "'Dynamic' in the Type list"):
                        r.ed.settle(30)
                        r.shot("type-dynamic")
                        lab.play("fixed", [("cube", cube[0])], "mistake 3: Play")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def script_body_steps(r, lab):
    """Lesson 0c "A cube a script made": the live Bounce row, View source, Save as prefab (button and right-click)."""
    bounce = lab.scroll_field("Bounce")
    if bounce and lab.number(bounce[0], "0.9", "script cube step 4: Bounce 0.9"):
        r.shot("body-bounce-live")
    elif not bounce:
        # the live rows' boxes do not tell their names to the test link: click the Bounce box where the picture shows it
        r.banner("script cube step 4: Bounce box")
        r.ed.click_at(1770, 345, button=1)
        r.ed.click_at(1770, 345, button=1)
        r.ed.settle(10)
        r.ed.key("a", "ctrl")
        r.ed.type("0.9")
        r.ed.key("Return")
        r.ed.settle(30)
        r.shot("body-bounce-live")
    lab.say("body rows on screen: " + str(sorted({i.tip.split(".")[0] for i in lab.vis() if "inspector" in i.window.lower() and i.tip})[:30]))
    if lab.scroll_to("View source", "script cube step 3"):
        r.shot("body-made-by")
        if lab.press(lab.named("View source", popup=False), "script cube step 3: View source", "a 'View source' button"):
            r.ed.settle(60)
            r.shot("view-source")
            r.click("Scene", step="back to the Scene view")
            r.ed.settle(30)
    else:
        r.gap("script cube step 3", "a 'View source' button on the script's body", "not found")
    body = lab.row(begins="Body ", ends="(dynamic)")
    if lab.press(body, "script cube step 5: click the body again", "the body row"):
        r.ed.settle(20)
    if lab.scroll_to("Save as prefab", "script cube step 5") and lab.press(lab.named("Save as prefab", popup=False), "script cube step 5: Save as prefab", "'Save as prefab'"):
        r.ed.settle(60)
        r.shot("saved-as-prefab")
    else:
        r.gap("script cube step 5", "a 'Save as prefab' button", "not found or not pressable")
    try:
        files = sorted(f.name for f in lab.project_file("prefabs").glob("*.prefab.json"))
        lab.say("prefab files after the button: " + str(files))
        for f in files:
            lab.say(f"{f}: " + lab.project_file("prefabs", f).read_text())
    except OSError as why:
        lab.say(f"no prefabs folder: {why}")
    body = lab.row(begins="Body ", ends="(dynamic)")
    if body:
        r.banner("script cube step 5: right-click the row")
        r.ed.click_at(body[0].rect[0] + 28, body[0].centre[1], button=3)
        r.ed.settle(15)
        r.shot("row-menu")
        if lab.press(lab.named("Save as Prefab", popup=True), "script cube step 5: right-click > Save as Prefab", "'Save as Prefab' in the row menu"):
            r.ed.settle(40)
            r.shot("saved-from-menu")
            try:
                lab.say("prefab files after the menu: " + str(sorted(f.name for f in lab.project_file("prefabs").glob("*.prefab.json"))))
            except OSError as why:
                lab.say(f"no prefabs folder: {why}")


def lessonC40(r):
    """Lesson 0c sections 1 to 3: the one line of code, then the cube's Inspector, Open source and Shape code, and what a script-made body shows."""
    lab = Lab(r)
    if not new_blank(r, "lesson_0c_cube"):
        return
    # section 1 (typing the line in the Code view) is not clicked: editing in the Code view hides it on this build (gap G49).
    # The line is written into the project's main.lua from outside (test setup, not a lesson step); the running game reloads it.
    try:
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        main_lua = pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0]) / "scripts" / "main.lua"
        main_lua.write_text("local crate = physics.box { pos = Vec(0, 3, 0), size = Vec(1, 1, 1), color = Vec(0.6, 0.4, 0.2) }\n")
        r.ed.settle(90)
    except (OSError, IndexError) as why:
        r.gap("section 1 setup", "the project's main.lua", str(why))
    r.ed.settle(40)
    r.shot("scene-with-script-cube")
    lab.say("scene rows: " + str([o.get("name") for o in r.ed.objects("").get("objects", [])][:20]))
    body = lab.row(begins="Body ", ends="(dynamic)")
    if not body:
        lab.press(lab.named("Physics bodies", exact=False), "section 2: open Physics bodies", "a Physics bodies row")
        r.ed.settle(15)
        body = lab.row(begins="Body ", ends="(dynamic)")
    if lab.press(body, "section 2: click the script's body", "a 'Body N (...)' row in the Scene tree"):
        r.ed.settle(30)
        r.shot("script-body-inspector")
        lab.dump("script-body")
        lab.say("script body inspector texts: " + str(sorted({i.text for i in lab.vis() if "inspector" in i.window.lower() and i.text})[:40]))
        if os.environ.get("LESSONS_ADD2"):
            script_body_steps(r, lab)
    # section 2: a cube made with + Add
    cube = lab.add("Cube", "section 2: + Add > Cube")
    if cube and lab.rigid_body("section 2: Add component > Rigid body"):
        r.shot("cube-inspector-top")
        lab.dump("cube-inspector")
        insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
        x = sum(i.centre[0] for i in insp) / max(len(insp), 1)
        for n in range(3):
            r.ed.wheel(x, 500, -5)
            r.ed.settle(15)
            r.shot(f"cube-inspector-down-{n}")
        for n in range(4):
            r.ed.wheel(x, 500, 8)
            r.ed.settle(10)
        if lab.scroll_to("Open source", "section 2") and lab.press(lab.named("Open source", popup=False), "section 2: Open source", "'Open source' in the Inspector"):
            r.ed.settle(60)
            r.shot("open-source")
            try:  # the project the opened editor works in: its prefab file is kept beside the pictures
                env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
                proj = pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])
                f = proj / "prefabs" / "cube.prefab.json"
                shutil.copy(f, r.out / "cube.prefab.json")
                lab.say("prefabs/cube.prefab.json as the editor wrote it: " + f.read_text())
            except (OSError, IndexError) as why:
                lab.say(f"could not read prefabs/cube.prefab.json: {why}")
            r.click("Scene", step="back to the Scene view")
            r.ed.settle(30)
        if pick_row(lab, "Cube", "section 2: click the cube again"):
            r.ed.settle(20)
        if lab.scroll_to("Shape code (C++)", "section 2") and lab.press(lab.named("Shape code (C++)", popup=False), "section 2: Shape code (C++)", "'Shape code (C++)' in the Inspector"):
            r.ed.settle(60)
            r.shot("shape-code")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lessonG49(r):
    """The Code view: Ctrl+A then Delete, undo, Ctrl+A then typing, in a new project; is the code page still there, and what Problems says."""
    lab = Lab(r)
    if not new_blank(r, "code_view_edit"):
        return
    if not r.click("Code", step="the Code view"):
        return
    r.ed.settle(30)
    for tag, act in (("delete", lambda: r.ed.key("Delete")), ("type", lambda: r.ed.type("-- replaced"))):
        r.ed.click_at(900, 380)
        r.ed.settle(10)
        r.ed.key("a", "ctrl")
        r.ed.settle(5)
        r.shot(f"{tag}-selected")
        act()
        r.ed.settle(30)
        r.shot(f"{tag}-after")
        there = len(r.ed.frame().find(text="main.lua"))
        lab.say(f"after Ctrl+A then {tag}: controls named main.lua on screen: {there}; hover {r.ed.frame().hover.get('item')}")
        if not there:
            break
        r.ed.key("z", "ctrl")
        r.ed.settle(30)
    e, w, rows = r.ed.problems()
    lab.say(f"problems: {e} errors, {w} warnings: " + " | ".join(str(p.get("text"))[:200] for p in rows))
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson1_full(r):
    """Lesson 1 (coding) from Blank to the end on a build with + Add: the lesson's four code blocks typed line by line into main.lua, Play with held
    keys, the deliberate mistake found through Problems and fixed, and the no-code cube. What is on disk and where the camera is are read, never set."""
    import re
    lab = Lab(r)
    if not new_blank(r, "my_first_3d"):
        return

    def project():
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        return pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])

    def saved():
        return (project() / "scripts" / "main.lua").read_text()

    def camera():
        out = lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")
        m = re.search(r"UT[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)", out)
        return tuple(round(float(g), 2) for g in m.groups()) if m else out[:120]

    def problems():
        e, w, rows = r.ed.problems()
        return f"{e} errors, {w} warnings: " + " | ".join(f"{p.get('module')}: {str(p.get('text'))[:200]}" for p in rows)

    def hold(key, frames):
        r.ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 5}], timeout=120.0)

    def end_of_text():
        r.ed.click_at(900, 600)
        r.ed.settle(8)
        r.ed.key("End", "ctrl")
        r.ed.settle(5)

    def play(step):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        return lab.press(got, step, "the green Play button")

    if not r.click("Code", step="step 5: the Code view"):
        return
    r.ed.settle(30)
    r.shot("code-view")
    lab.say("step 5, Code view: main.lua controls on screen: " + str(len(r.ed.frame().find(text="main.lua"))) + "; problems " + problems())
    blocks = lesson_code_blocks()[:4]
    names = ["floor", "steps", "mannequin", "movement"]
    for n, (name, block) in enumerate(zip(names, blocks)):
        end_of_text()
        r.ed.key("Return")
        r.ed.key("Return")
        for line in block.split("\n"):
            if line:
                r.ed.type(line)
            r.ed.key("Return")
        r.ed.settle(20)
        r.shot(f"typed-{name}")
        r.ed.key("s", "ctrl")
        r.ed.settle(90)
        text = saved()
        want = [l.strip() for l in block.split("\n") if l.strip()]
        have = [l.strip() for l in text.split("\n") if l.strip()]
        ok = any(have[i:i + len(want)] == want for i in range(len(have)))
        lab.say(f"block '{name}' on disk exactly as typed: {ok}; file {len(text)} bytes; problems {problems()}")
        if not ok:
            (r.out / f"main-after-{name}.lua").write_text(text)
        r.shot(f"saved-{name}")
        if r.click("Scene", step="look at the game view"):
            r.ed.settle(60)
            r.shot(f"view-{name}")
            lab.say(f"after '{name}': camera {camera()}, scene rows {[o.get('name') for o in r.ed.objects('').get('objects', [])][:14]}")
            r.click("Code", step="back to the Code view")
            r.ed.settle(30)
    (r.out / "main-after-lesson.lua").write_text(saved())
    # step 10: Play, walk, jump
    if play("step 10: Play"):
        r.ed.settle(90)
        r.shot("play-start")
        a = camera()
        hold("W", 45)
        r.shot("play-walked")
        b = camera()
        hold("W", 60)
        r.shot("play-steps")
        c = camera()
        r.ed.input([{"keydown": "Space"}, {"wait": 3}, {"keyup": "Space"}, {"wait": 12}])
        d = camera()
        r.shot("play-jump")
        r.ed.settle(60)
        hold("D", 40)
        r.shot("play-turned")
        lab.say(f"step 10 camera: start {a}, after W {b}, after more W {c}, in the jump {d}, after D {camera()}; problems {problems()}")
        r.ed.key("F2")
        r.ed.settle(40)
        r.shot("play-back")
    # step 11: the mistake: take the second i out of Velocity on the jump line
    jump = "physics.setVelocity(ball, Vec(x * 4, 5, -y * 4))"

    def edit_jump(fix):
        r.click("Code", step="the Code view")
        r.ed.settle(30)
        lines = saved().split("\n")
        want = jump.replace("setVelocity", "setVelocty") if fix else jump
        at = next((i for i, l in enumerate(lines) if want in l), None)
        if at is None:
            r.gap("step 11" if not fix else "step 14", f"the line {want}", "not in main.lua")
            return False
        end_of_text()
        for _ in range(len(lines) - 1 - at):
            r.ed.key("Up")
        r.ed.key("End")
        col = lines[at].index("setVeloc") + len("setVeloc") + (0 if fix else 1)   # after "setVeloc" + the i to take out
        for _ in range(len(lines[at]) - col):
            r.ed.key("Left")
        if fix:
            r.ed.type("i")
        else:
            r.ed.key("Backspace")
        r.ed.settle(15)
        r.shot("mistake-fixed" if fix else "mistake-made")
        r.ed.key("s", "ctrl")
        r.ed.settle(90)
        good = jump if fix else jump.replace("setVelocity", "setVelocty")
        lab.say(f"after {'fixing' if fix else 'breaking'} the line, on disk: {good in saved()}; problems {problems()}")
        return True

    if edit_jump(False):
        if play("step 12: Play"):
            r.ed.settle(60)
            hold("Space", 4)
            r.ed.settle(40)
            r.shot("mistake-playing")
            lab.say("step 12 after Space: " + problems())
            r.ed.key("F2")
            r.ed.settle(40)
            r.shot("mistake-back")
        def files_open():
            return bool(r.ed.frame().find(text="main.lua.meta"))
        if os.environ.get("LESSONS_SIDEBAR"):   # the mouse-test replay's case: the Files side bar open at step 13 (G54)
            if not files_open():
                r.click("Code", step="the </> icon: show the Files side bar")
                r.ed.settle(30)
            r.shot("step13-sidebar-open")
        lab.say(f"step 13: Files side bar open: {files_open()}")
        tab = [i for i in lab.vis() if i.text == "Problems" or i.label.endswith("Problems") or i.tip.startswith("Problems")]
        covered = False
        for i in tab[:1]:
            r.ed.move(i.centre[0], i.centre[1])
            r.ed.settle(15)
            under = str(r.ed.frame().hover.get("window"))
            covered = "Scripts" in under
            lab.say(f"step 13: the Problems tab is under the window {under!r}: covered {covered}")
        if covered or (os.environ.get("LESSONS_SIDEBAR") and not tab):
            r.shot("step13-covered")
            r.click("Code", step="workaround: the </> icon again hides the side bar")
            r.ed.settle(30)
            r.shot("step13-sidebar-hidden")
            tab = [i for i in lab.vis() if i.text == "Problems" or i.label.endswith("Problems") or i.tip.startswith("Problems")]
            for i in tab[:1]:
                r.ed.move(i.centre[0], i.centre[1])
                r.ed.settle(15)
                lab.say(f"step 13: after hiding the side bar the Problems tab is under {r.ed.frame().hover.get('window')!r}")
        tab = [i for i in lab.vis() if i.text == "Problems" or i.label.endswith("Problems") or i.tip.startswith("Problems")]
        lab.dump("after-f2")
        lab.say("step 13: Problems tabs listed after F2: " + str([(i.window, [round(v) for v in i.rect]) for i in tab]))
        for i in tab[:2]:   # what a person's pointer meets at the tab's place
            r.ed.move(i.centre[0], i.centre[1])
            r.ed.settle(15)
            r.shot("hover-problems-tab")
            lab.say(f"step 13: under the pointer at the Problems tab: {r.ed.frame().hover}")
        if lab.press(tab, "step 13: the Problems tab", "a Problems tab at the bottom"):
            r.ed.settle(30)
            r.shot("problems-tab")
            lab.dump("problems-tab")
            lab.say("step 13 rows: " + str([i.tip[:90] for i in lab.vis() if i.tip.endswith("Click to open the file on this line.")][:6]))
            if not any("setVelocty" in i.tip for i in lab.vis()):
                lab.press([i for i in lab.vis() if i.tip.startswith("Show warnings")], "step 13: hide the yellow warnings", "the warnings button of the Problems tab")
                r.ed.settle(20)
                r.shot("problems-errors-only")
                lab.dump("problems-errors-only")
                lab.say("step 13 rows, warnings hidden: " + str([i.tip[:110] for i in lab.vis() if "Click to" in i.tip and i.centre[1] > 800][:14]))
            row = [i for i in lab.vis() if "setVelocty" in i.text or "setVelocty" in i.tip or "setVelocty" in i.label]
            if row:   # the Scripts panel may lie over the middle of the row (gap G54): click near its left end, as the lesson says
                r.banner("step 14: click the entry")
                r.ed.click_at(row[0].rect[0] + 60, row[0].centre[1])
                lab.say("step 14 clicked row: " + row[0].tip[:160])
                r.ed.settle(40)
                r.shot("problems-jumped")
                lab.say("step 14, after the click on the entry: main.lua on screen " + str(len(r.ed.frame().find(text="main.lua"))))
        if edit_jump(True):
            if play("step 14: Play again"):
                r.ed.settle(60)
                a = camera()
                r.ed.input([{"keydown": "Space"}, {"wait": 3}, {"keyup": "Space"}, {"wait": 12}])
                b = camera()
                r.shot("fixed-jump")
                r.ed.settle(40)
                lab.say(f"step 14 fixed: camera before the jump {a}, in the jump {b}; problems {problems()}")
                r.ed.key("F2")
                r.ed.settle(40)
                r.shot("fixed-back")
    # steps 15 to 17: a cube that falls, no code
    r.click("Scene", step="step 15: the Scene view")
    r.ed.settle(40)
    cube = lab.add("Cube", "step 15: + Add > Cube")
    if cube:
        three = lab.triple(None)
        if three and lab.number(three[1], "3", "step 16: Position Y 3"):
            r.shot("cube-at-3")
        lab.rigid_body("step 16: Rigid body")
        if lab.tint(("1", "0.55", "0.1"), "step 17: Tint"):
            r.shot("cube-coloured")
        lab.play("step17", [("cube", cube[0])], "step 17: Play")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson0d(r):
    """Lesson 0d: the floor and cube of 0b, Add component > Script on the cube, the player lines typed into the editor's frame, Play with held
    arrows and Space, the mistake and the fix. The cube's place is read from the camera, which the script keeps at the cube + (0, 6, 9)."""
    import re
    lab = Lab(r)
    if not new_blank(r, "lesson_0d_player"):
        return
    if not lab.add("Plane", "setup: the floor of lesson 0b"):
        return
    cube = lab.add("Cube", "setup: the cube of lesson 0b")
    if not cube:
        return
    three = lab.triple(None)
    if three:
        lab.number(three[1], "3", "setup: the cube at height 3")
    lab.rigid_body("setup: Rigid body")
    pick_row(lab, "Cube", "step 1: click Cube")
    r.ed.settle(20)
    r.shot("cube-picked")
    lab.scroll_to("Add component", "step 2")
    if not lab.press(lab.named("Add component", popup=False), "step 2: Add component", "'Add component' in the Inspector"):
        return
    r.ed.settle(12)
    r.shot("component-menu-script")
    if not lab.press(lab.named("Script", popup=True), "step 2: Script", "'Script' in the Add component menu"):
        return
    r.ed.settle(60)
    r.shot("script-opened")
    blocks = re.findall(r"```lua\n(.*?)\n```", (pathlib.Path(__file__).resolve().parents[2] / "docs" / "manual" / "lesson-0d-make-the-cube-a-player.md").read_text(), re.S)
    keys, update = blocks[0], blocks[1]

    def saved():
        return lab.project_file("scripts", "cube.lua").read_text()

    try:
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        lab.say("the opened project runs in: " + os.path.basename(os.readlink(f"/proc/{OPENED[-1]}/exe")) + "; its game.json: "
                + (pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0]) / "game.json").read_text().replace("\n", " "))
    except (OSError, IndexError) as why:
        lab.say(f"could not read which program runs the project: {why}")
    lab.say("jump action's key text: " + lab.lua("print('UT', tostring(input.promptText('jump')))"))
    lab.say("cube.lua as the editor made it: " + saved().replace("\n", " / ")[:700])

    def end_of_line(index):
        r.ed.click_at(900, 600)
        r.ed.settle(8)
        r.ed.key("Home", "ctrl")
        for _ in range(index):
            r.ed.key("Down")
        r.ed.key("End")
        r.ed.settle(5)

    def insert(block, after, tag):
        at = next((i for i, l in enumerate(saved().split("\n")) if l.strip().startswith(after)), None)
        if at is None:
            r.gap(tag, f"a line starting '{after}'", "not in cube.lua")
            return False
        end_of_line(at)
        for line in block.split("\n"):
            r.ed.key("Return")
            r.ed.type(line)
        r.ed.settle(20)
        r.shot(tag)
        r.ed.key("s", "ctrl")
        r.ed.settle(90)
        want = [l.strip() for l in block.split("\n") if l.strip()]
        have = [l.strip() for l in saved().split("\n") if l.strip()]
        ok = any(have[i:i + len(want)] == want for i in range(len(have)))
        lab.say(f"{tag}: the block on disk as typed: {ok}; problems {r.ed.problems()[:2]}")
        if not ok:
            (r.out / f"cube-after-{tag}.lua").write_text(saved())
        return ok

    if not (insert(keys, "-- copy is", "typed-keys") and insert(update, "update = function(copy, dt)", "typed-update")):
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))
        return
    (r.out / "cube-final.lua").write_text(saved())

    def hold(key, frames):
        r.ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 3}], timeout=120.0)

    def place():
        out = lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")
        m = re.search(r"UT[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)", out)
        return (round(float(m.group(1)), 2), round(float(m.group(2)) - 6, 2), round(float(m.group(3)) - 9, 2)) if m else out[:100]

    def play_run(tag, step):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, step, "the green Play button"):
            return
        r.ed.settle(90)
        r.shot(f"{tag}-landed")
        a = place()
        hold("Right", 45)
        r.shot(f"{tag}-right")
        b = place()
        hold("Up", 30)
        c = place()
        r.ed.input([{"keydown": "Space"}, {"wait": 3}, {"keyup": "Space"}, {"wait": 16}])
        r.shot(f"{tag}-jump")
        d = place()
        r.ed.settle(90)
        e = place()
        lab.say(f"{tag}: cube (x, y, z) at start {a}, after Right {b}, after Up {c}, in the jump {d}, later {e}")
        # Space again, now from where it came to rest after a landing (about 0.49): three tries, the height shortly after each
        for n in range(3):
            rest = place()
            r.ed.input([{"keydown": "Space"}, {"wait": 2}, {"keyup": "Space"}, {"wait": 14}])
            up = place()
            if n == 0:
                r.shot(f"{tag}-jump-again")
            r.ed.settle(90)
            lab.say(f"{tag}: Space again #{n + 1}: resting {rest}, shortly after {up}, later {place()}")
        r.ed.key("F2")
        r.ed.settle(40)
        r.shot(f"{tag}-back")

    play_run("play", "step 5: Play")

    def change(old, new, tag):
        r.click("Code", step="the Code view") if not r.ed.frame().find(text="cube.lua") else None
        r.ed.settle(30)
        lines = saved().split("\n")
        at = next((i for i, l in enumerate(lines) if l.strip() == old), None)
        if at is None:
            r.gap(tag, f"the line {old}", "not in cube.lua")
            return False
        end_of_line(at)
        keep = "local up = "
        for _ in range(len(old) - len(keep)):
            r.ed.key("Backspace")
        r.ed.type(new[len(keep):])
        r.ed.settle(15)
        r.shot(tag)
        r.ed.key("s", "ctrl")
        r.ed.settle(90)
        lab.say(f"{tag}: the line on disk is now '{new}': {any(l.strip() == new for l in saved().split(chr(10)))}")
        return True

    if change("local up = speed.y", "local up = 0", "mistake-typed"):
        play_run("mistake", "mistake step 2: Play")
        if change("local up = 0", "local up = speed.y", "fix-typed"):
            play_run("fixed", "mistake step 3: Play")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson0d_nocode(r):
    """Lesson 0d without code (batch 45): the floor and cube of 0b, Add component > Player control and Follow camera, Play with held W A S D,
    Space and an arrow key. The cube's place is read from the camera, which Follow camera keeps 3 m above and 5 m behind the cube's origin."""
    import re
    lab = Lab(r)
    if not new_blank(r, "lesson_0d_nocode"):
        return
    if not lab.add("Plane", "setup: the floor of lesson 0b"):
        return
    if not lab.add("Cube", "setup: the cube of lesson 0b"):
        return
    three = lab.triple(None)
    if three:
        lab.number(three[1], "3", "setup: the cube at height 3")
    lab.rigid_body("setup: Rigid body")
    pick_row(lab, "Cube", "no-code step 1: click Cube")
    r.ed.settle(20)
    for part, tag in (("Player control", "nocode-player"), ("Follow camera", "nocode-camera")):
        lab.scroll_to("Add component", tag)
        if not lab.press(lab.named("Add component", popup=False), f"{tag}: Add component", "'Add component' in the Inspector"):
            return
        r.ed.settle(12)
        r.shot(f"{tag}-menu")
        if not lab.press(lab.named(part, popup=True), f"{tag}: {part}", f"'{part}' in the Add component menu"):
            return
        r.ed.settle(40)
        r.shot(f"{tag}-added")
    for _ in range(4):
        r.ed.wheel(1700, 400, -5)
        r.ed.settle(8)
    r.shot("nocode-inspector-bottom")
    lab.say("no-code: Inspector texts: " + str([i.text for i in lab.vis() if i.text and i.centre[0] > 1470][:60]))
    r.ed.key("s", "ctrl")
    r.ed.settle(40)
    prefab = lab.project_file("prefabs", "cube.prefab.json").read_text()
    lab.say("no-code: cube.prefab.json: " + " ".join(prefab.split())[:900])

    def place():
        out = lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")
        m = re.search(r"UT[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)[\s,]+(-?[\d.e+-]+)", out)
        return (round(float(m.group(1)), 2), round(float(m.group(2)) - 3, 2), round(float(m.group(3)) - 5, 2)) if m else out[:100]

    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    if not lab.press(got, "no-code step 3: Play", "the green Play button"):
        return
    r.ed.settle(120)
    r.shot("nocode-landed")
    seen = [("start", place())]
    for key, frames, label in (("D", 45, "after D"), ("W", 30, "after W")):
        r.ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 60}], timeout=120.0)
        r.shot("nocode-" + label.replace(" ", "-"))
        seen.append((label, place()))
    r.ed.input([{"keydown": "Space"}, {"wait": 3}, {"keyup": "Space"}, {"wait": 14}])
    r.shot("nocode-jump")
    seen.append(("shortly after Space", place()))
    r.ed.settle(120)
    seen.append(("later", place()))
    for key in ("Left", "Down"):   # back towards the middle of the floor, so it can not fall off
        r.ed.input([{"keydown": key}, {"wait": 30}, {"keyup": key}, {"wait": 60}], timeout=120.0)
        r.shot(f"nocode-arrow-{key}")
        seen.append((f"after the {key} arrow", place()))
    lab.say("no-code play, cube origin read from the follow camera: " + " | ".join(f"{a} {b}" for a, b in seen) + f"; problems {r.ed.problems()[:2]}")
    r.ed.key("F2")
    r.ed.settle(40)
    r.shot("nocode-back")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


HELD = ('if input.held("move.left")', "held", "helld")


KENNEY = pathlib.Path("/media/development/Software/khymera-engine/assets/sprites/kenney_scribble")  # the unpacked downloads (read only)


def walk_dungeon(lab, project, tag):
    """Plays the made dungeon with held keys, steering by where the hero's body is (read over the live link): the door first (E: locked),
    then every coin, the nearest first, then the door again (E: won). A red bean in the way gets J."""
    import collections
    ed, r = lab.ed, lab.r
    j = json.loads((project / "twod_project.json").read_text())
    d, m = j["dungeons"][0], j["maps"][0]
    w, h, tiles = m["width"], m["height"], m["tiles"]
    out = lab.lua("local d = twod.dungeon('dungeon'); local id, best for i = 1, 6000 do local ok, x, y = pcall(twod.position, i) "
                  "if ok then local q = (x - d.start.x) ^ 2 + (y - d.start.y) ^ 2 if not best or q <= best then id, best = i, q end end end "
                  "local x, y = twod.position(id); print('UT', id, x, y, d.start.x, d.start.y, d.tile)")
    got = out.split("UT", 1)[-1].replace(",", " ").split()
    if len(got) < 6:
        r.gap(f"{tag}: read the hero", "the first 2D body", out[:200])
        return False
    hero, x0, y0, sx, sy, tile = int(float(got[0])), *(float(v) for v in got[1:6])
    lab.say(f"{tag}: hero body {hero} at {x0:.2f},{y0:.2f}; the dungeon starts at {sx:.2f},{sy:.2f}, tile {tile}")
    origin = (sx - (d["start"][0] + 0.5) * tile, sy - (d["start"][1] + 0.5) * tile)

    def pos():
        v = lab.lua(f"local x, y = twod.position({hero}); print('UT', x, y)").split("UT", 1)[-1].replace(",", " ").split()
        return float(v[0]), float(v[1])

    def cell_of(p):
        return (int((p[0] - origin[0]) // tile), int((p[1] - origin[1]) // tile))

    def path(a, b):
        prev, q = {a: None}, collections.deque([a])
        while q:
            c = q.popleft()
            if c == b:
                break
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (c[0] + dx, c[1] + dy)
                if n not in prev and 0 <= n[0] < w and 0 <= n[1] < h and tiles[n[1] * w + n[0]] != d["wallTile"]:
                    prev[n] = c
                    q.append(n)
        cells, c = [], b
        while c is not None:
            cells.append(c)
            c = prev[c]
        return cells[::-1]

    speed = [4.0 / 60.0]   # world units a held frame, measured as it walks

    def go(goal):
        cells = path(cell_of(pos()), goal)
        stops = [b for a, b, c in zip(cells, cells[1:], cells[2:]) if (b[0] - a[0], b[1] - a[1]) != (c[0] - b[0], c[1] - b[1])] + cells[-1:]
        for stop in stops:
            tx, ty = origin[0] + (stop[0] + 0.5) * tile, origin[1] + (stop[1] + 0.5) * tile
            stuck = 0
            for _ in range(80):
                x, y = pos()
                ex, ey = tx - x, ty - y
                if abs(ex) < 0.2 and abs(ey) < 0.2:
                    break
                across = abs(ex) >= abs(ey) if stuck % 2 == 0 else abs(ex) < abs(ey)
                err = ex if across else ey
                if abs(err) < 0.1:
                    across, err = not across, (ey if across else ex)
                key = ("D" if err > 0 else "A") if across else ("W" if err > 0 else "S")
                frames = max(1, min(40, int(abs(err) / speed[0] * 0.8)))
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 3}], timeout=60.0)
                nx, ny = pos()
                moved = abs(nx - x) + abs(ny - y)
                if moved < 0.05:
                    stuck += 1
                    ed.input([{"keydown": "J"}, {"wait": 3}, {"keyup": "J"}, {"wait": 12}])
                elif frames >= 6:
                    speed[0] = max(0.01, min(0.3, moved / frames))
            else:
                return False
        return True

    def press_e(shot):
        ed.input([{"keydown": "E"}, {"wait": 3}, {"keyup": "E"}, {"wait": 10}])
        r.shot(shot)

    go_once = go

    def go(goal):
        for attempt in range(4):
            if go_once(goal):
                return True
            ed.input([{"keydown": "J"}, {"wait": 3}, {"keyup": "J"}, {"wait": 20}])
            lab.say(f"{tag}: planning again towards {goal} from {cell_of(pos())} (try {attempt + 2})")
        return False

    exit_cell = tuple(d["exit"])
    ok = go(exit_cell)
    lab.say(f"{tag}: walked to the door with no coins collected on purpose: arrived {ok}, hero at {pos()}, door cell {exit_cell}")
    press_e(f"{tag}-door-locked")
    todo = [tuple(c) for c in d["coinCells"]]
    done = 0
    while todo:
        here = cell_of(pos())
        best = min(todo, key=lambda c: len(path(here, c)))
        todo.remove(best)
        ok = go(best)
        done += 1
        lab.say(f"{tag}: coin {done} at cell {best}: arrived {ok}, hero cell {cell_of(pos())}")
        r.shot(f"{tag}-coin{done}")
    ok = go(exit_cell)
    lab.say(f"{tag}: back at the door: arrived {ok}, hero cell {cell_of(pos())}")
    r.shot(f"{tag}-door-before-e")
    press_e(f"{tag}-won")
    return ok


def ground_2d(r, lab, project, view, files, wall=None):
    """The clicking part of the Import route (lessons 2, 3, 5 and n3, n4): Assets view, Kenney's pictures dropped on the window, the 2D tab,
    Tile picture, Make dungeon, Save."""
    ed = r.ed

    def texts():
        return sorted({i.text for i in ed.frame().dedup() if i.visible and i.text})

    def problems(tag):
        e, w, rows = ed.problems()
        lab.say(f"{tag}: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:5]))

    r.click("Assets", step="step 4: the Assets view")
    ed.settle(40)
    r.shot("step4-assets-view")
    imp = [i for i in lab.vis() if i.text.strip() == "Import" or i.label.endswith("Import")]
    lab.say(f"step 4: an Import button on screen: {[(i.window, [round(v) for v in i.rect]) for i in imp]}; tip: {imp[0].tip[:200] if imp else ''}")
    for rel in files:
        ed.input([{"drop": str(KENNEY / rel)}, {"wait": 6}], timeout=60.0)
    ed.settle(30)
    r.shot("step4-dropped")
    have = sorted(f.name for f in (project / "assets" / "textures").glob("*.png"))
    lab.say(f"step 4: assets/textures now holds {have}; status words: {[t for t in texts() if t.startswith('Imported')]}")
    ed.key("p", "ctrl", "shift")
    ed.settle(10)
    ed.type("2D")
    ed.settle(10)
    r.shot("step5-palette")
    ed.key("Return")
    ed.settle(30)
    r.shot("step5-2d-tab")
    problems("step 5: after opening the 2D tab (G72)")
    smooth = ed.frame().find(text="Smooth")
    lab.say(f"step 6: Tile picture controls on screen without scrolling: {bool(smooth)}; Add tile picture: {bool(ed.frame().find(text='Add tile picture'))}")
    if not smooth or not ed.frame().find(text="Add tile picture"):
        ed.drag(940, 744, 940, 470)
        ed.settle(20)
        r.shot("step6-panel-taller")
        smooth = ed.frame().find(text="Smooth")
    if smooth:
        x, y = smooth[0].centre
        ed.click_at(1000, y - 58)
        ed.settle(10)
        r.shot("step6-picture-list")
        pics = sorted({i.text for i in ed.frame().dedup() if i.visible and i.popup and i.text})
        lab.say(f"step 6: picture list: {pics}")
        sheet = "assets/textures/" + pathlib.Path(files[0] if "heet" in pathlib.Path(files[0]).name else files[-1]).name
        if sheet in pics:
            r.click(sheet, step="step 6: pick the tile sheet")
            ed.settle(15)
        else:
            r.gap("step 6", f"{sheet} in the list", str(pics))
    r.click("Add tile picture", step="step 6: Add tile picture")
    ed.settle(30)
    r.shot("step6-added")
    lab.say("step 6: after Add tile picture: " + str([t for t in texts() if "dded" in t or "tiles" in t][:8]))
    make_dungeon(r, lab, project, view, wall)


def make_dungeon(r, lab, project, view, wall=None):
    """Steps 7 and 8 in the open 2D tab: the Dungeon section, the view (and wall tile), Make dungeon, Save."""
    ed = r.ed

    def problems(tag):
        e, w, rows = ed.problems()
        lab.say(f"{tag}: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:5]))

    for _ in range(10):
        if ed.frame().find(text="Make dungeon"):
            break
        for head in ("Tile pictures, tilemaps and dungeons", "Dungeon"):
            hh = [i for i in lab.vis() if i.text == head]
            if hh and not ed.frame().find(text="Make dungeon"):
                lab.press(hh, f"step 7: open {head}", f"the {head} section")
                ed.settle(10)
        ed.wheel(940, 800, -6)
        ed.settle(10)
    r.shot("step7-dungeon-section")
    if view != "Top-down" or lab.switching:   # the View row sits above Make dungeon: scroll back up to it, as a person would
        found = []
        for _ in range(12):
            found = [i for i in lab.vis() if view in (i.text or "") or view in (i.label or "")]
            if found:
                break
            ed.wheel(940, 800, 3)
            ed.settle(10)
        lab.press(found, f"step 7: View {view}", f"the {view} round button")
        ed.settle(10)
        r.shot("step7-view-chosen")
    if wall:   # the page: click in the Wall tile box, Ctrl+A, type the number
        # the probe does not list the rows' words (G11): at the bottom of the section the rows with - and + buttons end with
        # Floor tile, Wall tile, Pixels per tile
        for _ in range(10):
            if ed.frame().find(text="Make dungeon"):
                break
            ed.wheel(940, 800, -3)
            ed.settle(10)
        plus = sorted((i for i in lab.vis() if (i.text or "").strip() == "+" and 480 < i.centre[1] < 1050 and i.centre[0] > 1380),
                      key=lambda i: i.centre[1])
        lab.say(f"step 7: rows with + on screen at {[round(i.centre[1]) for i in plus]}")
        if len(plus) >= 2:
            ed.click_at(1000, plus[-2].centre[1])
            ed.settle(5)
            ed.key("a", "ctrl")
            ed.type(str(wall))
            ed.key("Return")
            ed.settle(10)
            r.shot("step7-wall-typed")
        else:
            r.gap("step 7", "the Wall tile box", "fewer than two + rows on screen")
    for _ in range(12):
        if ed.frame().find(text="Make dungeon"):
            break
        ed.wheel(940, 800, -3)
        ed.settle(10)
    r.click("Make dungeon", step="step 7: Make dungeon")
    ed.settle(60)
    try:
        made = json.loads((project / "twod_project.json").read_text()) if (project / "twod_project.json").exists() else {}
        lab.say("step 7: dungeon view on disk (before Save): " + str([d.get("view") for d in made.get("dungeons", [])]))
    except (OSError, ValueError):
        pass
    r.shot("step7-made")
    saves = []
    for _ in range(12):
        saves = [i for i in lab.vis() if i.text == "Save" and i.centre[1] > 440 and 430 < i.centre[0] < 1470]
        if saves:
            break
        ed.wheel(940, 800, 8)
        ed.settle(8)
    r.shot("step8-before-save")
    lab.press(saves, "step 8: Save in the 2D tab", "a Save button in the 2D tab")
    ed.settle(40)
    r.shot("step8-saved")
    lab.say(f"step 8: twod_project.json in the project: {(project / 'twod_project.json').exists()}")
    if (project / "twod_project.json").exists():
        dd = json.loads((project / "twod_project.json").read_text()).get("dungeons", [])
        lab.say(f"step 8: dungeons saved: " + str([(d.get("view"), d.get("floorTile"), d.get("wallTile"), d.get("seed")) for d in dd]))
        if wall and [d.get("wallTile") for d in dd] != [wall]:
            r.gap("step 7", f"Wall tile {wall} saved", str([d.get("wallTile") for d in dd]))
        if [d.get("view") for d in dd] != [view.lower()]:
            r.gap("step 7/8", f"one {view.lower()} dungeon saved", str([d.get("view") for d in dd]))
    problems("step 8")


def teleport_win(lab, project, tag):
    """The side view's win: with gravity the test can not steer to every coin, so it puts the hero's body at each coin and at the door
    over the live link (said so in the report); the keys E and the picture are real."""
    ed, r = lab.ed, lab.r
    out = lab.lua("local d = twod.dungeon('dungeon'); local id, best for i = 1, 6000 do local ok, x, y = pcall(twod.position, i) "
                  "if ok then local q = (x - d.start.x) ^ 2 + (y - d.start.y) ^ 2 if not best or q <= best then id, best = i, q end end end "
                  "local s = {} for _, c in ipairs(d.coins) do s[#s + 1] = c.x .. ' ' .. c.y end "
                  "print('UT', id, best, d.exit.x, d.exit.y, table.concat(s, ' '))")
    got = out.split("UT", 1)[-1].replace(",", " ").split()
    if len(got) < 6:
        r.gap(f"{tag}: read the hero", "the hero and the coins", out[:200])
        return
    hero, best, ex, ey = int(float(got[0])), float(got[1]), float(got[2]), float(got[3])
    coins = [(float(got[i]), float(got[i + 1])) for i in range(4, len(got) - 1, 2)]
    lab.say(f"{tag}: hero body {hero} ({best ** 0.5:.1f} from the start), {len(coins)} coins, door at {ex},{ey}")

    def put(x, y, shot):
        lab.lua(f"twod.position({hero}, {x}, {y}); twod.velocity({hero}, 0, 0)")
        ed.settle(30)
        r.shot(shot)

    def press_e(shot):
        ed.input([{"keydown": "E"}, {"wait": 3}, {"keyup": "E"}, {"wait": 10}])
        r.shot(shot)

    put(ex, ey, f"{tag}-at-door")
    press_e(f"{tag}-door-locked")
    for n, (x, y) in enumerate(coins):
        put(x, y, f"{tag}-coin{n + 1}")
    put(ex, ey, f"{tag}-door-before-e")
    press_e(f"{tag}-won")


def series1_import(r, page, name, view, files, mistakes, wall=None, more_views=(), extra=None, by_file=False):
    """Series 1 by the Import route (build 48): New project Blank, Kenney's pictures dropped on the window (the Import button's own file
    window can not be clicked by this driver), the 2D panel, New script, the page's pieces typed, Play from the Code view, the door and the
    win with every coin, the page's mistakes found in Problems (the row clicked) and fixed. The page is the source of every typed line."""
    import re
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    text = (root / "docs" / "manual" / page).read_text()
    pieces = re.findall(r"```lua\n(.*?)\n```", text[text.index("## Type the game"):text.index("## Play it")], re.S)
    if not new_blank(r, name.replace(" ", "_")):
        return
    ed = r.ed

    def project():
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        return pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])

    def texts():
        return sorted({i.text for i in ed.frame().dedup() if i.visible and i.text})

    def problems(tag):
        e, w, rows = ed.problems()
        lab.say(f"{tag}: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:5]))

    def save_all():
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))

    problems("step 2: the new project")
    ground_2d(r, lab, project(), view, files, wall)
    if by_file:   # the lesson's own script written to the project (typing it was run before), for a later section of the page
        script = project() / "scripts" / "dungeon_game.lua"
        script.write_text("\n".join(pieces) + "\n")
        lab.say(f"setup: dungeon_game.lua written by the test from the page's {len(pieces)} pieces (not typed in this run)")
        ed.settle(120)
        problems("setup: the script")
        r.click("Scene", step="setup: Scene")
        ed.settle(30)

        def quick_play(tag):
            got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
            if not lab.press(got, tag, "the green Play button"):
                return False
            ed.settle(90)
            r.shot(f"{tag}-start")
            return True
        extra(r, lab, ed, project(), problems, quick_play, text)
        save_all()
        return

    r.click("Code", step="type step 1: the Code view")
    ed.settle(30)
    r.shot("type1-code-view")
    new = [i for i in lab.vis() if "New script" in (i.text or "") or "New script" in (i.label or "")]
    if not lab.press(sorted(new, key=lambda i: i.centre[0]), "type step 1: New script", "a New script button"):
        save_all()
        return
    ed.settle(20)
    r.shot("type1-script-name")
    ed.type("dungeon_game")
    ed.settle(8)
    r.shot("type1-name-typed")
    lab.press([i for i in lab.vis() if i.popup and i.text.strip() == "Make"], "type step 1: Make", "the Make button")
    ed.settle(40)
    r.shot("type1-script-open")
    script = project() / "scripts" / "dungeon_game.lua"
    if not script.exists():
        r.gap("type step 1", "scripts/dungeon_game.lua made", "no such file")
        save_all()
        return
    lab.say("type step 1: the new file holds: " + script.read_text().replace("\n", " / ")[:400])
    ed.click_at(900, 400)
    ed.settle(8)
    ed.key("a", "ctrl")
    ed.settle(5)
    r.shot("type2-selected")
    ed.key("Delete")
    ed.settle(15)
    r.shot("type2-emptied")
    for n, block in enumerate(pieces):
        for k, line in enumerate(block.split("\n")):
            if n or k:
                ed.key("Return")
            if line:
                ed.type(line)
        ed.settle(5)
        if n in (0, 4, 9, len(pieces) - 1):
            r.shot(f"type3-piece{n + 1}")
    ed.key("s", "ctrl")
    ed.settle(120)
    r.shot("type3-saved")
    want = [l.strip() for b in pieces for l in b.split("\n") if l.strip()]
    on_disk = [l.strip() for l in script.read_text().split("\n") if l.strip()]
    diff = [(i + 1, a, b) for i, (a, b) in enumerate(zip(want, on_disk)) if a != b][:4]
    lab.say(f"type step 3: {len(pieces)} pieces, {len(want)} lines; on disk as the page says (ignoring blank lines and indent): {want == on_disk}; first differences: {diff}")
    problems("after saving")
    (r.out / "typed.lua").write_text(script.read_text())

    def play_button(tag):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, tag, "the green Play button"):
            return False
        ed.settle(90)
        r.shot(f"{tag}-start")
        return True

    side = view == "Side-scroller"
    walk = [("D", 40), ("Space", 4), ("2", 3), ("J", 3), ("3", 3), ("J", 3), ("A", 25)] if side else [("D", 40), ("W", 30), ("2", 3), ("J", 3)]
    if play_button("play"):   # from the Code view, as the page now says (G71 fixed in b48)
        for i, (key, frames) in enumerate(walk):
            ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 12}], timeout=120.0)
            r.shot(f"play-after-{i + 1}-{key}")
        if not side:   # walking to every coin by steering only works where both axes walk (no gravity)
            walk_dungeon(lab, project(), "win")
        problems("play and win")
        ed.key("F2")
        ed.settle(40)
        r.shot("play-back")
    save_all()
    if extra:   # a later section of the page, on the finished game
        extra(r, lab, ed, project(), problems, play_button, text)
        save_all()
        return
    for other in more_views:   # the page: change View in the Dungeon section, Make dungeon, Save, Play again
        tag = other.lower()
        r.click("Scene", step=f"{tag}: the Scene view")
        ed.settle(30)
        ed.key("p", "ctrl", "shift")
        ed.settle(10)
        ed.type("2D")
        ed.settle(10)
        ed.key("Return")
        ed.settle(30)
        if not ed.frame().find(text="Make dungeon"):
            ed.drag(940, 744, 940, 470)
            ed.settle(20)
        lab.switching = True
        make_dungeon(r, lab, project(), other)
        r.shot(f"{tag}-made")
        if play_button(f"{tag}-play"):
            for key, frames in ([("D", 40), ("Space", 4)] if other == "Side-scroller" else [("D", 40), ("W", 30)]) + [("3", 3), ("J", 3)]:
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 12}], timeout=120.0)
                r.shot(f"{tag}-after-{key}")
            if other == "Side-scroller":
                teleport_win(lab, project(), tag)
            else:
                walk_dungeon(lab, project(), tag)
            problems(f"{tag}: play and win")
            ed.key("F2")
            ed.settle(40)
            r.shot(f"{tag}-back")
        save_all()

    def edit(contains, old, new, tag):
        r.click("Code", step=f"{tag}: the Code view")
        ed.settle(20)
        rows = sorted([i for i in lab.vis() if (i.text or "").strip() == "dungeon_game.lua" and i.centre[0] < 430], key=lambda i: -(i.rect[2] - i.rect[0]))
        if rows:
            ed.click(rows[0], double=True)
            ed.settle(25)
        lines = script.read_text().split("\n")
        at = next((i for i, l in enumerate(lines) if contains in l and old in l), None)
        if at is None:
            r.gap(tag, f"a line with {contains}", "not in the script")
            return False
        ed.click_at(900, 400)
        ed.settle(5)
        ed.key("Home", "ctrl")
        for _ in range(at):
            ed.key("Down")
        col = lines[at].index(old) + len(old)
        ed.key("End")
        for _ in range(len(lines[at]) - col):
            ed.key("Left")
        for _ in range(len(old)):
            ed.key("Backspace")
        ed.type(new)
        ed.settle(10)
        r.shot(tag)
        ed.key("s", "ctrl")
        ed.settle(90)
        ok = script.read_text().split("\n")[at] == lines[at].replace(old, new, 1)
        lab.say(f"{tag}: line {at + 1} is now what the page says: {ok}: {script.read_text().split(chr(10))[at].strip()[:140]}")
        return ok

    for k, (contains, old, new_) in enumerate(mistakes):
        if not edit(contains, old, new_, f"mistake{k + 1}-typed"):
            continue
        if play_button(f"mistake{k + 1}-play"):
            for key, frames in walk[:2]:
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 12}], timeout=120.0)
            r.shot(f"mistake{k + 1}-play-keys")
            problems(f"mistake{k + 1} in play")
            ed.key("F2")
            ed.settle(40)
            r.shot(f"mistake{k + 1}-back")
        tab = [i for i in lab.vis() if i.text == "Problems" or i.label.endswith("Problems") or i.tip.startswith("Problems")]
        if lab.press(tab, f"mistake{k + 1}: the Problems tab", "a Problems tab at the bottom"):
            ed.settle(30)
            r.shot(f"mistake{k + 1}-problems")
            word = new_.split()[-1].strip(",")
            lab.dump(f"mistake{k + 1}-problems")
            named = [i for i in lab.vis() if i.centre[1] > 700 and (word in (i.text or "") or word in (i.tip or "") or word in (i.label or ""))] \
                if word == "helld" else []   # only a mistake that says something has a row to click
            lab.say(f"mistake{k + 1}: Problems rows naming {word}: " + str([(i.text or i.tip)[:140] for i in named[:3]]))
            if named:
                ed.click_at(900, 300)   # away from the line first, so the jump is seen
                ed.settle(5)
                ed.key("Home", "ctrl")
                ed.settle(10)
                r.shot(f"mistake{k + 1}-top-of-file")
                row = [i for i in lab.vis() if i.centre[1] > 700 and (word in (i.text or "") or word in (i.tip or "") or word in (i.label or ""))] or named
                ed.click_at(row[0].rect[0] + 60, row[0].centre[1])
                ed.settle(40)
                r.shot(f"mistake{k + 1}-jumped")
        edit(contains.replace(old, new_), new_, old, f"mistake{k + 1}-fixed")
    if play_button("fixed"):
        for key, frames in walk[:2]:
            ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 12}], timeout=120.0)
        r.shot("fixed-after-keys")
        problems("fixed")
        ed.key("F2")
    save_all()


def lessonG72(r):
    """G72 on build 48: New project > 2D top-down dungeon, then the Problems count, with the 2D tab opened too."""
    lab = Lab(r)
    first = r.ed.port
    if not r.click("New project", step="press New project"):
        return
    r.ed.settle(20)
    r.ed.click_at(1072, 104)
    r.ed.type("g72_check")
    r.ed.settle(5)
    r.click("2D top-down dungeon", exact=False, step="the 2D kit tile")
    r.ed.settle(10)
    try:
        r.click("Make and open", step="press Make and open")
    except Exception:
        pass
    child = find_child(r, first, "g72_check")
    if child is None:
        r.gap("Make and open", "the kit project opens", "no editor came up")
        return
    r.ed = child
    child.settle(200)
    r.shot("kit-opened")
    e, w, rows = child.problems()
    lab.say(f"kit opened: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:300] for q in rows[:5]))
    child.key("p", "ctrl", "shift")
    child.settle(10)
    child.type("2D")
    child.settle(10)
    child.key("Return")
    child.settle(120)
    r.shot("kit-2d-tab")
    e, w, rows = child.problems()
    lab.say(f"2D tab open: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:300] for q in rows[:5]))
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


DUNGEON_PACK = "kenney_scribble-dungeons"
PLATFORM_PACK = "kenney_scribble-platformer/PNG/Default"
LESSON2_FILES = [f"{DUNGEON_PACK}/Tilesheet/tilesheet.png",
                 *(f"{DUNGEON_PACK}/PNG/Default (64px)/Characters/{n}.png" for n in ("green_character", "green_hand", "red_character")),
                 *(f"{DUNGEON_PACK}/PNG/Default (64px)/Items/{n}.png" for n in ("weapon_sword", "weapon_bow", "weapon_arrow")),
                 f"{PLATFORM_PACK}/tile_door.png"]


def lessonS2(r):
    series1_import(r, "lesson-2-top-down.md", "my dungeon from above", "Top-down", LESSON2_FILES, [HELD])


def lessonS3(r):
    series1_import(r, "lesson-3-isometric.md", "my dungeon on the diagonal", "Isometric", LESSON2_FILES, [("twod.set(heroSprite", "screen(hp)", "hp"), HELD])


def lessonS5(r):
    series1_import(r, "lesson-5-scribble-dungeon.md", "my scribble dungeon", "Top-down",
                   LESSON2_FILES + [f"{PLATFORM_PACK}/{n}.png" for n in ("tile_coin", "item_spear")], [HELD], more_views=("Isometric", "Side-scroller"))


def lessonG83(r):
    """G83 on build 51: a new graph named "walk", one node, Ctrl+S; the picker at the top left should then say walk."""
    lab = Lab(r)
    if not new_blank(r, "g83_check"):
        return
    ed = r.ed
    r.click("Graph", step="the Graph icon")
    ed.settle(40)
    r.click("New graph", step="New graph")
    ed.settle(30)
    head = [i for i in lab.vis() if "Variables" in (i.text or i.label or "") and i.centre[0] > 1470]
    if not head:
        r.gap("the inspector", "the Variables heading right of the canvas", "not found")
        return
    ed.click_at(int(head[0].rect[0] + 130), int(head[0].centre[1] - 32))
    ed.settle(8)
    ed.key("a", "ctrl")
    ed.type("walk")
    ed.input([{"keydown": "Return"}, {"wait": 2}, {"keyup": "Return"}, {"wait": 6}])
    ed.settle(10)
    r.shot("named")
    ed.move(900, 400)
    ed.settle(5)
    ed.input([{"keydown": "Space"}, {"wait": 2}, {"keyup": "Space"}, {"wait": 10}])
    ed.type("When the game starts")
    ed.input([{"keydown": "Return"}, {"wait": 2}, {"keyup": "Return"}, {"wait": 10}])
    ed.settle(10)
    r.shot("node-added")
    ed.key("s", "ctrl")
    ed.settle(60)
    r.shot("saved")
    env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
    project = pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])
    lab.say(f"saved graph files: {[f.name for f in project.glob('graphs/*.graph.json')]}")
    lab.say("texts at the picker: " + str([i.text or i.label for i in lab.vis() if i.centre[1] < 90 and 430 < i.centre[0] < 700]))
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lessonS4(r):
    series1_import(r, "lesson-4-side-scroller.md", "my dungeon from the side", "Side-scroller",
                   ["kenney_scribble-platformer/Spritesheet/spritesheet_default.png"]
                   + [f"{PLATFORM_PACK}/{n}.png" for n in ("character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow",
                                                           "item_spear", "item_arrow", "tile_coin", "tile_door")],
                   [("local hero = twod.body", "Vec(0.7, 1.0)", "Vec(0.7, 1.0), gravity = 0"), HELD], wall=61)


def side_platform(r, lab, ed, project, problems, play_button, text):
    """Lesson 4's "A moving platform": New script platform, the page's lines typed, Play, a jump onto the platform when it is at the right
    end of its path (read over the live link), then pictures while it carries the bean."""
    import re
    block = re.findall(r"```lua\n(.*?)\n```", text[text.index("## A moving platform"):text.index("## What you have")], re.S)[0]
    r.click("Code", step="platform step 1: the Code view")
    ed.settle(30)
    new = [i for i in lab.vis() if "New script" in (i.text or "") or "New script" in (i.label or "")]
    if not new:
        r.click("Code", step="platform step 1: the Files list")
        ed.settle(30)
        new = [i for i in lab.vis() if "New script" in (i.text or "") or "New script" in (i.label or "")]
    if not lab.press(sorted(new, key=lambda i: i.centre[0]), "platform step 1: New script", "a New script button"):
        return
    ed.settle(20)
    ed.type("platform")
    ed.settle(8)
    lab.press([i for i in lab.vis() if i.popup and i.text.strip() == "Make"], "platform step 1: Make", "the Make button")
    ed.settle(40)
    script = project / "scripts" / "platform.lua"
    if not script.exists():
        r.gap("platform step 1", "scripts/platform.lua made", "no such file")
        return
    ed.click_at(900, 400)
    ed.settle(8)
    ed.key("a", "ctrl")
    ed.key("Delete")
    ed.settle(15)
    for k, line in enumerate(block.split("\n")):
        if k:
            ed.key("Return")
        if line:
            ed.type(line)
    ed.settle(20)
    r.shot("platform-typed")
    ed.key("s", "ctrl")
    ed.settle(120)
    r.shot("platform-saved")
    want = [l.strip() for l in block.split("\n") if l.strip()]
    have = [l.strip() for l in script.read_text().split("\n") if l.strip()]
    lab.say(f"platform step 2: on disk as the page says: {want == have}")
    problems("platform step 2")

    def where():   # the platform (the first rigid body that answers) and the camera (it follows the bean), from the dungeon's start
        return lab.lua("local d = twod.dungeon('dungeon'); local p; for i = 1, 200 do local ok, v = pcall(twod.where, i); if ok and v then p = v; break end end; "
                       "local cx, cy = twod.camera(); if p and d then print('PF', p.x - d.start.x, p.y - d.start.y, cx - d.start.x, cy - d.start.y) else print('PF none') end")

    if not play_button("platform-play"):
        return
    lab.say(f"platform play: lift and bean from the start: {where()}")
    import re as _re
    for n in range(80):   # wait for the platform at the right end of its path
        m = _re.search(r"PF[\s,]+(-?[\d.e+-]+)", where())
        if m and float(m.group(1)) > 2.8:
            break
        ed.settle(6)
    r.shot("platform-right-end")
    lab.say(f"platform: at the right end: {where()}")
    ed.input([{"keydown": "D"}, {"keydown": "Space"}, {"wait": 4}, {"keyup": "Space"}, {"wait": 24}, {"keyup": "D"}, {"wait": 20}], timeout=120.0)
    r.shot("platform-jumped")
    lab.say(f"platform: after the jump: {where()}")
    for n in range(8):
        ed.settle(30)
        r.shot(f"platform-ride-{n}")
        lab.say(f"platform: ride {n}: {where()}")
    problems("platform play")
    ed.key("F2")
    ed.settle(40)
    r.shot("platform-back")


def lessonS4P(r):
    """Lesson 4 typed as the page says, then its moving platform."""
    series1_import(r, "lesson-4-side-scroller.md", "my dungeon from the side", "Side-scroller",
                   ["kenney_scribble-platformer/Spritesheet/spritesheet_default.png"]
                   + [f"{PLATFORM_PACK}/{n}.png" for n in ("character_roundGreen", "character_handGreen", "character_roundRed", "item_sword", "item_bow",
                                                           "item_spear", "item_arrow", "tile_coin", "tile_door")],
                   [], wall=61, extra=side_platform, by_file=True)


def lessonHUD(r):
    """Diagnosis for lesson 2: in a 2D kit project with its dungeon made, are the script's words on screen in the editor and in Play;
    where is the 2D tab's Save after Make dungeon."""
    import kkui
    lab = Lab(r)
    ed = r.ed
    first = ed.port
    r.click("New project", step="New project")
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type("hud check")
    ed.settle(5)
    r.click("2D top-down dungeon", exact=False, step="the kit tile")
    ed.settle(10)
    try:
        r.click("Make and open", step="Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, "hud_check")
    if child is None:
        return
    r.ed = child
    ed = child
    ed.settle(150)
    r.shot("opened")
    lab.say(f"after opening: problems {ed.problems()[:2]}")
    ed.key("p", "ctrl", "shift")
    ed.settle(10)
    ed.type("2D")
    ed.settle(10)
    ed.key("Return")
    ed.settle(30)
    smooth = ed.frame().find(text="Smooth")
    if smooth:
        ed.click_at(1000, smooth[0].centre[1] - 58)
        ed.settle(10)
        r.click("assets/kenney/tilesheet.png", step="the sheet")
        ed.settle(10)
    r.click("Add tile picture", step="Add tile picture")
    ed.settle(30)
    for _ in range(10):
        if ed.frame().find(text="Make dungeon"):
            break
        ed.wheel(940, 900, -6)
        ed.settle(10)
    r.click("Make dungeon", step="Make dungeon")
    ed.settle(60)
    r.shot("made")
    lab.say(f"after Make dungeon: problems {ed.problems()[:2]}")
    for n in range(1, 13):
        saves = [i for i in lab.vis() if i.text == "Save" and i.centre[1] > 440 and 430 < i.centre[0] < 1470]
        if saves:
            break
        ed.wheel(940, 800, 8)
        ed.settle(8)
    r.shot("scrolled-up")
    lab.say(f"Save after {n} scroll steps up: {[(i.window[-30:], [round(v) for v in i.rect]) for i in saves]}")
    if saves:
        lab.press(saves, "Save in the 2D tab", "Save")
        ed.settle(40)
        r.shot("saved")
    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    lab.press(got, "Play", "the green Play button")
    ed.settle(120)
    r.shot("play-engine")
    clients = json.loads(subprocess.run(["hyprctl", "clients", "-j"], capture_output=True, text=True).stdout)
    mine = [c for c in clients if c.get("pid") == OPENED[-1]]
    lab.say(f"the opened editor's window(s) on screen: {[(c['at'], c['size']) for c in mine]}")
    if mine:   # a picture of this window only, as the compositor shows it
        (x, y), (w, h) = mine[0]["at"], mine[0]["size"]
        subprocess.run(["grim", "-g", f"{x},{y} {w}x{h}", str(r.out / "play-screen.png")])
    lab.say(f"in Play: problems {ed.problems()[:2]}; lua sees: " + lab.lua("print('UT', window and window.size and window.size() or 'no window.size')"))
    ed.key("F2")
    ed.settle(40)
    r.shot("back")
    env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
    project = pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])
    got_file = sorted(f.name for f in project.rglob("twod_project.json"))
    lab.say(f"twod_project.json after the 2D tab's Save: {got_file}")
    script = project / "scripts" / "dungeon_game.lua"   # diagnosis only: change the file so the script reloads, as a save in the Code view does
    script.write_text(script.read_text() + "\n")
    ed.settle(180)
    r.shot("reloaded")
    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    lab.press(got, "Play after a reload", "the green Play button")
    ed.settle(120)
    r.shot("play-after-reload")
    lab.say(f"after the reload, in Play: problems {ed.problems()[:2]}")
    ed.key("F2")
    ed.settle(40)
    r.shot("back-after-reload")
    r.click("Code", step="the Code view")
    ed.settle(40)
    r.shot("code-view")
    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    lab.press(got, "Play from the Code view", "the green Play button")
    ed.settle(150)
    r.shot("play-from-code")
    ed.key("F2")
    ed.settle(40)
    r.shot("back-from-code")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def node_lesson(r, page, nodes_file, graph_file, name, play_keys, ground=None, mistakes=False, after=None):
    """A series 2 node lesson by mouse, from the page's own words: every "Add" step (Space, type the node's name, Enter), every typed value
    (click the box beside the pin), every "Drag from ... to ..." step, Ctrl+S, then Play. The saved graph is compared with the page's graph."""
    import math
    import re
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    text = (root / "docs" / "manual" / page).read_text()
    snap = root / "tools" / "lessons" / "node_lesson"
    defs = json.loads((snap / nodes_file).read_text())
    full = lambda n: f"{n['title']} ({n['role']})" if n["role"] else n["title"]
    by_name = {full(n): n for n in defs}
    steps = []
    for line in text.split("\n"):
        m = re.match(r"(\d+)\. \*\*Add (.+?)\*\* \(section \*\*(.+?)\*\*\)\.(?: Type: (.*))?", line)
        if m:
            steps.append((int(m[1]), "add", m[2], re.findall(r"\*\*(.+?)\*\* `(.*?)`", m[4] or "")))
            continue
        m = re.match(r"(\d+)\. Drag from the (.+?) of \*\*(.+?)\*\* (back )?to the (.+?) of \*\*(.+?)\*\*[. ]", line)
        if m:
            steps.append((int(m[1]), "drag", m[2], m[3], m[5], m[6], bool(m[4])))
    adds = [t for t in steps if t[1] == "add"]
    for t in adds:   # "(the coin places, copy 2)": the same kind of node as the first one of that name
        by_name.setdefault(t[2], by_name[re.sub(r" \(copy \d+\)$", "", re.sub(r", copy \d+\)$", ")", t[2]))])
    lab.say(f"the page has {len(adds)} Add steps and {len(steps) - len(adds)} Drag steps")
    if not new_blank(r, name):
        return
    ed = r.ed
    if ground:
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        ground_2d(r, lab, pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0]), *ground)
        ed.drag(940, 470, 940, 744)   # the bottom panel back to its height, so the node canvas has room
        ed.settle(20)
        r.shot("ground-done")
    r.click("Graph", step="the Graph icon")
    ed.settle(40)
    r.shot("graph-view")
    lab.dump("graph-view")
    if not ed.frame().find(label="##area") and not r.click("New graph", step="New graph"):
        r.click("graphPick", exact=False, step="the graph picker")
        ed.settle(10)
        r.shot("graph-picker")
        r.click("New graph", step="New graph")
    ed.settle(30)
    r.shot("new-graph")
    area = [i for i in lab.vis() if "##area" in i.label]
    if not area:
        lab.dump("no-area")
        r.gap("the canvas", "an empty node canvas", "not found")
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))
        return
    ax0, ay0, ax1, ay1 = area[0].rect
    lab.say(f"canvas on screen: {[round(v) for v in (ax0, ay0, ax1, ay1)]}")
    m = re.search(r"\*\*Name the graph\.\*\*.*?type `(.+?)`", text)
    if m:
        # the probe does not list plain text or input boxes (G11): the Name box is the row above the Variables section's heading
        head = [i for i in lab.vis() if "Variables" in (i.text or i.label or "") and i.centre[0] > ax1]
        lab.say(f"naming: the Variables heading in the inspector: {[(i.window, [round(v) for v in i.rect]) for i in head]}")
        if head:
            ed.click_at(int(head[0].rect[0] + 130), int(head[0].centre[1] - 32))
            ed.settle(8)
            ed.key("a", "ctrl")
            ed.type(m[1])
            r.shot("name-typed")
            ed.input([{"keydown": "Return"}, {"wait": 2}, {"keyup": "Return"}, {"wait": 6}])
            ed.settle(10)
            r.shot("named")
        else:
            r.gap("Name the graph", "a Name box in the inspector", "no Variables heading right of the canvas")
    if "**Make room.**" in text:   # the page: hide the side bar, the bottom panel and the inspector with the buttons at the top right
        for tip in ("Side bar.", "Bottom panel.", "Inspector."):
            lab.press([i for i in lab.vis() if i.tip.startswith(tip) and i.centre[1] < 30], f"Make room: {tip}", f"the {tip} button at the top right")
            ed.settle(15)
        r.shot("made-room")
        area = [i for i in lab.vis() if "##area" in i.label]
        if area:
            ax0, ay0, ax1, ay1 = area[0].rect
        lab.say(f"canvas after making room: {[round(v) for v in (ax0, ay0, ax1, ay1)]}")
    spot = {}
    fs = 15   # the editor's text size at scale 1, as measured from a run's pictures (a row of pins is 22 canvas units)

    def runs():   # the rectangles of the text drawn on the canvas (the words themselves are not in a draw list)
        got = ed.ask("ui_texts").get("texts", [])
        return [t["rect"] for t in got if t.get("visible") and ax0 - 2 <= t["rect"][0] <= ax1 and ay0 - 2 <= t["rect"][1] <= ay1
                and t["rect"][2] - t["rect"][0] >= 4 and t["rect"][3] - t["rect"][1] >= 6]   # box edges and rules are drawn from the font sheet too

    runs()   # the first call only starts the engine's list of drawn text
    ed.settle(10)

    def geom():
        pad, header, row = round(fs * 0.6), round(fs * 1.6), round(fs * 1.45)
        return pad, header, row

    def row_y(nm, i):
        _, header, row = geom()
        return spot[nm][1] + (header + row * (i + 0.5)) * z

    # Pin and box places as khy::editor::layoutNode (engine/src/EditorGraph.cpp) puts them. ImGui sizes a font by its ascent plus
    # descent, so a text is as wide as the same font at em = size / that.
    from PIL import ImageFont
    font_file = str(pathlib.Path(r.bin) / "runtime" / "assets" / "fonts" / "Inter-Regular.ttf")
    big = ImageFont.truetype(font_file, 1000)
    font = ImageFont.truetype(font_file, fs / (sum(big.getmetrics()) / 1000))
    typed, wired = {}, set()

    def shown_label(q):
        return "" if q["type"] == "flow" and (not q["label"] or q["name"] == ">") else (q["label"] or q["name"])

    def node_width(node):
        d = by_name[node]
        pad, space, value_min = round(fs * 0.6), round(fs * 1.3), round(fs * 3.5)
        widest = font.getlength(d["title"]) + 2 * pad + fs * 2.9
        for i in range(max(len(d["inputs"]), len(d["outputs"]))):
            w = 0.0
            if i < len(d["inputs"]):
                q = d["inputs"][i]
                w += space + font.getlength(shown_label(q))
                if q["type"] != "flow" and (node, q["name"]) not in wired:
                    shown = typed.get((node, q["name"])) or q["default"] or "?"
                    w += pad + min(max(value_min, font.getlength(shown) + pad), round(fs * 16))
            if i < len(d["outputs"]):
                w += 2 * pad + font.getlength(shown_label(d["outputs"][i])) + space
            widest = max(widest, w)
        return max(round(fs * 9), math.ceil(widest))

    def press_key(key):
        ed.input([{"keydown": key}, {"wait": 2}, {"keyup": key}, {"wait": 6}])

    # Where each node goes, as a reader does it: the nodes are added and typed in at 57% (four wheel notches out), where the nodes still
    # show their pin names and value boxes (below 50% they do not, gap G95). A graph too big for one screen goes on further down, and the
    # canvas is moved with a right drag. The wheel goes further out only for a wire too long to see both of its ends.
    ADD = 4

    def full_size(t):
        nm, values = t[2], dict(t[3])
        for q in by_name[nm]["inputs"]:
            if (q["label"] or q["name"]) in values:
                typed[(nm, q["name"])] = values[q["label"] or q["name"]]
        pad, header, row = geom()
        rows = max(len(by_name[nm]["inputs"]), len(by_name[nm]["outputs"]), 1)
        return node_width(nm), header + row * rows + round(pad * 0.5)

    sizes = [full_size(t) for t in adds]
    typed.clear()
    bottom = ay1 - 135 if "**Make room.**" in text else min(ay1, 615)   # the checker's hint list under the canvas takes its bottom
    left, top = ax0 + 14, ay0 + 10
    vis_w, vis_h = ax1 - 16 - left, bottom - top
    rows, row, x = [], [], 0.0
    for w, h in sizes:
        if row and x + w > vis_w / 1.15 ** -ADD:
            rows.append(row)
            row, x = [], 0.0
        row.append((x, h))
        x += w + 36
    rows.append(row)
    plan, page_tops, y = [], [0.0], 0.0   # plan: (canvas x, canvas y, screen number)
    for row in rows:
        tall = max(h for _, h in row)
        if y + tall - page_tops[-1] > vis_h / 1.15 ** -ADD and y > page_tops[-1]:
            page_tops.append(y)
        plan += [(x, y, len(page_tops) - 1) for x, _ in row]
        y += tall + 26
    notches, z = 0, 1.0
    org = [float(left), float(top)]   # where the layout's (0, 0) is on screen now
    lab.say(f"layout: {len(adds)} nodes, {len(rows)} rows on {len(page_tops)} screen(s) at {ADD} wheel notches out (zoom {1.15 ** -ADD:.3f}), "
            f"canvas {[round(v) for v in (ax0, ay0, ax1, bottom)]}")

    def zoom_to(n):
        nonlocal notches, z
        if n == notches:
            return
        mx, my = int(left + vis_w / 2), int(top + vis_h / 2)
        ed.wheel(mx, my, notches - n)
        ed.settle(10)
        f = 1.15 ** (notches - n)   # the point under the pointer stays where it is
        for k, (sx, sy) in spot.items():
            spot[k] = (mx + (sx - mx) * f, my + (sy - my) * f)
        org[0], org[1] = mx + (org[0] - mx) * f, my + (org[1] - my) * f
        notches, z = n, 1.15 ** -n

    def pan_by(dx, dy):
        while max(abs(dx), abs(dy)) > 6:   # a right press that does not move would open the node search
            cx, cy = (int(max(-(m - 40), min(m - 40, d))) for d, m in ((dx, vis_w), (dy, vis_h)))
            sx = int(left + 20 if cx >= 0 else left + vis_w - 20)
            sy = int(top + 20 if cy >= 0 else top + vis_h - 20)
            ed.drag(sx, sy, sx + cx, sy + cy, button=3)
            ed.settle(8)
            for k, (px, py) in spot.items():
                spot[k] = (px + cx, py + cy)
            org[0] += cx
            org[1] += cy
            dx -= cx
            dy -= cy

    def show_page(k):
        zoom_to(ADD)
        pan_by(left - org[0], top - page_tops[k] * z - org[1])

    def show(ends):
        """Both ends of a wire (or one pin twice) on screen: at 57% when they fit, further out only when they do not."""
        for n in range(ADD, 10):
            zoom_to(n)
            a, b = ends()
            if abs(a[0] - b[0]) <= vis_w - 60 and abs(a[1] - b[1]) <= vis_h - 40:
                break
        a, b = ends()
        if not all(left + 10 <= q[0] <= left + vis_w - 10 and top + 5 <= q[1] <= top + vis_h - 5 for q in (a, b)):
            pan_by(left + vis_w / 2 - (a[0] + b[0]) / 2, top + vis_h / 2 - (a[1] + b[1]) / 2)
        return ends()

    n_add, far = 0, []
    for t in steps:
        num = t[0]
        if t[1] == "add":
            nm, values = t[2], t[3]
            show_page(plan[n_add][2])
            x, y = int(org[0] + plan[n_add][0] * z), int(org[1] + plan[n_add][1] * z)
            n_add += 1
            spot[nm] = (x, y)
            ed.move(x, y)
            ed.settle(4)
            press_key("Space")
            if n_add == 1:
                r.shot(f"step{num}-search")
            ed.type(by_name[nm]["title"])
            ed.settle(8)
            if by_name[nm]["title"] == "Remember":
                r.shot(f"step{num}-search-remember")   # batch 49: the exact title comes first (G74)
            if n_add in (1, 4, 6):
                r.shot(f"step{num}-search-typed")
            press_key("Return")
            ed.settle(10)
            d = by_name[nm]
            for label, value in values:
                i = next(k for k, q in enumerate(d["inputs"]) if (q["label"] or q["name"]) == label)
                pad = geom()[0]
                bx = int(spot[nm][0] + (fs * 0.75 + font.getlength(label) + pad * 0.6) * z + 9)   # inside the box beside the label
                by = int(row_y(nm, i))
                ed.move(bx, by)
                ed.settle(15)
                ed.click_at(bx, by)
                ed.settle(8)
                ed.type(value)
                press_key("Return")
                ed.settle(8)
                typed[(nm, d["inputs"][i]["name"])] = value
            r.shot(f"step{num}-added")
        else:
            _, _, pa, a, pb, b, back = t

            def pin(node, phrase, side):
                pins = by_name[node][side]
                if phrase == "white pin":
                    k = next(i for i, q in enumerate(pins) if q["type"] == "flow")
                else:
                    word = re.search(r"\*\*(.+?)\*\*", phrase)[1]
                    k = next(i for i, q in enumerate(pins) if (q["label"] or q["name"]) == word)
                x, _ = spot[node]
                if side == "inputs":
                    return (int(x), int(row_y(node, k))), pins[k]["name"]
                return (int(x + node_width(node) * z), int(row_y(node, k))), pins[k]["name"]

            sides = ("inputs", "outputs") if back else ("outputs", "inputs")   # "back": the page starts at the input end
            try:
                into = pin(a, pa, "inputs")[1] if back else pin(b, pb, "inputs")[1]
                start, end = show(lambda: (pin(a, pa, sides[0])[0], pin(b, pb, sides[1])[0]))
            except (StopIteration, ValueError, KeyError) as why:
                r.gap(f"step {num}", f"the pins {pa} of {a} and {pb} of {b}", f"not found: {why!r}")
                continue
            if notches != ADD:
                far.append((num, round(z * 100)))
            ed.drag(start[0], start[1], end[0], end[1])
            ed.settle(8)
            wired.add((a if back else b, into))
            r.shot(f"step{num}-wired")
    lab.say(f"wires that needed the wheel further out than 57% (step, percent): {far or 'none'}")
    zoom_to(ADD)
    ed.key("s", "ctrl")
    ed.settle(60)
    r.shot("saved")
    project = None
    try:
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        project = pathlib.Path(env.split("KHY_PROJECT_DIR=", 1)[1].split("\0", 1)[0])
    except (OSError, IndexError):
        pass
    saved = sorted(project.glob("graphs/*.graph.json")) if project else []
    lab.say(f"saved graph files: {[f.name for f in saved]}")
    if saved:
        got = json.loads(saved[-1].read_text())
        want = json.loads((snap / graph_file).read_text())
        (r.out / "saved.graph.json").write_text(saved[-1].read_text())
        gids = [n["id"] for n in sorted(got["nodes"], key=lambda n: n["id"])]
        wids = [n["id"] for g in dict.fromkeys(d["group"] for d in defs) for n in defs if n["group"] == g]   # the page adds group by group
        gn = {n["id"]: n for n in got["nodes"]}
        wn = {n["id"]: n for n in want["nodes"]}
        remap = dict(zip(gids, wids))
        types = [(wn[w]["type"], gn[g]["type"]) for g, w in zip(gids, wids) if wn[w]["type"] != gn[g]["type"]]
        values = [(wn[w]["type"], wn[w].get("values", {}), gn[g].get("values", {})) for g, w in zip(gids, wids) if wn[w].get("values", {}) != gn[g].get("values", {})]
        have = {(remap.get(l["from"][0]), l["from"][1], remap.get(l["to"][0]), l["to"][1]) for l in got["links"]}
        need = {(l["from"][0], l["from"][1], l["to"][0], l["to"][1]) for l in want["links"]}
        lab.say(f"graph against the page's: {len(gids)} of {len(wids)} nodes; wrong types {types[:5]}; wrong values {values[:5]}; "
                f"links {len(have & need)} of {len(need)}; missing {sorted(need - have)[:8]}; extra {sorted(have - need, key=str)[:8]}")
    e, w, probs = ed.problems()
    lab.say(f"problems before Play: {e} errors, {w} warnings: " + " | ".join(str(q.get('text'))[:200] for q in probs[:4]))
    play = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    if lab.press(play, "Play", "the green Play button"):
        ed.settle(120)
        r.shot("play-start")
        for i, (key, frames) in enumerate(play_keys):
            ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 20}], timeout=120.0)
            r.shot(f"play-after-{i + 1}-{key}")
            lab.say(f"after {key} for {frames} frames: camera " + lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")[:80])
        e, w, probs = ed.problems()
        lab.say(f"problems after Play: {e} errors, {w} warnings: " + " | ".join(str(q.get('text'))[:200] for q in probs[:4]))
        ed.key("F2")
        ed.settle(40)
        r.shot("back")
    if after:   # a check of its own on the graph just made: it gets this function's names (spot, z, font, ed, lab, ...)
        after(dict(locals()))
    if not mistakes:
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))
        return

    def resolve(label):
        if label in by_name:
            return label
        got = [k for k in by_name if by_name[k]["title"] == label]
        if len(got) != 1:
            raise ValueError(f"{label}: {len(got)} nodes of that name")
        return got[0]

    def pin_at(node, side, word=None):
        pins = by_name[node][side]
        k = next(i for i, q in enumerate(pins) if (q["type"] == "flow" if word is None else (q["label"] or q["name"]) == word))
        x = spot[node][0] if side == "inputs" else spot[node][0] + node_width(node) * z
        return (int(x), int(row_y(node, k))), k

    def findings(tag):
        rows = sorted({i.text or i.label for i in lab.vis() if re.search(r"G0\d\d|not a number|Not connected|No problems|\d+ errors?\b|\bhints?\b", (i.text or "") + (i.label or ""))})
        e, w, probs = ed.problems()
        lab.say(f"{tag}: graph panel texts {rows[:14]}; editor problems {e} errors, {w} warnings")

    def play_check(tag):
        play = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if lab.press(play, tag, "the green Play button"):
            ed.settle(120)
            r.shot(f"{tag}-play-start")
            before = lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")[:80]
            for key, frames in play_keys[:2]:
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 20}], timeout=120.0)
            r.shot(f"{tag}-play-keys")
            lab.say(f"{tag}: camera before {before} after the keys {lab.lua("local p = camera.position(); print('UT', p.x, p.y, p.z)")[:80]}")
            ed.key("F2")
            ed.settle(40)

    part = text[text.index("## Make a mistake on purpose"):]
    m1 = re.search(r"Take off the wire between \*\*(.+?)\*\* and \*\*(.+?)\*\*", part)
    a, b = resolve(m1[1]), resolve(m1[2])
    start, end = show(lambda: (pin_at(a, "outputs")[0], pin_at(b, "inputs")[0]))
    mid = (int((start[0] + end[0]) / 2), int((start[1] + end[1]) / 2))
    ed.move(*mid)
    ed.settle(10)
    r.shot("mistake1-on-wire")
    ed.input([{"keydown": "Left Alt"}, {"wait": 2}, {"move": list(mid)}, {"wait": 3}, {"down": 1}, {"wait": 2}, {"up": 1}, {"wait": 3}, {"keyup": "Left Alt"}, {"wait": 6}])
    ed.settle(20)
    r.shot("mistake1-wire-off")
    findings("mistake 1, wire off")
    ed.key("s", "ctrl")   # the page: the game runs the saved graph
    ed.settle(60)
    play_check("mistake1")
    ed.settle(20)
    r.shot("mistake1-after-play")
    ed.drag(start[0], start[1], end[0], end[1])
    ed.settle(20)
    r.shot("mistake1-fixed")
    findings("mistake 1, fixed")
    ed.key("s", "ctrl")
    ed.settle(60)

    m2 = re.search(r"Click the box next to \*\*(.+?)\*\* on (?:the )?\*\*(.+?)\*\*(?:(?: node)? \(?labelled \*(.+?)\*\)?)? and type `(.+?)` instead of `(.+?)`", part)
    node = resolve(f"{m2[2]} ({m2[3]})" if m2[3] else m2[2])
    i = next(k for k, q in enumerate(by_name[node]["inputs"]) if (q["label"] or q["name"]) == m2[1])
    show(lambda: (pin_at(node, "inputs", m2[1])[0],) * 2)
    zoom_to(ADD)
    pan_by(left + vis_w / 3 - spot[node][0], top + vis_h / 2 - row_y(node, i))   # the box is right of the pin: keep it well on screen
    bx = int(spot[node][0] + (fs * 0.75 + font.getlength(m2[1]) + geom()[0] * 0.6) * z + 9)
    by = int(row_y(node, i))
    ed.move(bx, by)
    ed.settle(15)
    ed.click_at(bx, by)
    ed.settle(8)
    ed.key("a", "ctrl")
    ed.type(m2[4])
    r.shot("mistake2-wrong-typing")
    press_key("Return")   # the page: the box does not take it
    ed.settle(20)
    r.shot("mistake2-refused")
    findings("mistake 2, refused")
    press_key("Escape")
    ed.settle(20)
    r.shot("mistake2-closed")
    findings("mistake 2, closed")

    m3 = re.search(r"Drag from the \*\*(.+?)\*\* pin of \*\*(.+?)\*\*(?: \(labelled \*(.+?)\*[^)]*\))?.*? to the \*\*(.+?)\*\* pin of \*\*(.+?)\*\*(?: \(labelled \*(.+?)\*[^)]*\))?", part)
    a3, b3 = (resolve(f"{n} ({role})" if role else n) for n, role in ((m3[2], m3[3]), (m3[5], m3[6])))
    start, end = show(lambda: (pin_at(a3, "outputs", m3[1])[0], pin_at(b3, "inputs", m3[4])[0]))
    acts = [{"move": list(start)}, {"wait": 3}, {"down": 1}, {"wait": 3}]
    for k in range(1, 15):
        acts += [{"move": [start[0] + (end[0] - start[0]) * k / 14, start[1] + (end[1] - start[1]) * k / 14]}, {"wait": 1}]
    ed.input(acts + [{"wait": 5}])
    r.shot("mistake3-dragging")
    findings("mistake 3, while dragging")
    ed.input([{"up": 1}, {"wait": 8}])
    r.shot("mistake3-released")
    findings("mistake 3, released")
    ed.key("s", "ctrl")
    ed.settle(60)
    r.shot("mistakes-saved")
    if saved:
        got = json.loads(sorted(project.glob("graphs/*.graph.json"))[-1].read_text())
        want = json.loads((snap / graph_file).read_text())
        lab.say(f"after the three mistakes: {len(got['nodes'])} nodes, {len(got['links'])} links (the page's graph {len(want['links'])}); "
                f"values changed: {sum(x.get('values', {}) != y.get('values', {}) for x, y in zip(sorted(got['nodes'], key=lambda n: n['id']), (wn[w] for w in wids)))}")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lessonN1(r):
    node_lesson(r, "lesson-n1-3d-base-nodes.md", "nodes.json", "walk.graph.json", "my_first_3d", [("W", 60), ("W", 90), ("D", 45)], mistakes=bool(os.environ.get("LESSONS_MISTAKES")))


def open_code(r, lab, name, tag):
    """Shows the script in the Code view the way a reader does: its tab at the top when it has one, else its row in the Files list, double-clicked.
    Clicking the Code icon while the Code view is open hides the list (b59), so the icon is clicked only while neither is on screen. A script that
    Add component just made is not in the list (b59): its tab is open."""
    ed = r.ed

    def bar():
        return [i for i in lab.vis() if i.window == "##EditorTabs" and (i.text or "").strip().endswith(".lua")]

    def rows():
        return [i for i in lab.vis() if (i.text or "").strip() == name and "SideBar" in i.window]

    def click_tab():
        # b59's probe gives a code tab the rectangle of its neighbour and leaves one out, so the tab bar is walked with the pointer and clicked
        # where the hover names this file
        seen = bar()
        if seen:
            y = seen[0].centre[1]
            left = min(i.rect[0] for i in seen)
            right = max(i.rect[2] for i in seen)
        else:   # a single open file's tab is not in the probe (b63): walk the strip under the menu bar
            y, left, right = 38, 580, 760
        x = left - 140
        while x < right + 160:
            ed.input([{"move": [x, y]}, {"wait": 3}])
            if ed.frame().hover.get("item", "").startswith(name + "###"):
                r.banner(f"{tag}: the tab {name}")
                ed.click_at(x, y)
                ed.settle(30)
                return True
            x += 40
        return False
    for _ in range(2):
        if bar() or rows():
            break
        r.click("Code", step=f"{tag}: the Code view")
        ed.settle(20)
    if click_tab():
        return True
    if not rows():   # the Files list was hidden, or another view is up
        r.click("Code", step=f"{tag}: the Code view again")
        ed.settle(20)
        if click_tab():
            return True
    if not rows():
        r.gap(f"{tag}: open {name}", f"{name} in the Files list or as a tab", "neither could be clicked")
        raise RuntimeError(f"{tag}: could not open {name}; stopping so nothing is typed into another file")
    x, y = rows()[0].centre
    for _ in range(3):
        r.banner(f"{tag}: open {name}")
        # press, release, press, release with nothing between: software drawing is too slow for the harness's paced double click
        ed.input([{"move": [x, y]}, {"wait": 6}, {"down": 1}, {"up": 1}, {"down": 1}, {"up": 1}, {"wait": 6}])
        ed.settle(30)
        if click_tab():
            return True
    # at a few frames a second even a quick double click can be too slow: the row's menu has Open Script
    ed.input([{"move": [x, y]}, {"wait": 6}, {"down": 3}, {"wait": 2}, {"up": 3}, {"wait": 6}])
    ed.settle(20)
    if lab.press([i for i in lab.vis() if i.popup and i.text.strip() == "Open Script"], f"{tag}: Open Script", "Open Script in the file's menu"):
        ed.settle(30)
        if click_tab() or bar():
            lab.say(f"{tag}: opened {name} with the file menu's Open Script (the double click was too slow here)")
            return True
    r.shot(f"{tag}-no-tab")
    lab.dump(f"{tag}-no-tab")
    r.gap(f"{tag}: open {name}", f"a double-click on {name} opens its tab", "no tab came")
    raise RuntimeError(f"{tag}: could not open {name}; stopping so nothing is typed into another file")


def lesson0e(r, then=None):
    """Lesson 0e: from the cube of 0d (its floor, cube and typed script made first, the same way), five coins, their trigger areas and
    script, a goal, the counter in main.lua, Play with held arrows to every coin and the goal, R, and the page's mistake."""
    import re
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    blocks = lambda n: re.findall(r"```lua\n(.*?)\n```", (root / "docs" / "manual" / n).read_text(), re.S)
    keys, update = blocks("lesson-0d-make-the-cube-a-player.md")[:2]
    coin_top, coin_update, goal_update, main_lines = blocks("lesson-0e-goal-and-score.md")[:4]
    if not new_blank(r, "lesson_0e_score"):
        return
    ed = r.ed

    def save_facts():
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))

    def problems(tag):
        e, w, rows = ed.problems()
        lab.say(f"{tag}: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:4]))

    def script(name):
        return lab.project_file("scripts", name)

    def insert(name, block, after, tag):
        lines = script(name).read_text().split("\n")
        if after is None:
            at = max(i for i, l in enumerate(lines) if l.strip())
        else:
            at = next((i for i, l in enumerate(lines) if l.strip().startswith(after)), None)
        if at is None:
            r.gap(tag, f"a line starting '{after}'", f"not in {name}")
            return False
        ed.click_at(900, 600)
        ed.settle(8)
        ed.key("Home", "ctrl")
        for _ in range(at):
            ed.key("Down")
        ed.key("End")
        ed.settle(5)
        if after is None:
            ed.key("Return")
        for line in block.split("\n"):
            ed.key("Return")
            ed.type(line)
        ed.settle(20)
        r.shot(tag)
        ed.key("s", "ctrl")
        ed.settle(90)
        want = [l.strip() for l in block.split("\n") if l.strip()]
        have = [l.strip() for l in script(name).read_text().split("\n") if l.strip()]
        ok = any(have[i:i + len(want)] == want for i in range(len(have)))
        lab.say(f"{tag}: the block in {name} as typed: {ok}")
        if not ok:
            (r.out / f"{tag}-{name}").write_text(script(name).read_text())
        return ok

    def add_component(word, step):
        lab.to_top()
        lab.scroll_to("Add component", step)
        if not lab.press(lab.named("Add component", popup=False), step, "'Add component' in the Inspector"):
            return False
        ed.settle(12)
        if not lab.press(lab.named(word, popup=True), step, f"'{word}' in the Add component menu"):
            return False
        ed.settle(50)
        r.shot(f"component-{step.split(':')[0].replace(' ', '-')}-{word.split()[0].lower()}")
        return True

    def position(x, y, z, step, row="Position"):
        n_row = 1 if row == "Scale" else 0
        lab.to_top()
        for n, v in enumerate((x, y, z)):
            rows = lab.triples()
            if len(rows) <= n_row:
                r.gap(step, f"the three {row} boxes", f"{len(rows)} rows of three boxes on screen")
                return False
            lab.say(f"{step}: {row} box {n} tip {rows[n_row][n].tip[:40]!r} shows {rows[n_row][n].shown or rows[n_row][n].text!r}")
            lab.number(rows[n_row][n], v, step)
        r.shot(f"typed-{row}-{x}-{z}".replace(".", "_"))
        return True

    def remove_collider(step):
        lab.to_top()
        bins = []
        for _ in range(14):
            bins = [i for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith("Take") and "ollider" in i.tip]
            if bins:
                break
            insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
            ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 400, -2)
            ed.settle(10)
        lab.press(bins, step, "the bin button beside Collider")
        ed.settle(30)

    # setup: lesson 0b's floor and cube, lesson 0d's script on the cube
    if not lab.add("Plane", "setup: floor") or not lab.add("Cube", "setup: cube"):
        return
    three = lab.triple(None)
    if three:
        lab.number(three[1], "3", "setup: cube at height 3")
    lab.rigid_body("setup: Rigid body")
    pick_row(lab, "Cube", "setup: click Cube")
    ed.settle(20)
    if not add_component("Script", "setup: cube Script"):
        return
    ed.settle(30)
    if not (insert("cube.lua", keys, "-- copy is", "setup-keys") and insert("cube.lua", update, "update = function(copy, dt)", "setup-update")):
        save_facts()
        return
    r.click("Scene", step="back to the Scene view")
    ed.settle(30)
    # one coin
    if not lab.add("Sphere", "step 2: + Sphere"):
        return
    position("2", "0.2", "0", "step 2: Position")
    position("0.6", "0.6", "0.6", "step 2: Scale", row="Scale")
    lab.tint(("1", "0.85", "0.1"), "step 2: Tint")
    r.shot("step2-coin")
    remove_collider("step 3: remove the Collider")
    add_component("Trigger area", "step 4: Trigger area")
    kinds = sorted(lab.field("Kind") or lab.scroll_field("Kind"), key=lambda i: -i.centre[1])   # step 5: it stays Prop
    lab.say(f"step 5: the Kind box says {[i.shown or i.text for i in kinds][:2]}")
    r.shot("step5-kind")
    add_component("Script", "step 6: Script")
    r.shot("step6-script")
    name = "sphere.lua" if script("sphere.lua").exists() else "sphere2.lua"
    lab.say(f"step 6: the coin's file: {name} exists {script(name).exists()}")
    insert(name, coin_top, "-- copy is", "step7-coin-top")
    insert(name, coin_update, "update = function(copy, dt)", "step8-coin-update")
    problems("step 8")
    # four more coins
    r.click("Scene", step="step 9: Scene")
    ed.settle(30)
    last = "Sphere"
    for n, (x, z) in enumerate((("4", "0"), ("4", "-2"), ("4", "-4"), ("2", "-4"))):
        if n == 0:
            pick_row(lab, "Sphere", "step 9: click the coin")
            ed.settle(10)
        ed.key("d", "ctrl")
        ed.settle(30)
        position(x, "0.2", z, f"step 9: coin {n + 2}")
    r.shot("step10-five-coins")
    lab.say("step 10: scene rows " + str([i.text for i in lab.vis() if i.window.lower().find("scene") >= 0 and i.centre[0] < 360 and i.text][:30]))
    # the goal
    if not lab.add("Cylinder", "step 11: + Cylinder"):
        return
    position("-1", "0", "-4", "step 11: Position")
    lab.tint(("0.1", "0.8", "0.2"), "step 11: Tint")
    remove_collider("step 12: remove the Collider")
    add_component("Trigger area", "step 12: Trigger area")
    add_component("Script", "step 12: Script")
    insert("cylinder.lua", goal_update, "update = function(copy, dt)", "step13-goal")
    # the counter
    open_code(r, lab, "main.lua", "step 14")
    ed.settle(30)
    insert("main.lua", main_lines, None, "step14-main")
    problems("step 14")

    def play(tag, route):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, tag, "the green Play button"):
            return False
        ed.settle(90)
        r.shot(f"{tag}-start")
        for i, (key, frames) in enumerate(route):
            ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 30}], timeout=120.0)
            r.shot(f"{tag}-after-{i + 1}-{key}")
        return True

    if play("play", [("Right", 60), ("Up", 60), ("Left", 75)]):
        problems("play")
        ed.input([{"keydown": "R"}, {"wait": 3}, {"keyup": "R"}, {"wait": 30}])
        r.shot("play-new-round")
        ed.key("F2")
        ed.settle(40)
        r.shot("play-back")
    # the mistake: the line taken[copy] = true out of the coin's script
    open_code(r, lab, name, "mistake")
    ed.settle(30)
    lines = script(name).read_text().split("\n")
    at = next((i for i, l in enumerate(lines) if l.strip() == "taken[copy] = true"), None)
    if at is None:
        r.gap("mistake 1", "the line taken[copy] = true", f"not in {name}")
    else:
        ed.click_at(900, 400)
        ed.settle(5)
        ed.key("Home", "ctrl")
        for _ in range(at):
            ed.key("Down")
        ed.key("End")
        ed.key("Home", "shift")
        ed.key("Home", "shift")   # the whole line, its indent too
        ed.key("Delete")
        ed.key("Backspace")       # the empty line goes
        ed.settle(10)
        r.shot("mistake-deleted")
        ed.key("s", "ctrl")
        ed.settle(90)
        lab.say(f"mistake: the line is gone from {name}: {'taken[copy] = true' not in script(name).read_text()}")
        if play("mistake", [("Right", 60)]):
            ed.key("F2")
            ed.settle(40)
        ed.click_at(900, 400)
        ed.settle(5)
        ed.key("Home", "ctrl")
        for _ in range(at - 1):
            ed.key("Down")
        ed.key("End")
        ed.key("Return")
        ed.type(lines[at].strip())
        ed.key("s", "ctrl")
        ed.settle(90)
        lab.say(f"mistake fixed: the file is as before (ignoring indent): {[l.strip() for l in script(name).read_text().split(chr(10)) if l.strip()] == [l.strip() for l in lines if l.strip()]}")
        if play("fixed", [("Right", 60)]):
            problems("fixed")
            ed.key("F2")
            ed.settle(40)
    if then:
        then(dict(locals()))
    save_facts()


def lesson0f(r):
    """Lesson 0f by mouse, on top of 0e (made first, the same way): the enemy, its Rigid body and script, the lines in the cube's,
    coin's, goal's and main scripts, Play until it catches the cube, and the page's mistake."""
    lesson0e(r, then=lambda env: steps_0f(r, env))


def steps_0f(r, env):
    import re
    lab, ed, script, insert, add_component, position, play, problems = (env[k] for k in
        ("lab", "ed", "script", "insert", "add_component", "position", "play", "problems"))
    root = pathlib.Path(__file__).resolve().parents[2]
    page = (root / "docs" / "manual" / "lesson-0f-enemy-that-chases-you.md").read_text()
    cube_says, cube_top, enemy_top, enemy_update, coin_player, coin_new, goal_player, goal_new, main_new, mistake = re.findall(r"```lua\n(.*?)\n```", page, re.S)[:10]
    files = lambda: {f.name for f in script("main.lua").parent.glob("*.lua")}

    def open_file(name, tag):
        open_code(r, lab, name, tag)
        ed.settle(30)

    def replace(name, first, last, block, tag):
        """The page's "delete these lines and type these in their place": lines first..last (by their start) of the open file."""
        lines = script(name).read_text().split("\n")
        a = next((i for i, l in enumerate(lines) if l.strip().startswith(first)), None)
        if a is None:
            r.gap(tag, f"a line starting '{first}'", f"not in {name}")
            return False
        b = a if last is None else next(i for i, l in enumerate(lines) if i > a and l.strip() == last) - 1
        ed.click_at(900, 400)
        ed.settle(5)
        ed.key("Home", "ctrl")
        for _ in range(a):
            ed.key("Down")
        ed.key("End")
        ed.key("Home")
        ed.key("Home")
        for _ in range(b - a + 1):
            ed.key("Down", "shift")
        ed.key("Delete")
        ed.key("Up")
        ed.key("End")
        for line in block.split("\n"):
            ed.key("Return")
            ed.type(line)
        ed.settle(20)
        r.shot(tag)
        ed.key("s", "ctrl")
        ed.settle(90)
        want = [l.strip() for l in block.split("\n") if l.strip()]
        have = [l.strip() for l in script(name).read_text().split("\n") if l.strip()]
        ok = any(have[i:i + len(want)] == want for i in range(len(have)))
        lab.say(f"{tag}: the new lines in {name}: {ok}; the old first line gone: {first not in script(name).read_text() or first in block}")
        if not ok:
            (r.out / f"{tag}-{name}").write_text(script(name).read_text())
        return ok

    if not env.get("ball") or not lab.row(text=env["ball"]):   # a click on Scene while its list is up would hide the list
        r.click("Scene", step="0f step 1: Scene")
        ed.settle(30)
    before = files()
    if env.get("ball"):   # the ball from the part without code: it has its Rigid body and Collider already
        if not pick_row(lab, env["ball"], "0f step 1: click the red ball"):
            return
        ed.settle(20)
        position("-4", "0", "2", "0f step 1: Position")
        r.shot("0f-step2-body")
        for f in sorted(lab.project_file("prefabs").glob("sphere*.json")):
            lab.say(f"0f step 2: {f.name}: {' '.join(f.read_text().split())[:600]}")
    else:
        if not lab.add("Sphere", "0f step 1: + Sphere"):
            return
        position("-4", "0", "2", "0f step 1: Position")
        position("0.8", "0.8", "0.8", "0f step 1: Scale", row="Scale")
        lab.tint(("0.85", "0.15", "0.15"), "0f step 1: Tint")
        r.shot("0f-step1-enemy")
        lab.rigid_body("0f step 2: Rigid body")
        r.shot("0f-step2-body")
    add_component("Script", "0f step 3: Script")
    ed.settle(30)
    new = sorted(files() - before)
    lab.say(f"0f step 3: the enemy's script: {new}")
    if len(new) != 1:
        r.gap("0f step 3", "one new script file", str(new))
        return
    enemy = new[0]
    coin = env["name"]
    open_file("cube.lua", "0f step 4")
    insert("cube.lua", cube_says, "local here = physics.position(body)", "0f-step4-cube")
    insert("cube.lua", cube_top, 'input.define("go.near"', "0f-step5-cube")
    open_file(enemy, "0f step 6")
    insert(enemy, enemy_top, "-- copy is", "0f-step6-enemy")
    insert(enemy, enemy_update, "update = function(copy, dt)", "0f-step7-enemy")
    open_file(coin, "0f step 8")
    insert(coin, coin_player, "end)", "0f-step8-coin")
    replace(coin, "if taken[copy] then return end", "end,", coin_new, "0f-step9-coin")
    open_file("cylinder.lua", "0f step 10")
    insert("cylinder.lua", goal_player, "-- copy is", "0f-step10-goal")
    replace("cylinder.lua", "if #prefab.inside(copy) > 0 then", None, goal_new, "0f-step11-goal")
    open_file("main.lua", "0f step 12")
    insert("main.lua", main_new, None, "0f-step12-main")
    problems("0f step 12")
    r.click("Scene", step="0f step 13: Scene")
    ed.settle(30)

    def watch(tag):
        for n in range(6):
            ed.settle(30)
            r.shot(f"{tag}-{n}")

    if play("0f-play", []):
        watch("0f-play-still")
        ed.input([{"keydown": "Right"}, {"wait": 60}, {"keyup": "Right"}, {"wait": 10}], timeout=120.0)
        r.shot("0f-play-coin")
        watch("0f-play-after-coin")
        problems("0f play")
        ed.key("F2")
        ed.settle(40)
        r.shot("0f-play-back")
    open_file(enemy, "0f mistake")
    replace(enemy, "physics.setVelocity(body, Vec(roll.x", None, mistake, "0f-mistake")
    r.click("Scene", step="0f mistake: Scene")
    ed.settle(30)
    if play("0f-mistake", []):
        for n in range(8):
            ed.input([{"keydown": "Space"}, {"wait": 4}, {"keyup": "Space"}, {"wait": 22}], timeout=60.0)
            r.shot(f"0f-mistake-jump-{n}")
        ed.key("F2")
        ed.settle(40)
    open_file(enemy, "0f fix")
    replace(enemy, "physics.setVelocity(body, (target - here)", None, "        physics.setVelocity(body, Vec(roll.x, physics.velocity(body).y, roll.z))", "0f-fixed")
    r.click("Scene", step="0f fixed: Scene")
    ed.settle(30)
    if play("0f-fixed", []):
        watch("0f-fixed-play")
        problems("0f fixed")
        ed.key("F2")
        ed.settle(40)


def steps_0f_nocode(r, env):
    """Lesson 0f without code, on lesson 0e's scene: a new cube with Player control and Follow camera, Only the player on the coins and the goal,
    a red ball with Chase; Play standing still and walking onto coins; then the page's mistake (the tick off the coin)."""
    lab, ed, add_component, position, problems = (env[k] for k in ("lab", "ed", "add_component", "position", "problems"))

    def inspector_item(find, step, what):
        lab.to_top()
        got = []
        for _ in range(16):
            got = find()
            if got:
                break
            insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
            ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 400, -2)
            ed.settle(8)
        return lab.press(got, step, what)

    def only_player(row, step):
        if not pick_row(lab, row, step):
            return False
        ed.settle(20)
        ok = inspector_item(lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Only the player"], step, "the Only the player box")
        ed.settle(20)
        r.shot(step.replace(" ", "-").replace(":", ""))
        return ok

    def save():
        ed.key("s", "ctrl")
        ed.settle(40)

    def play(tag, route):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, tag, "the green Play button"):
            return
        ed.settle(4)
        r.shot(f"{tag}-start")
        for n, (key, frames) in enumerate(route):
            if key:
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 2}], timeout=120.0)
            else:
                ed.settle(frames)
            r.shot(f"{tag}-{n + 1}-{key or 'still'}")
        problems(tag)
        ed.key("F2")
        ed.settle(40)
        r.shot(f"{tag}-back")

    r.click("Scene", step="0f step 1: Scene")
    ed.settle(30)
    if not pick_row(lab, "Cube", "0f step 1: click Cube"):
        return
    ed.settle(20)
    remove_part(r, lab, "Script", "0f step 1: take Script off")
    r.shot("0fn-step1-no-script")
    add_component("Player control", "0f step 2: Player control")
    ed.settle(20)
    t_ = ed.ask("ping").get("status") or {}
    lab.say(f"0f step 2: the line at the bottom: {t_.get('text') if isinstance(t_, dict) else t_}")
    lab.to_top()
    parts = sorted({i.tip.split(" off ")[0] for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith("Take the")})
    lab.say(f"0f step 2: parts with a bin on screen: {parts}")
    r.shot("0fn-step2-player")
    cam = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith("Take the Follow camera off")], "0f step 2: Follow camera listed")
    lab.say(f"0f step 2: Follow camera on the cube without adding it: {bool(cam)}")
    # build 62 needed Reload all (the Scripts (Lua) tab) here: the camera lesson 0d's script held stayed (G102). Build 63 lets go by itself, so
    # the step is off the page; env reload_all=True runs it for an older build
    if env.get("reload_all"):
        tab = [i for i in lab.vis() if (i.text or "") == "Scripts (Lua)" and i.kind == "tab"]
        lab.press(tab, "0f step 2b: the Scripts (Lua) tab", "the Scripts (Lua) tab")
        ed.settle(20)
        r.shot("0fn-step2b-tab")
        lab.press([i for i in lab.vis() if (i.text or "").strip() == "Reload all"], "0f step 2b: Reload all", "Reload all")
        ed.settle(60)
        r.shot("0fn-step2b-reloaded")
        problems("0f step 2b")
    only_player("Sphere", "0f step 3: coin")
    only_player("Cylinder", "0f step 4: goal")
    if not lab.add("Sphere", "0f step 5: + Sphere"):
        return
    position("4.8", "0", "0", "0f step 5: Position")
    position("0.8", "0.8", "0.8", "0f step 5: Scale", row="Scale")
    lab.tint(("0.85", "0.15", "0.15"), "0f step 5: Tint")
    add_component("Chase", "0f step 6: Chase")
    ed.settle(20)
    r.shot("0fn-step6-chase")
    shown = lambda name: [i.shown or i.text for i in lab.scroll_field(name)][:2]
    lab.say(f"0f step 6: Target {shown('Target')} Speed {shown('Speed')} Stop distance {shown('Stop distance')}")
    for name, value in (("Speed", "1.6"), ("Stop distance", "0")):
        got = lab.scroll_field(name)
        lab.number(got[0] if got else None, value, f"0f step 6: {name}")
    r.shot("0fn-step6-numbers")
    lab.say(f"0f step 6: after typing: Speed {shown('Speed')} Stop distance {shown('Stop distance')}")
    save()
    problems("0f step 7")
    # frames at 60 a second (KHY_FIXED_DT=60): the ball needs about 195 to cross the 5.2 m; the cube walks 2 m in 30
    play("0fn-play", [("R", 3)] + [(None, 40)] * 6 + [("Left", 30), (None, 60)])
    play("0fn-coins", [("Right", 30), ("Right", 30), ("Up", 30), (None, 60)])
    if only_player("Sphere", "0f mistake 1: untick"):
        save()
        play("0fn-mistake", [("R", 3)] + [(None, 40)] * 7)   # R: a new round, so the coins are back for the ball to cross
        only_player("Sphere", "0f mistake 2: tick again")
        save()
        play("0fn-fixed", [("R", 3)] + [(None, 40)] * 7)   # R: a new round, so the coins are back for the ball to cross
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def delete_file_check(r, lab):
    """Gap G100: a new script, Delete... from its right-click menu (it goes to .khy/trash), Ctrl+Z brings it back."""
    ed = r.ed
    r.click("Code", step="G100: the Code view")
    ed.settle(20)
    def made_buttons():
        return [i for i in lab.vis() if ("New script" in (i.text or "") or "New script" in (i.label or "")) and not i.popup]
    new = made_buttons()
    if not new:
        r.click("Code", step="G100: the Files list")
        ed.settle(20)
        new = made_buttons()
    if not lab.press(new, "G100: New script", "New script"):
        return
    ed.settle(15)
    ed.type("throwaway")
    ed.key("Return")
    ed.settle(40)
    r.shot("g100-made")
    file = lab.project_file("scripts", "throwaway.lua")
    rows = [i for i in lab.vis() if i.text.strip() == "throwaway.lua" and "SideBar" in i.window]
    lab.say(f"G98/G100: the new file in the list at once: {bool(rows)}; on disk: {file.exists()}")
    if not rows:
        return
    x, y = rows[0].centre
    ed.input([{"move": [x, y]}, {"wait": 6}, {"down": 3}, {"wait": 2}, {"up": 3}, {"wait": 6}])
    ed.settle(15)
    r.shot("g100-menu")
    lab.press([i for i in lab.vis() if i.popup and i.text.strip().startswith("Delete")], "G100: Delete...", "Delete... in the menu")
    ed.settle(15)
    r.shot("g100-ask")
    lab.press([i for i in lab.vis() if i.popup and i.text.strip() == "Delete"], "G100: confirm", "the Delete button")
    ed.settle(30)
    r.shot("g100-deleted")
    trash = list(lab.project_file(".khy", "trash").rglob("throwaway.lua"))
    lab.say(f"G100: file gone: {not file.exists()}; in .khy/trash: {bool(trash)}; row gone: {not [i for i in lab.vis() if i.text.strip() == 'throwaway.lua' and 'SideBar' in i.window]}")
    r.click("Scene", step="G100: Scene")
    ed.settle(20)
    ed.key("z", "ctrl")
    ed.settle(40)
    r.shot("g100-undone")
    lab.say(f"G100: after Ctrl+Z the file is back: {file.exists()}")


def lesson0g(r):
    """Lesson 0g from the page: a Blank project, floor, cube with Player control, a Kinematic lift with the page's script, the download's
    meadow_day.flac dropped on the window and a Sound part on the player, Play with a ride up, the page's mistake (Dynamic)."""
    import re
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    top, update = re.findall(r"```lua\n(.*?)\n```", (root / "docs" / "manual" / "lesson-0g-moving-platform-and-sound.md").read_text(), re.S)[:2]
    if not new_blank(r, "lesson_0g_lift"):
        return
    ed = r.ed

    def save_facts():
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))

    def problems(tag):
        e, w, rows = ed.problems()
        lab.say(f"{tag}: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:5]))

    def add_component(word, step):
        lab.to_top()
        lab.scroll_to("Add component", step)
        if not lab.press(lab.named("Add component", popup=False), step, "'Add component' in the Inspector"):
            return False
        ed.settle(12)
        if not lab.press(lab.named(word, popup=True), step, f"'{word}' in the Add component menu"):
            return False
        ed.settle(50)
        r.shot(f"component-{step.split(':')[0].replace(' ', '-')}-{word.split()[0].lower()}")
        return True

    def position(x, y, z, step, row="Position"):
        n_row = 1 if row == "Scale" else 0
        lab.to_top()
        for n, v in enumerate((x, y, z)):
            rows = lab.triples()
            if len(rows) <= n_row:
                r.gap(step, f"the three {row} boxes", f"{len(rows)} rows of three boxes on screen")
                return False
            lab.number(rows[n_row][n], v, step)
        r.shot(f"typed-{row}-{x}-{z}".replace(".", "_"))
        return True

    def body_type(word, step):
        if not lab.type_box(step):
            return False
        ed.settle(15)
        r.shot(f"type-list-{word.lower()}")
        ok = lab.press(lab.named(word, popup=True), step, f"'{word}' in the Type list")
        ed.settle(30)
        return ok

    def kind(name):
        f = lab.project_file("prefabs", name + ".prefab.json")
        return (json.loads(f.read_text()).get("body") or {}).get("motion") if f.exists() else None

    if not lab.add("Plane", "0g step 2: + Plane"):
        return
    me = lab.add("Cube", "0g step 3: + Cube")
    if not me:
        return
    position("0", "0", "3", "0g step 3: Position")
    lab.rigid_body("0g step 4: Rigid body")
    add_component("Player control", "0g step 5: Player control")
    status = ed.ask("ping").get("status") or {}
    lab.say(f"0g step 5: the bottom line: {status.get('text') if isinstance(status, dict) else status}")
    r.shot("0g-step5-player")
    lift = lab.add("Cube", "0g step 6: + Cube (lift)")
    if not lift:
        return
    position("0", "1.5", "-1", "0g step 6: Position")
    position("3", "0.3", "3", "0g step 6: Scale", row="Scale")
    lab.rigid_body("0g step 7: Rigid body")
    body_type("Kinematic", "0g step 7: Type Kinematic")
    r.shot("0g-step7-kinematic")
    before = {f.name for f in lab.project_file("scripts").glob("*.lua")}
    add_component("Script", "0g step 8: Script")
    ed.settle(30)
    made = sorted({f.name for f in lab.project_file("scripts").glob("*.lua")} - before)
    lab.say(f"0g step 8: the new script: {made}; saved lift type: {kind('cube2')}")
    if made != ["cube2.lua"]:
        r.gap("0g step 8", "scripts/cube2.lua", str(made))
        save_facts()
        return
    type_after(r, lab, "cube2.lua", top, "-- copy is", "0g-step9")
    type_after(r, lab, "cube2.lua", update, "update = function(copy, dt)", "0g-step10")
    problems("0g step 10")
    sound = pathlib.Path(r.bin) / "runtime" / "assets" / "ambience" / "meadow_day.flac"
    r.click("Scene", step="0g: the Scene view") if not lab.row(text="Cube") else None
    ed.settle(30)
    ed.input([{"drop": str(sound)}, {"wait": 6}], timeout=60.0)
    ed.settle(40)
    r.shot("0g-step11-dropped")
    status = ed.ask("ping").get("status") or {}
    have = sorted(str(f.relative_to(lab.project_file("assets"))) for f in lab.project_file("assets").rglob("*.flac"))
    lab.say(f"0g step 11: the bottom line: {status.get('text') if isinstance(status, dict) else status}; .flac files in assets/: {have}")
    if pick_row(lab, "Cube", "0g step 12: click Cube"):
        ed.settle(20)
        add_component("Sound", "0g step 12: Sound")
        got = inspector_find(r, lab, lambda: lab.field("Volume"), "0g step 12: Volume")
        if got:
            lab.number(got[0], "0.5", "0g step 12: Volume")
        ed.settle(20)
        r.shot("0g-step12-sound")
        f = lab.project_file("prefabs", "cube.prefab.json")
        lab.say(f"0g step 12: cube.prefab.json parts: {json.loads(f.read_text()).get('parts') if f.exists() else None}")
    ed.key("s", "ctrl")
    ed.settle(40)

    def height(inst):
        p = lab.where(inst[0])
        return None if p is None else round(p[2], 2)

    def ride(tag):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, tag, "the green Play button"):
            return
        ed.settle(20)
        r.shot(f"{tag}-start")
        for n in range(60):   # wait for the lift to come down
            y = height(lift)
            if y is not None and y < 0.35:
                break
            ed.settle(8)
        lab.say(f"{tag}: lift low at y={height(lift)}, me y={height(me)}, me z={lab.where(me[0])}")
        ed.input([{"keydown": "Up"}, {"wait": 10}, {"keydown": "Space"}, {"wait": 4}, {"keyup": "Space"}, {"wait": 40}, {"keyup": "Up"}, {"wait": 4}], timeout=120.0)
        r.shot(f"{tag}-on")
        lab.say(f"{tag}: after walking: me {lab.where(me[0])}, lift {lab.where(lift[0])}")
        for n in range(8):
            ed.settle(25)
            r.shot(f"{tag}-ride-{n}")
            lab.say(f"{tag}: ride {n}: me y={height(me)} lift y={height(lift)}")
        problems(tag)
        sounds = ed.problems()
        ed.key("F2")
        ed.settle(40)
        r.shot(f"{tag}-back")

    ride("0g-play")
    # the page's mistake: the Scale left out of the last line, then put back
    good = 'models.move(copy, Vec(0, height, -1), 0, Vec(3, 0.3, 3))'
    bad = 'models.move(copy, Vec(0, height, -1))'

    def last_line(old, new, tag):
        file = lab.project_file("scripts", "cube2.lua")
        open_code(r, lab, "cube2.lua", tag)
        ed.settle(20)
        lines = file.read_text().split("\n")
        at = next((i for i, l in enumerate(lines) if old in l), None)
        if at is None:
            r.gap(tag, old, "not in cube2.lua")
            return False
        indent = lines[at][:len(lines[at]) - len(lines[at].lstrip())]
        ed.click_at(900, 600)
        ed.settle(8)
        ed.key("Home", "ctrl")
        for _ in range(at):
            ed.key("Down")
        ed.key("End")
        ed.key("Home")
        ed.key("Home")
        ed.key("End", "shift")
        ed.type(new)
        ed.settle(10)
        ed.key("s", "ctrl")
        ed.settle(80)
        r.shot(tag)
        now = file.read_text()
        lab.say(f"{tag}: the line now reads right: {new in now}; script: {[l.strip() for l in now.split(chr(10)) if 'models.move' in l]}")
        return new in now

    def watch(tag, n=4):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if lab.press(got, tag, "the green Play button"):
            for k in range(n):
                ed.settle(40)
                r.shot(f"{tag}-{k}")
                lab.say(f"{tag}: {k}: lift y={height(lift)}")
            ed.key("F2")
            ed.settle(40)

    if last_line(good, bad, "0g mistake: no Scale"):
        r.click("Scene", step="0g mistake: Scene") if not lab.row(text="Cube") else None
        ed.settle(20)
        watch("0g-mistake-play")
        if last_line(bad, good, "0g fix: Scale back"):
            r.click("Scene", step="0g fix: Scene") if not lab.row(text="Cube") else None
            ed.settle(20)
            watch("0g-fixed-play")
    # the character instead of the cube: the download's free Quaternius character dropped on the window, dragged into the scene
    fbx = pathlib.Path(r.bin) / "runtime" / "assets" / "animations" / "UAL1_Standard.fbx"
    r.click("Scene", step="0g character: Scene") if not lab.row(text="Cube") else None
    ed.settle(20)
    ed.input([{"drop": str(fbx)}, {"wait": 6}], timeout=120.0)
    ed.settle(80)
    r.shot("0g-char-dropped")
    status = ed.ask("ping").get("status") or {}
    lab.say(f"0g character: the bottom line: {status.get('text') if isinstance(status, dict) else status}; assets: "
            f"{sorted(str(f.relative_to(lab.project_file('assets'))) for f in lab.project_file('assets').rglob('*') if f.suffix.lower() in ('.fbx', '.glb'))}")
    r.click("Assets", step="0g character: the Assets view")
    ed.settle(60)
    r.shot("0g-char-assets")
    lab.dump("0g-char-assets")
    save_facts()


def lesson0g_char(r):
    """Lesson 0g's character section: the download's UAL1_Standard.fbx dropped on the window, made a prefab, Player control, Play with held
    arrows: can it be the player through the editor alone, and does it animate?"""
    lab = Lab(r)
    if not new_blank(r, "lesson_0g_char"):
        return
    ed = r.ed

    def save():
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))

    if not lab.add("Plane", "0gc: + Plane"):
        return
    ed.input([{"drop": str(pathlib.Path(r.bin) / "runtime" / "assets" / "animations" / "UAL1_Standard.fbx")}, {"wait": 6}], timeout=120.0)
    ed.settle(120)
    r.shot("char-1-dropped")
    got = lab.where()
    lab.say(f"0gc: dropped: selected {got}; bottom line: {(ed.ask('ping').get('status') or {}).get('text')}")
    lab.to_top()
    button = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and "Make prefab" in (i.text or "")], "0gc: Make prefab")
    insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
    ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 300, -3)   # the button clear of the panel under the Inspector
    ed.settle(20)
    button = [i for i in lab.vis() if "inspector" in i.window.lower() and "Make prefab" in (i.text or "")]
    r.shot("char-1b-button")
    if not button or not lab.press(button, "0gc: Make prefab", "Make prefab in the Inspector"):
        save()
        return
    ed.settle(8)
    lab.say(f"0gc: after Make prefab, the bottom line: {(ed.ask('ping').get('status') or {}).get('text')}")
    ed.settle(60)
    r.shot("char-2-prefab")
    files = sorted(f.name for f in lab.project_file("prefabs").glob("*.json"))
    lab.say(f"0gc: prefabs: {files}")
    # the dropped model itself stays "not a prefab" (b63): place a copy of the new prefab from Assets and delete the dropped one
    r.click("Assets", step="0gc: the Assets view")
    ed.input([{"move": [900, 400]}, {"wait": 4}])
    ed.settle(60)
    r.shot("char-2b-assets")
    rows = [i for i in lab.vis() if (i.text or "").strip().startswith("ual1_standard")]
    lab.say(f"0gc: prefab rows: {[(i.window[-12:], i.text) for i in rows]}")
    if not lab.press(rows, "0gc: click the prefab", "ual1_standard under Prefabs"):
        save()
        return
    ed.settle(20)
    r.shot("char-2c-picked")
    place = [i for i in lab.vis() if (i.text or "").strip() == "Place" and not i.popup]
    if not lab.press(place, "0gc: Place", "the Place button"):
        save()
        return
    ed.settle(40)
    r.shot("char-2d-placed")
    lab.say(f"0gc: after Place: selected {lab.where()}; bottom line: {(ed.ask('ping').get('status') or {}).get('text')}")
    r.click("Scene", step="0gc: the Scene view")
    ed.input([{"move": [900, 400]}, {"wait": 4}])
    ed.settle(30)
    lab.say(f"0gc: scene rows: {[i.text for i in lab.row()]}")
    r.shot("char-2d2-scene")
    if pick_row(lab, "UAL1_Standard.fbx #2", "0gc: the dropped one"):
        ed.settle(10)
        ed.key("Delete")
        ed.settle(30)
    lab.say(f"0gc: rows after deleting the dropped one: {[i.text for i in lab.row()]}")
    if not pick_row(lab, "UAL1_Standard.fbx #3", "0gc: the placed copy"):
        save()
        return
    ed.settle(20)
    r.shot("char-2e-copy")
    for word in ("Rigid body", "Player control"):
        lab.to_top()
        lab.scroll_to("Add component", f"0gc: {word}")
        if lab.press(lab.named("Add component", popup=False), f"0gc: {word}", "'Add component'"):
            ed.settle(15)
            r.shot(f"char-menu-{word.split()[0].lower()}")
            lab.press(lab.named(word, popup=True), f"0gc: {word}", f"'{word}' in the menu")
            ed.settle(6)
            lab.say(f"0gc: after {word}, the bottom line: {(ed.ask('ping').get('status') or {}).get('text')}; prefabs: {sorted(f.name for f in lab.project_file('prefabs').glob('*.json'))}")
            ed.settle(60)
            r.shot(f"char-3-{word.split()[0].lower()}")
    f = next(iter(sorted(lab.project_file("prefabs").glob("*UAL*.json"))), None)
    lab.say(f"0gc: character prefab: {' '.join(f.read_text().split())[:700] if f else None}")
    ed.key("s", "ctrl")
    ed.settle(40)
    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    if lab.press(got, "0gc: Play", "the green Play button"):
        ed.settle(60)
        r.shot("char-play-0-still")
        for n, (key, frames) in enumerate((("Up", 20), ("Up", 20), ("Left", 30), (None, 40), ("Space", 4), (None, 20))):
            if key:
                ed.input([{"keydown": key}, {"wait": frames}], timeout=120.0)
                r.shot(f"char-play-{n + 1}-{key}-held")
                ed.input([{"keyup": key}, {"wait": 4}])
            else:
                ed.settle(frames)
                r.shot(f"char-play-{n + 1}-still")
            lab.say(f"0gc: {n + 1} {key or 'still'}: selected thing {lab.where()}")
        e, w, rows = ed.problems()
        lab.say(f"0gc play: problems {e} errors, {w} warnings: " + " | ".join(str(q.get("text"))[:220] for q in rows[:5]))
        ed.key("F2")
        ed.settle(40)
        r.shot("char-back")
    save()


def lesson0f_delete_cube(r):
    """G102 the other way (coordinator, 2026-11-26): the scripted cube of 0d DELETED from the scene, a new cube with Player control, Play with
    held arrows: does the camera follow the new cube, with no Reload all? Setup: 0b's floor and cube with 0d's script, played once."""
    import re
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    keys, update = re.findall(r"```lua\n(.*?)\n```", (root / "docs" / "manual" / "lesson-0d-make-the-cube-a-player.md").read_text(), re.S)[:2]
    if not new_blank(r, "lesson_0f_delete"):
        return
    ed = r.ed

    def add_component(word, step):
        lab.to_top()
        lab.scroll_to("Add component", step)
        if not lab.press(lab.named("Add component", popup=False), step, "'Add component' in the Inspector"):
            return False
        ed.settle(12)
        ok = lab.press(lab.named(word, popup=True), step, f"'{word}' in the Add component menu")
        ed.settle(50)
        r.shot(f"component-{step.split(':')[0].replace(' ', '-')}-{word.split()[0].lower()}")
        return ok

    def play(tag, route):
        got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
        if not lab.press(got, tag, "the green Play button"):
            return
        ed.settle(20)
        r.shot(f"{tag}-start")
        for n, (key, frames) in enumerate(route):
            if key:
                ed.input([{"keydown": key}, {"wait": frames}, {"keyup": key}, {"wait": 4}], timeout=120.0)
            else:
                ed.settle(frames)
            r.shot(f"{tag}-{n + 1}-{key or 'still'}")
            lab.say(f"{tag}: {n + 1} {key or 'still'}: camera {lab.lua('local p = camera.position(); print(p.x, p.y, p.z)')}")
        ed.key("F2")
        ed.settle(40)
        r.shot(f"{tag}-back")

    if not lab.add("Plane", "setup: floor") or not lab.add("Cube", "setup: cube"):
        return
    lab.rigid_body("setup: Rigid body")
    add_component("Script", "setup: Script")
    ed.settle(30)
    type_after(r, lab, "cube.lua", keys, "-- copy is", "setup-keys")
    type_after(r, lab, "cube.lua", update, "update = function(copy, dt)", "setup-update")
    r.click("Scene", step="setup: Scene") if not lab.row(text="Cube") else None
    ed.settle(30)
    ed.key("s", "ctrl")
    ed.settle(40)
    route = [("Left", 40), (None, 40), ("Down", 40), (None, 40)]
    play("scripted", route)
    if not pick_row(lab, "Cube", "0f delete: click Cube"):
        return
    ed.settle(20)
    ed.key("Delete")
    ed.settle(40)
    r.shot("deleted-cube")
    lab.say(f"0f delete: Cube row gone: {not lab.row(text='Cube')}; prefabs: {sorted(f.name for f in lab.project_file('prefabs').glob('*'))}")
    new = lab.add("Cube", "0f delete: + Cube")
    if not new:
        return
    add_component("Player control", "0f delete: Player control")
    lab.say(f"0f delete: the bottom line: {(ed.ask('ping').get('status') or {}).get('text')}; cube2: "
            f"{' '.join(lab.project_file('prefabs', 'cube2.prefab.json').read_text().split())[:500] if lab.project_file('prefabs', 'cube2.prefab.json').exists() else None}")
    ed.key("s", "ctrl")
    ed.settle(40)
    r.shot("new-cube")
    play("new-cube", route)
    # the workaround: Scripts (Lua) > Reload all unloads cube.lua, which lets its held camera go
    tab = [i for i in lab.vis() if (i.text or "") == "Scripts (Lua)" and i.kind == "tab"]
    lab.press(tab, "0f delete: the Scripts (Lua) tab", "the Scripts (Lua) tab")
    ed.settle(20)
    lab.press([i for i in lab.vis() if (i.text or "").strip() == "Reload all"], "0f delete: Reload all", "Reload all")
    ed.settle(60)
    r.shot("reloaded")
    play("new-cube-reloaded", route)
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson0f_camera(r):
    """Lessons 0e and 0f without code, no Reload all: does the Follow camera follow once the Script part is off (build 63, G102)?"""
    lesson0e(r, then=lambda env: steps_0f_nocode(r, env))


def lesson0f_both(r):
    """Lessons 0e and 0f, both routes, on one project: 0e, 0f without code (build 62 steps), a G100 check, then 0f's "take the clicks back" and its
    script part."""
    def then(env):
        steps_0f_nocode(r, env)
        lab, ed, add_component = env["lab"], r.ed, env["add_component"]
        delete_file_check(r, lab)

        def scene_list():
            # clicking the Scene icon while the Scene view is up hides the list, so click only while no row is on screen
            ed.input([{"move": [900, 400]}, {"wait": 4}])
            ed.settle(20)
            for _ in range(2):
                if lab.row(text="Cube"):
                    return
                r.click("Scene", step="take back: Scene")
                ed.input([{"move": [900, 400]}, {"wait": 4}])
                ed.settle(30)
        scene_list()
        if pick_row(lab, "Sphere 2", "take back: click the red ball"):
            ed.settle(20)
            remove_part(r, lab, "Chase", "take back: Chase off")
        for row, step in (("Sphere", "take back: untick the coin"), ("Cylinder", "take back: untick the goal")):
            if pick_row(lab, row, step):
                ed.settle(20)
                box = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Only the player"], step)
                if box:
                    lab.press(box, step, "the Only the player box")
                    ed.settle(20)
        if pick_row(lab, "Cube", "take back: click Cube"):
            ed.settle(20)
            remove_part(r, lab, "Player control", "take back: Player control off")
            remove_part(r, lab, "Follow camera", "take back: Follow camera off")
            add_component("Script", "take back: Script again")
            ed.settle(30)
            r.shot("take-back-cube-script")
            lab.say("take back: cube.lua holds lesson 0d's keys: " + str('input.define("go.left"' in lab.project_file("scripts", "cube.lua").read_text()))
        ed.key("s", "ctrl")
        ed.settle(30)
        steps_0f(r, dict(env, ball="Sphere 2"))
    lesson0e(r, then=then)


def lesson0f_nocode(r):
    lesson0e(r, then=lambda env: steps_0f_nocode(r, env))


def lessonG97(r):
    """Gap G97: a graph with Show text on screen, saved again twice while the game runs behind the editor. After each save Play must show
    the new words and Problems must stay at 0. The graph is made by mouse from a two-node page written for this run."""
    page = r.out / "g97-page.md"
    page.write_text("**Name the graph.** In the Name box type `hello`.\n\n"
                    "1. **Add When the game starts** (section **x**).\n"
                    "2. **Add Show text on screen** (section **x**). Type: **Name** `credit` **Text** `Hello one`\n"
                    "3. Drag from the white pin of **When the game starts** to the white pin of **Show text on screen**.\n")
    root = pathlib.Path(__file__).resolve().parents[2]
    snap = root / "tools" / "lessons" / "node_lesson"
    side = {n["title"]: n for n in reversed(json.loads((snap / "side.nodes.json").read_text()))}
    defs = [dict(side[t], group="x", role="") for t in ("When the game starts", "Show text on screen")]
    (r.out / "g97.nodes.json").write_text(json.dumps(defs))
    whole = json.loads((snap / "side.graph.json").read_text())
    ids = [d["id"] for d in defs]
    (r.out / "g97.graph.json").write_text(json.dumps({"name": "hello", "nodes": [n for n in whole["nodes"] if n["id"] in ids],
                                                    "links": [{"from": [ids[0], ">"], "to": [ids[1], ">"]}]}))

    def again(env):
        lab, ed, spot, font, geom, row_y, fs = (env[k] for k in ("lab", "ed", "spot", "font", "geom", "row_y", "fs"))
        zoom = env["z"]
        node = "Show text on screen"
        i = next(k for k, q in enumerate(env["by_name"][node]["inputs"]) if (q["label"] or q["name"]) == "Text")
        for n, words in enumerate(("Hello two", "Hello three"), 2):
            bx = int(spot[node][0] + (fs * 0.75 + font.getlength("Text") + geom()[0] * 0.6) * zoom + 9)
            by = int(row_y(node, i))
            ed.move(bx, by)
            ed.settle(15)
            ed.click_at(bx, by)
            ed.settle(8)
            ed.key("a", "ctrl")
            ed.type(words)
            ed.input([{"keydown": "Return"}, {"wait": 2}, {"keyup": "Return"}, {"wait": 6}])
            ed.settle(10)
            r.shot(f"save{n}-typed")
            ed.key("s", "ctrl")
            ed.settle(90)
            r.shot(f"save{n}-saved")
            saved = sorted(env["project"].glob("graphs/*.graph.json"))
            lab.say(f"save {n}: the file holds the new words: {bool(saved) and words in saved[-1].read_text()}")
            e, w, probs = ed.problems()
            lab.say(f"save {n}: problems after the save {e} errors, {w} warnings: " + " | ".join(str(q.get('text'))[:200] for q in probs[:4]))
            play = [i_ for i_ in lab.vis() if i_.tip.startswith("Play the game on its own")]
            if lab.press(play, f"save {n}: Play", "the green Play button"):
                ed.settle(60)
                r.shot(f"save{n}-play")
                e, w, probs = ed.problems()
                lab.say(f"save {n}: problems in Play {e} errors, {w} warnings: " + " | ".join(str(q.get('text'))[:200] for q in probs[:4]))
                ed.key("F2")
                ed.settle(40)
    node_lesson(r, str(page), str(r.out / "g97.nodes.json"), str(r.out / "g97.graph.json"), "g97_check", [], after=again)


def lesson0c_file(r):
    """Lesson 0c section 6, the file route: + Add Plane and Cube, Open source, "cube" to "triangle" in the prefab file, Ctrl+S; the Code view
    reads the file again by itself and the Scene view shows the triangle."""
    lab = Lab(r)
    if not new_blank(r, "lesson_0c_file"):
        return
    ed = r.ed
    if not lab.add("Plane", "0c file: floor") or not lab.add("Cube", "0c file: cube"):
        return
    ed.settle(20)
    r.shot("0cf-1-cube")
    got = []
    for _ in range(14):
        got = [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Open source"]
        if got:
            break
        insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
        ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 400, -2)
        ed.settle(8)
    if not lab.press(got, "0c file: Open source", "Open source in the Inspector"):
        return
    ed.settle(40)
    r.shot("0cf-2-source")
    file = lab.project_file("prefabs", "cube.prefab.json")
    lines = file.read_text().split("\n")
    lab.say("0c file: the prefab file before: " + file.read_text()[:900].replace("\n", " / "))
    at = next((i for i, l in enumerate(lines) if '"kind": "cube"' in l), None)
    if at is None:
        r.gap("0c file", 'the text "kind": "cube" in the prefab file', "not there")
        return
    col = lines[at].index('"kind": "cube"') + len('"kind": "')
    indent = len(lines[at]) - len(lines[at].lstrip())
    ed.click_at(900, 300)
    ed.settle(8)
    ed.key("Home", "ctrl")
    for _ in range(at):
        ed.key("Down")
    ed.key("End")
    ed.key("Home")
    ed.key("Home")      # column 0 (the first Home stops at the text, the second goes to the margin)
    for _ in range(col):
        ed.key("Right")
    for _ in range(4):
        ed.key("Right", "shift")
    r.shot("0cf-3-selected")
    ed.type("triangle")
    ed.settle(10)
    r.shot("0cf-4-typed")
    ed.key("s", "ctrl")
    ed.settle(90)
    r.shot("0cf-5-saved")
    after = file.read_text()
    lab.say(f'0c file: indent {indent}, column {col}; the file says "kind": "triangle": {chr(34) + "kind" + chr(34) + ": " + chr(34) + "triangle" + chr(34) in after}')
    lab.say("0c file: the prefab file after: " + after[:900].replace("\n", " / "))
    e, w, probs = ed.problems()
    lab.say(f"0c file: problems {e} errors, {w} warnings: " + " | ".join(str(q.get('text'))[:200] for q in probs[:4]))
    r.click("Scene", step="0c file: back to the Scene view")
    ed.settle(40)
    r.shot("0cf-6-scene")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lessonPick(r):
    """Looks at the Inspector's colour picker (for lab.tint's mouse picking): + Sphere, click the Tint swatch, list what opens."""
    lab = Lab(r)
    if not new_blank(r, "pick_colour") or not lab.add("Sphere", "pick: + Sphere"):
        return
    r.ed.settle(20)
    marks = [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "0-1"]
    near = [(i.kind, i.text, i.label[-40:], [round(v) for v in i.rect]) for i in lab.vis() if marks and abs(i.centre[1] - marks[0].centre[1]) < 8]
    lab.say(f"pick: items on the Tint row: {near}")
    if not marks:
        return
    r.ed.click_at(int(marks[0].rect[0] - 16), int(marks[0].centre[1]))
    r.ed.settle(20)
    r.shot("pick-open")
    lab.dump("pick-open")
    lab.say(f"pick: popup items: {[(i.kind, i.text, i.label[-30:], [round(v) for v in i.rect]) for i in lab.vis() if i.popup][:40]}")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def inspector_find(r, lab, find, step, scroll=18):
    """What `find` returns once the Inspector is scrolled to it (from its top, a little at a time)."""
    lab.to_top()
    got = []
    for _ in range(scroll):
        got = find()
        if got:
            return got
        insp = [i for i in lab.vis() if "inspector" in i.window.lower()]
        if not insp:
            break
        r.ed.wheel(sum(i.centre[0] for i in insp) / len(insp), 400, -2)
        r.ed.settle(8)
    r.gap(step, "the control in the Inspector", "not found by scrolling")
    lab.dump("missing-" + "".join(c if c.isalnum() else "-" for c in step)[:40])
    return got


def type_under(r, lab, name, block, tag):
    """Types the lines under what is in scripts/`name` (the page: do not select all), saves, and says whether the file holds them."""
    ed = r.ed
    open_code(r, lab, name, tag)
    ed.settle(20)
    ed.click_at(900, 400)
    ed.settle(5)
    ed.key("End", "ctrl")
    ed.key("End")
    for line in block.split("\n"):
        ed.key("Return")
        ed.type(line)
    ed.settle(20)
    r.shot(tag)
    ed.key("s", "ctrl")
    ed.settle(60)
    file = lab.project_file("scripts", name)
    want = [l.strip() for l in block.split("\n") if l.strip()]
    have = [l.strip() for l in file.read_text().split("\n") if l.strip()]
    ok = any(have[i:i + len(want)] == want for i in range(len(have)))
    lab.say(f"{tag}: the lines in {name} as typed: {ok}")
    if not ok:
        (r.out / f"{tag}-{name}").write_text(file.read_text())
    return ok


def type_after(r, lab, name, block, after, tag):
    """The page's "click at the end of the line that starts ...": types the lines there, saves, and says whether the file holds them."""
    ed = r.ed
    file = lab.project_file("scripts", name)
    lines = file.read_text().split("\n")
    at = next((i for i, l in enumerate(lines) if l.strip().startswith(after)), None)
    if at is None:
        r.gap(tag, f"a line starting '{after}'", f"not in {name}")
        return False
    open_code(r, lab, name, tag)
    ed.settle(20)
    ed.click_at(900, 600)
    ed.settle(8)
    ed.key("Home", "ctrl")
    for _ in range(at):
        ed.key("Down")
    ed.key("End")
    ed.settle(5)
    for line in block.split("\n"):
        ed.key("Return")
        ed.type(line)
    ed.settle(20)
    r.shot(tag)
    ed.key("s", "ctrl")
    ed.settle(90)
    want = [l.strip() for l in block.split("\n") if l.strip()]
    have = [l.strip() for l in file.read_text().split("\n") if l.strip()]
    ok = any(have[i:i + len(want)] == want for i in range(len(have)))
    lab.say(f"{tag}: the lines in {name} as typed: {ok}")
    if not ok:
        (r.out / f"{tag}-{name}").write_text(file.read_text())
    return ok


def play_shots(r, lab, tag, waits):
    got = [i for i in lab.vis() if i.tip.startswith("Play the game on its own")]
    if not lab.press(got, tag, "the green Play button"):
        return
    for n, w in enumerate(waits):
        r.ed.settle(w)
        r.shot(f"{tag}-{n}")
    e, w_, probs = r.ed.problems()
    lab.say(f"{tag}: problems {e} errors, {w_} warnings: " + " | ".join(str(q.get("text"))[:200] for q in probs[:4] if "sound library" not in str(q.get("text"))))
    r.ed.key("F2")
    r.ed.settle(40)


def remove_part(r, lab, title, step):
    """The bin beside a part's heading in the Inspector."""
    got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith(f"Take the {title} off")], step)
    if got:
        lab.press(got, step, f"the bin beside {title}")
        r.ed.settle(30)
    return bool(got)


def lesson0b_rest(r):
    """Lesson 0b's [theory] cases: a floor with a Dynamic rigid body falls with everything on it; a floor without a collider lets the cube through."""
    lab = Lab(r)
    if not new_blank(r, "lesson_0b_rest"):
        return
    ed = r.ed
    if not lab.add("Plane", "0b: + Plane") or not lab.add("Cube", "0b: + Cube"):
        return
    three = inspector_find(r, lab, lambda: lab.triples(), "0b: Position")
    if three:
        lab.number(three[0][1], "3", "0b: cube at height 3")
    lab.rigid_body("0b: cube Rigid body")
    play_shots(r, lab, "0b-baseline", [6, 30, 90])
    if pick_row(lab, "Plane", "0b: click Plane"):
        ed.settle(20)
        lab.rigid_body("0b: Plane Rigid body (Dynamic)")
        r.shot("0b-plane-dynamic")
        ed.key("s", "ctrl")
        ed.settle(30)
        play_shots(r, lab, "0b-floor-falls", [10, 30, 60])
        pick_row(lab, "Plane", "0b: click Plane")
        ed.settle(20)
        remove_part(r, lab, "Rigid body", "0b: Plane without Rigid body")
        remove_part(r, lab, "Collider", "0b: Plane without Collider")
        r.shot("0b-plane-bare")
        ed.key("s", "ctrl")
        ed.settle(30)
        play_shots(r, lab, "0b-no-collider", [10, 30, 60])
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson0b_physics(r):
    """Lesson 0b's note: in a project without the RigidBodies module, Components shows Turn on physics."""
    import kkui
    lab = Lab(r)
    ed = r.ed
    first = ed.port
    if not r.click("New project", step="0b: New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type("no_physics")
    ed.settle(5)
    if not r.click("2D top-down dungeon", exact=False, step="0b: the 2D kit"):
        return
    ed.settle(10)
    try:
        r.click("Make and open", step="0b: Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, "no_physics")
    if child is None:
        r.gap("0b: Make and open", "the new project opens", "no editor came up")
        return
    r.ed = child
    child.settle(150)
    lab = Lab(r)
    if not lab.add("Cube", "0b physics: + Cube"):
        return
    child.settle(30)
    got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Turn on physics"], "0b: Turn on physics")
    r.shot("0b-turn-on")
    if got:
        modules = lambda: json.loads(lab.project_file("game.json").read_text()).get("modules")
        lab.say(f"0b physics: modules before {modules()}")
        lab.press(got, "0b: Turn on physics", "Turn on physics")
        child.settle(40)
        r.shot("0b-turned-on")
        lab.say(f"0b physics: modules after {modules()}")
        t = child.ask("ping").get("status") or {}
        lab.say(f"0b physics: the line at the bottom: {t.get('text') if isinstance(t, dict) else t}")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


def lesson0c_rest(r):
    """Lesson 0c's [theory] steps: typing the cube (and the hull ramp) into main.lua, a Bounce change read back in the prefab file, Shape code (C++)
    in the plain download, a script body's live Friction, Material and Layer, a copy through + > Model..., and the Ghost layer that falls through."""
    lab = Lab(r)
    root = pathlib.Path(__file__).resolve().parents[2]
    text = (root / "docs" / "manual" / "lesson-0c-what-is-a-cube-made-of.md").read_text()
    blocks = re.findall(r"```lua\n(.*?)\n```", text, re.S)
    floor = re.search(r"Add a floor line first: `(physics\.box \{.*?\})`", text)[1]
    if not new_blank(r, "lesson_0c_rest"):
        return
    ed = r.ed

    def save_facts():
        (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))

    # section 1: the lines typed under what is there
    type_under(r, lab, "main.lua", floor + "\n" + blocks[0], "c1-typed")
    r.click("Scene", step="0c: Scene")
    ed.settle(30)
    play_shots(r, lab, "c1-play", [6, 20, 90])
    save_facts()
    # section 2 end: a script's body: live Friction, Material, Layer
    rows = [i for i in lab.vis() if i.window.lower().find("scene") >= 0 and i.text.startswith("Body ") and "(dynamic)" in i.text]
    if lab.press(rows, "0c body: click the script's body", "a 'Body ... (dynamic)' row"):
        ed.settle(20)
        for name, value in (("Friction", "0.2"), ("Material", "2")):
            got = inspector_find(r, lab, lambda: lab.field(name), f"0c body: {name}")
            if got:
                lab.number(got[0], value, f"0c body: {name}")
                r.shot(f"c2-body-{name}")
                lab.say(f"0c body: {name} row tip: {got[0].tip[:200]}")
        got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith("Layer")], "0c body: Layer")
        if got:
            ed.click(got[0])
            ed.settle(15)
            r.shot("c2-body-layer-list")
            lab.say("0c body: the Layer list: " + str([i.text for i in lab.vis() if i.popup][:20]))
            ed.click_at(600, 1068)
            ed.settle(10)
    save_facts()
    # section 2: an added cube's Bounce, read back in its file; Shape code (C++)
    if lab.add("Cube", "0c: + Cube"):
        ed.settle(20)
        lab.rigid_body("0c: Rigid body")
        got = inspector_find(r, lab, lambda: lab.field("Bounce"), "0c: Bounce")
        if got:
            lab.number(got[0], "0.9", "0c: Bounce")
            ed.key("s", "ctrl")
            ed.settle(40)
            r.shot("c3-bounce")
            made = sorted(lab.project_file("prefabs").glob("cube*.prefab.json"), key=lambda f: f.stat().st_mtime)
            lab.say(f"0c: {made[-1].name} body after Bounce 0.9: {json.loads(made[-1].read_text()).get('body')}" if made else "0c: no cube prefab file")
        got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Open source"], "0c: Open source")
        if got:
            lab.press(got, "0c: Open source", "Open source")
            ed.settle(40)
            r.shot("c3-source")
        r.click("Scene", step="0c: Scene again")
        ed.settle(30)
        got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text.startswith("Shape code")], "0c: Shape code")
        if got:
            lab.press(got, "0c: Shape code (C++)", "Shape code (C++)")
            ed.settle(40)
            r.shot("c4-shape-code")
            t = ed.ask("ping").get("status") or ed.ask("ping").get("toast") or {}
            lab.say(f"0c: Shape code: the line at the bottom: {t.get('text') if isinstance(t, dict) else t}")
        r.click("Scene", step="0c: Scene")
        ed.settle(30)
        # section 2 step 6: a copy through + > Model...
        before = len([i for i in lab.vis() if i.window.lower().find("scene") >= 0 and i.text.startswith("Cube")])
        plus = [i for i in lab.vis() if not i.popup and i.tip.startswith("+ Add")]
        if lab.press(plus, "0c copy: +", "the + button"):
            ed.settle(10)
            r.shot("c5-add-menu")
            if lab.press([i for i in lab.vis() if i.popup and i.text.strip().startswith("Model")], "0c copy: Model...", "'Model...' in the menu"):
                ed.settle(40)
                r.shot("c5-model-view")
                lab.say("0c copy: after Model..., items naming cube: " + str([(i.window[-30:], i.text) for i in lab.vis() if "cube" in i.text.lower()][:12]))
        r.click("Scene", step="0c: Scene")
        ed.settle(30)
        folder = [i for i in lab.vis() if (i.text or "").strip() == "prefabs" and ("Project" in i.window or "SideBar" in i.window)]
        if lab.press(folder, "0c copy: open prefabs", "the prefabs folder"):
            ed.settle(15)
        files = [i for i in lab.vis() if (i.text or "").strip().startswith("cube") and ".prefab" in i.text]
        if files:
            x, y = files[0].centre
            ed.drag(x, y, 900, 380, steps=20)
            ed.settle(30)
            r.shot("c5-dragged")
        else:
            r.gap("0c copy: drag the file", "cube.prefab.json in the Project panel", "not listed")
        lab.say(f"0c copy: Cube rows in the scene before {before}, now {len([i for i in lab.vis() if i.window.lower().find('scene') >= 0 and i.text.startswith('Cube')])}")
    save_facts()
    # section 4 Try it: a Ghost layer
    game = [i for i in lab.vis() if i.window.lower().find("scene") >= 0 and i.text == "lesson_0c_rest"]
    if lab.press(game, "0c layers: the game's name", "the game's name at the top of the Scene tree"):
        ed.settle(20)
        got = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.text == "Add layer"], "0c layers: Add layer")
        if got:
            lab.press(got, "0c layers: Add layer", "Add layer")
            ed.settle(15)
            r.shot("c6-layer-added")
            names = [i for i in lab.vis() if "inspector" in i.window.lower() and i.tip.startswith("Layer name")]
            lab.say("0c layers: Layer name boxes: " + str([(i.kind, i.shown or i.text) for i in names]))
            if names:
                ed.click_at(*(int(v) for v in names[-1].centre))
                ed.settle(8)
                ed.key("a", "ctrl")
                ed.type("Ghost")
                ed.key("Return")
                ed.settle(20)
                r.shot("c6-layer-named")
    if lab.add("Plane", "0c layers: + Plane") and lab.add("Cube", "0c layers: + Cube"):
        three = inspector_find(r, lab, lambda: lab.triples(), "0c layers: Position")
        if three:
            lab.number(three[0][1], "3", "0c layers: cube at height 3")
        lab.rigid_body("0c layers: Rigid body")
        boxes = inspector_find(r, lab, lambda: [i for i in lab.vis() if "inspector" in i.window.lower() and i.kind == "checkbox" and "layer" in (i.tip + i.label).lower()], "0c layers: the table")
        r.shot("c6-table")
        lab.say("0c layers: table boxes: " + str([(i.label[-30:], i.tip[:60], [round(v) for v in i.rect]) for i in boxes]))
        grid = sorted(boxes, key=lambda i: (round(i.centre[1] / 10), i.centre[0]))
        if len(grid) == 4:
            on_default, on_ghost, with_default, with_ghost = grid
            for box in (on_ghost, on_default, with_default):
                ed.click_at(*(int(v) for v in box.centre))
                ed.settle(15)
            r.shot("c6-ghost-ticked")
            ed.key("s", "ctrl")
            ed.settle(40)
            play_shots(r, lab, "c6-play", [6, 20, 60])
        else:
            r.gap("0c layers: Is on / Collides with", "a table with two columns", f"{len(grid)} boxes found")
    save_facts()


def lessonN2(r):
    node_lesson(r, "lesson-n2-top-down-nodes.md", "dungeon.nodes.json", "dungeon.graph.json", "my_first_3d", [("W", 90), ("E", 3)], mistakes=bool(os.environ.get("LESSONS_MISTAKES")))


def lessonN4(r):
    node_lesson(r, "lesson-n4-isometric-nodes.md", "iso.nodes.json", "iso.graph.json", "my_iso_game", [("D", 60), ("W", 60), ("J", 3)], mistakes=bool(os.environ.get("LESSONS_MISTAKES")),
                ground=("Isometric", [f"{DUNGEON_PACK}/Tilesheet/tilesheet.png",
                                      *(f"{DUNGEON_PACK}/PNG/Default (64px)/Characters/{n}.png" for n in ("green_character", "red_character")),
                                      *(f"{DUNGEON_PACK}/PNG/Default (64px)/Items/{n}.png" for n in ("weapon_sword", "weapon_arrow")),
                                      f"{PLATFORM_PACK}/tile_coin.png", f"{PLATFORM_PACK}/tile_door.png"]))


def lessonN3(r):
    node_lesson(r, "lesson-n3-side-scroller-nodes.md", "side.nodes.json", "side.graph.json", "my_side_game", [("D", 60), ("Space", 5), ("A", 30)],
                mistakes=bool(os.environ.get("LESSONS_MISTAKES")), ground=("Side-scroller", [f"{PLATFORM_PACK}/{n}.png" for n in ("character_roundGreen", "character_roundRed", "tile_coin")]
                        + [f"{DUNGEON_PACK}/Tilesheet/tilesheet.png"]))


def lesson6(r):
    """Lesson 6: a 2D top-down dungeon kit project, its dungeon made in the 2D panel, then File > Export Game with Include assets."""
    import subprocess
    import time
    import kkui
    lab = Lab(r)
    ed = r.ed
    first = ed.port
    r.shot("launcher")
    if not r.click("New project", step="press New project"):
        return
    ed.settle(20)
    ed.click_at(1072, 104)
    ed.type("friend_dungeon")
    ed.settle(5)
    if not r.click("2D top-down dungeon", exact=False, step="pick the kit 2D top-down dungeon"):
        return
    ed.settle(10)
    r.shot("new-project-kit")
    try:
        r.click("Make and open", step="press Make and open")
    except kkui.UiError:
        pass
    child = find_child(r, first, "friend_dungeon")
    if child is None:
        r.gap("Make and open", "the new project opens in the editor", "no editor came up in 3 minutes")
        return
    r.ed = child
    child.settle(150)
    two_d_steps(r, undo=False, final="Top-down")
    r.ed.key("s", "ctrl")
    r.ed.settle(30)
    r.shot("saved")
    if not (r.click("File", step="step 2: the File menu")):
        return
    r.ed.settle(10)
    r.shot("file-menu")
    if not r.click("Export Game", exact=False, step="step 2: Export Game"):
        return
    r.ed.settle(30)
    r.shot("export-window")
    lab.dump("export-window")
    lab.say(f"as it opens: Export button on screen {bool([i for i in lab.vis() if i.text == 'Export' and 'export' in i.window.lower()])}")

    def texts():
        return [i.text for i in lab.vis() if "export" in i.window.lower() and i.text]

    lab.say("export window controls: " + str(texts()[:40]))
    # step 3: the Game list. Is the project the editor was opened on listed, and picked?
    r.banner("step 3: the Game list")
    r.ed.click_at(1255, 110)
    r.ed.settle(10)
    r.shot("game-list")
    rows = [i for i in lab.vis() if i.popup and i.text]
    lab.say("step 3: Game list entries: " + str([i.text for i in rows])[:900])
    mine = [i for i in rows if "friend" in i.text.lower()]
    seen = [i.text for i in rows]
    for _ in range(30):
        if mine or not rows:
            break
        at = rows[len(rows) // 2].centre
        r.ed.wheel(at[0], at[1], -4)
        r.ed.settle(6)
        rows = [i for i in lab.vis() if i.popup and i.text]
        fresh = [i.text for i in rows if i.text not in seen]
        seen += fresh
        mine = [i for i in rows if "friend" in i.text.lower()]
        if not fresh and not mine:
            break
    r.shot("game-list-end")
    lab.say(f"step 3: {len(seen)} entries seen; last ones: {seen[-8:]}")
    if mine:
        lab.say("step 3: the project is listed as " + mine[0].text)
        lab.press(mine, "step 3: pick the project", "the project in the Game list")
        r.ed.settle(10)
        r.shot("game-picked")
    else:
        r.gap("step 3: Game", "the project friend_dungeon in the Game list", "not found after scrolling the list")
        r.ed.key("Tab")
    for _ in range(10):
        if [i for i in lab.vis() if i.text == "Include assets"]:
            break
        r.ed.wheel(960, 700, -5)
        r.ed.settle(8)
    r.shot("export-options")
    lab.dump("export-options")
    lab.say("export options controls: " + str(texts()[:40]))
    if lab.press([i for i in lab.vis() if i.text == "Include assets"], "step 5: Include assets", "an 'Include assets' button"):
        r.ed.settle(10)
        r.shot("include-assets")
    # where an export lands: a source checkout's dist/ (LESSONS_EXPORT_REPO), else the person's own "Kreative Kompas Projects/exports"
    if os.environ.get("LESSONS_EXPORT_REPO"):
        where = pathlib.Path(os.environ["LESSONS_EXPORT_REPO"])
        dist = where / "dist"
    else:
        env = open(f"/proc/{OPENED[-1]}/environ", "rb").read().decode(errors="replace")
        dist = pathlib.Path(env.split("\0HOME=", 1)[1].split("\0", 1)[0]) / "Kreative Kompas Projects" / "exports"
        where = pathlib.Path(r.bin)

    def running():
        out = subprocess.run(["pgrep", "-af", "export_game.py"], capture_output=True, text=True).stdout
        return [l for l in out.splitlines() if str(where) in l]

    def export(tag):
        for _ in range(10):
            if [i for i in lab.vis() if i.text == "Export" and "export" in i.window.lower()]:
                break
            r.ed.wheel(960, 700, -5)
            r.ed.settle(8)
        if not lab.press([i for i in lab.vis() if i.text == "Export" and "export" in i.window.lower()], f"step 6: Export ({tag})", "the Export button"):
            return
        r.ed.settle(20)
        lab.say(f"{tag}: command: " + " | ".join(running())[:700])
        r.shot(f"{tag}-exporting")
        t = time.time()
        while running() and time.time() - t < 420:
            time.sleep(5)
        r.ed.settle(60)
        lab.say(f"{tag}: export ran {time.time() - t:.0f} s, still running: {bool(running())}")
        r.shot(f"{tag}-result")
        if lab.press([i for i in lab.vis() if i.text == "Details"], f"{tag}: open Details", "the Details section"):
            r.ed.settle(10)
            for _ in range(6):
                r.ed.wheel(960, 700, -8)
                r.ed.settle(6)
            r.shot(f"{tag}-details")
        lab.dump(f"{tag}-result")
        got = sorted(str(p.relative_to(dist)) for p in dist.rglob("*") if p.is_file()) if dist.is_dir() else []
        lab.say(f"{tag}: {len(got)} files under {dist}; the project's: " + str([g for g in got if "twod_project" in g or "tilesheet" in g or "friend_dungeon" in g.split('/')[-1]][:20]))
        keep = os.environ.get("LESSONS_KEEP")
        if keep and got:   # the test's home folder goes away with the run: keep the export for the check of the exported game
            shutil.copytree(dist, keep, dirs_exist_ok=True, symlinks=True)
            lab.say(f"{tag}: export copied to {keep}")

    export("first")
    if not (dist.is_dir() and list(dist.rglob("twod_project.json"))):
        if lab.press([i for i in lab.vis() if i.text == "Build it first"], "step 5: untick Build it first", "the 'Build it first' box"):
            r.ed.settle(10)
            export("second")
    (r.out / "facts.json").write_text(json.dumps(lab.facts, indent=1))


LESSONS = {"0": lesson0, "1": lesson1, "1b": lesson1b, "B": lessonB, "K": lessonK, "T": lessonT, "2d": lesson2d, "3": lesson3, "L1": lessonL1, "D1": lessonD1, "D2": lessonD2, "D3": lessonD3, "B40": lessonB40, "C40": lessonC40, "G49": lessonG49, "F1": lesson1_full, "D0": lesson0d, "D0N": lesson0d_nocode, "S2": lessonS2, "S3": lessonS3, "S4": lessonS4, "G72": lessonG72, "G83": lessonG83, "0E": lesson0e, "0F": lesson0f, "0FN": lesson0f_nocode, "0FB": lesson0f_both, "0FC": lesson0f_camera, "0FD": lesson0f_delete_cube, "0GC": lesson0g_char, "0G": lesson0g, "S4P": lessonS4P, "0CF": lesson0c_file, "PICK": lessonPick, "C61": lesson0c_rest, "B61F": lesson0b_rest, "B61P": lesson0b_physics, "G97": lessonG97, "S5": lessonS5, "HUD": lessonHUD, "N1": lessonN1, "N3": lessonN3, "N2": lessonN2, "N4": lessonN4, "L6": lesson6}


def pick_port(low=7600, high=7899):
    """A free live-link port for this run, chosen at random in low..high (the launcher and the other mouse tests keep to their own ports)."""
    import random
    import socket
    ports = list(range(low, high + 1))
    random.shuffle(ports)
    for port in ports:
        with socket.socket() as sock:
            try:
                sock.bind(("127.0.0.1", port))
            except OSError:
                continue
        return port
    sys.exit(f"no free port between {low} and {high}")


class PrivateDisplay:
    """LESSONS_PRIVATE=1: a hidden screen of this run's own (Xvfb on a fixed number from :90 up, software Vulkan). The editor's input comes over the live
    link, so no desktop, pointer or mouse queue is shared. Never :0, and never Xvfb -displayfd (it can take the desktop's number)."""

    def __init__(self):
        import subprocess
        import time
        taken = pathlib.Path("/proc/net/unix").read_text()
        for n in range(90, 160):
            sock = f"/tmp/.X11-unix/X{n}"
            if os.path.exists(sock) or os.path.exists(f"/tmp/.X{n}-lock") or re.search(re.escape(sock) + r"$", taken, re.M):
                continue
            self.name = f":{n}"
            self.proc = subprocess.Popen(["Xvfb", self.name, "-screen", "0", "1920x1080x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            deadline = time.time() + 10
            while time.time() < deadline and self.proc.poll() is None:
                if os.path.exists(sock):
                    return
                time.sleep(0.2)
            self.stop()
        raise SystemExit("lessons_shots: no hidden screen could be started (Xvfb :90 to :159)")

    def env(self):
        icd = next((p for p in ("/usr/share/vulkan/icd.d/lvp_icd.x86_64.json", "/usr/share/vulkan/icd.d/lvp_icd.json") if os.path.exists(p)), None)
        if not icd:
            raise SystemExit("lessons_shots: the software Vulkan driver (lavapipe) is not installed; a hidden screen can not use the graphics card")
        return {"DISPLAY": self.name, "WAYLAND_DISPLAY": "", "HYPRLAND_INSTANCE_SIGNATURE": "", "SDL_VIDEODRIVER": "x11", "SDL_VIDEO_DRIVER": "x11",
                "VK_DRIVER_FILES": icd, "VK_ICD_FILENAMES": icd, "KHY_FULL_SPEED_IN_BACKGROUND": "1"}

    def stop(self):
        self.proc.terminate()
        self.proc.wait()

    @staticmethod
    def quick_double_clicks(editor_class):
        """Software drawing gives about 10 frames a second, and the harness's paced double click (a wait between each press and release) then takes longer
        than the editor allows: every double click is sent with nothing between."""
        plain = editor_class.input

        def quick(self, actions, timeout=120.0):
            out = list(actions)
            for i in range(len(out) - 6):
                if [next(iter(a)) for a in out[i:i + 7]] == ["down", "wait", "up", "wait", "down", "wait", "up"]:
                    out[i:i + 7] = [out[i], out[i + 2], out[i + 4], out[i + 6]]
                    break
            return plain(self, out, timeout)
        editor_class.input = quick


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lesson", choices=sorted(LESSONS))
    ap.add_argument("out")
    ap.add_argument("--uitest", required=True, help="the folder with driver.py and kkui.py")
    ap.add_argument("--root", required=True)
    ap.add_argument("--repo", default=None)
    ap.add_argument("--bin", default=None)
    ap.add_argument("--port", type=int, default=0, help="the editor's live-link port; 0 (the default) picks a free random one in 7600-7899 for this run")
    a = ap.parse_args()
    a.port = a.port or pick_port()
    print("live-link port for this run:", a.port, flush=True)
    sys.path.insert(0, os.path.abspath(a.uitest))
    import driver  # noqa: E402
    private = os.environ.get("LESSONS_PRIVATE") == "1"
    if not private and os.environ.get("UITEST_DISPLAY") != "DP-3":
        sys.exit("refusing to start: windows belong on DP-3 only (launch through ws7.sh, UITEST_DISPLAY=DP-3)")
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    a.bin = a.bin or os.path.join(a.root, "build-release", "bin")
    if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
        sys.exit("refusing to run from the shared builds folder: the programs write into it. Copy the build to a throwaway folder first.")
    a.__dict__["out"] = str(out)
    shared = getattr(driver.kkui, "acquire", None)  # the shared mouse protocol (queue, owner file, 30 s pause): kkui.acquire / release
    if private:
        shared = None
    elif shared:
        if not shared("lessons_shots", timeout=4800, log=lambda m: print(m, flush=True)):
            sys.exit("the mouse stayed busy")
    else:
        driver.take_lock()
    screen = PrivateDisplay() if private else None
    if screen:
        os.environ.update(screen.env())   # everything this run starts is on the hidden screen
        screen.quick_double_clicks(driver.kkui.Editor)
        print(f"hidden screen {screen.name} (software Vulkan)", flush=True)
    signal.signal(signal.SIGALRM, lambda *_: sys.exit('lessons_shots: timed out, stopping and freeing the lock'))
    signal.alarm(int(os.environ.get('LESSONS_TIMEOUT', '420')))
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    sess = driver.Session(a)
    try:
        try:
            ed = sess.start(repo=a.repo)
        except driver.kkui.UiError:
            # the editor listened on a later port than asked for (the asked-for one was taken): find it
            ed = None
            for port in range(a.port, a.port + 8):
                e = driver.kkui.Editor(port, out)
                if e.alive():
                    ed = sess.ed = e
                    print("editor found on port", port, flush=True)
                    break
            if ed is None:
                raise
            ed.settle(60)
        r = Run(ed, out, a.lesson)
        r.bin = os.path.realpath(a.bin)
        LESSONS[a.lesson](r)
        (out / f"gaps-lesson{a.lesson}.json").write_text(json.dumps(r.gaps, indent=1))
    finally:
        # close what this run opened, and only that (the pids Open in editor started), even when the run failed
        import time
        for pid in OPENED:
            try:
                os.kill(pid, signal.SIGTERM)
            except OSError:
                pass
        deadline = time.time() + 8
        for pid in OPENED:
            while time.time() < deadline:
                try:
                    os.kill(pid, 0)
                except OSError:
                    break
                time.sleep(0.3)
            else:
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
        sess.stop()
        if screen:
            screen.stop()
        elif shared:
            driver.kkui.release("lessons_shots")
        else:
            driver.drop_lock()


if __name__ == "__main__":
    main()
