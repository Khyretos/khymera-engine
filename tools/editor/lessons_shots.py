#!/usr/bin/env python3
"""Pictures for the beginner lessons (docs/manual/lesson-*.md), made by clicking like a person.

    tools/editor/lessons_shots.py LESSON OUT_DIR --uitest DIR --root DIR --repo SCRATCH

LESSON is 0, 1 or 3 (lesson 2 is a long build; see docs/lessons/EDITOR-GAPS.md for what stops it).
It uses the editor UI test harness (tools/editor/uitest: kkui.py and driver.py's Session, lock and DP-3 rule),
so every click is real input at a control that is under the pointer. Run it through the same wrapper as
uitest/run.sh (ws7.sh keeps the window on DP-3). One mouse user at a time: it takes /tmp/kke-mouse.lock.

Pictures are named lessonN-STEP.png, labelled "driver-clicked" in the lessons. A step that a person could not
do (no such control, covered, nothing changed) is written to OUT_DIR/gaps.json with the reason, for
docs/lessons/EDITOR-GAPS.md. Nothing is skipped silently.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import signal
import sys


class Run:
    def __init__(self, ed, out, lesson):
        self.ed, self.out, self.lesson, self.gaps = ed, pathlib.Path(out), lesson, []
        self.n = 0

    def shot(self, name):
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
    if r.click("climb_race", step="pick a project in the list"):
        r.ed.settle(10)
        r.shot("project-picked")
    if r.click("climb_race", double=True, step="double-click a project to open it"):
        r.ed.wait_for(lambda fr: fr.view and fr.view != "projects", 90)
        r.ed.settle(120)
        r.shot("project-open")
    for label in ("Files", "Assets", "Scene"):
        if r.click(label, step=f"click {label} in the left bar"):
            r.ed.settle(20)
            r.shot(f"left-{label.lower()}")


def lesson1(r):
    r.shot("projects-page")
    if not r.click("New game", step="click New game next to the search box"):
        return
    r.ed.settle(10)
    r.shot("new-game-box")
    fr = r.ed.frame()
    boxes = [i for i in fr.dedup() if i.visible and i.kind in ("input", "inputtext", "text")]
    if boxes:
        ok, _ = r.ed.click(boxes[-1])
        r.ed.type("my_first")
        r.ed.settle(5)
        r.shot("name-typed")
    else:
        r.gap("type the game's name", "a name box after New game", "no text box found in the frame")
    if r.click("Make", step="press Make"):
        r.ed.settle(30)
        r.shot("game-made")
    r.gap("open the new game and drag a character in",
          "double-click my_first: it starts in the editor",
          "a new game must be built first (./kke build my_first); the editor has no Build button here (confirm by hand)")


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


LESSONS = {"0": lesson0, "1": lesson1, "3": lesson3}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("lesson", choices=sorted(LESSONS))
    ap.add_argument("out")
    ap.add_argument("--uitest", required=True, help="the folder with driver.py and kkui.py")
    ap.add_argument("--root", required=True)
    ap.add_argument("--repo", default=None)
    ap.add_argument("--bin", default=None)
    ap.add_argument("--port", type=int, default=7411)
    a = ap.parse_args()
    sys.path.insert(0, os.path.abspath(a.uitest))
    import driver  # noqa: E402
    if os.environ.get("UITEST_DISPLAY") != "DP-3":
        sys.exit("refusing to start: windows belong on DP-3 only (launch through ws7.sh, UITEST_DISPLAY=DP-3)")
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    a.bin = a.bin or os.path.join(a.root, "build-release", "bin")
    a.__dict__["out"] = str(out)
    driver.take_lock()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    sess = driver.Session(a)
    try:
        ed = sess.start(repo=a.repo)
        r = Run(ed, out, a.lesson)
        LESSONS[a.lesson](r)
        (out / f"gaps-lesson{a.lesson}.json").write_text(json.dumps(r.gaps, indent=1))
    finally:
        sess.stop()
        driver.drop_lock()


if __name__ == "__main__":
    main()
