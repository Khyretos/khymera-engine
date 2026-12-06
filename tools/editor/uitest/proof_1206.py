"""Proof pictures by clicking (Kees 2026-12-06: every done item carries proof). Each check is a few real pointer
moves and key presses in the editor, never an editor command, with a picture after each; the pictures and a
PROOF.md go to <out>/<id>/.

    run.sh proof OUT_DIR          (UITEST_DISPLAY / xvfb as for the other suites; UITEST_ARGS="--only G324" for one)

A check that cannot be done as written is FAILED and writes <out>/<id>/BROKEN.txt.
"""

from __future__ import annotations

import json
import pathlib
import time

import kkui
from ai_proof import items_dump, prepare
from lessons import Missing

RESULTS = []  # (id, status, note)


class Check:
    def __init__(self, ed, out, ident):
        self.ed = ed
        self.dir = pathlib.Path(out) / ident
        self.dir.mkdir(parents=True, exist_ok=True)
        self.id = ident
        self.n = 0

    def settle(self):
        for _ in range(6):
            self.ed.settle(8)
        return self.ed.frame()

    def find(self, text, **kw):
        fr = self.ed.frame()
        got = [i for i in fr.find(text, **kw) if i.enabled]
        if not got:
            got = [i for i in fr.dedup() if i.visible and i.enabled and text.lower() in i.text.lower()]
        return got

    def click(self, text, **kw):
        got = self.find(text, **kw)
        if not got:
            items_dump(self.ed, self.dir, f"missing-{text.split()[0].lower()}")
            raise Missing(f"no control called '{text}' on screen")
        ok, why = self.ed.click(got[0])
        self.settle()
        if not ok:
            raise Missing(f"'{text}' is covered: {why}")
        return got[0]

    def shot(self, what):
        self.n += 1
        old = self.ed.out
        self.ed.out = self.dir
        try:
            p = self.ed.shot(f"{self.id}-{self.n:02d}-{what}")
        finally:
            self.ed.out = old
        return p


def open_project(ed, out):
    c = Check(ed, out, "_open")
    c.settle()
    c.click("All projects")
    got = c.find("uitest_lua") or c.find("UI Test Lua Game")
    if not got:
        items_dump(ed, c.dir, "missing-project")
        raise Missing("uitest_lua is not on All projects")
    ed.click(got[0])
    c.settle()
    button = [i for i in c.find("Open") if i.kind == "button"] or c.find("Open")
    try:
        ed.click(button[0])
    except (kkui.UiError, OSError):
        pass
    time.sleep(5)
    ed.wait_alive(300)
    if not ed.wait_for(lambda fr: bool(fr.find("View", window="MainMenuBar")), 300)[0]:
        items_dump(ed, c.dir, "missing-editor")
        raise Missing("the editor did not open on the game")


def g324_loading_screen(ed, out, game):
    """G324: Inspector (nothing picked) > Loading screen: type two tips, Save tips; game.json has them."""
    c = Check(ed, out, "G324")
    c.settle()
    c.shot("inspector-nothing-picked")
    c.click("Loading screen")
    c.shot("section-open")
    box = [i for i in ed.frame().dedup() if i.visible and i.kind in ("input", "field", "multiline") and "loadingTips" in i.label]
    if not box:
        items_dump(ed, c.dir, "missing-box")
        raise Missing("no tips box under Loading screen")
    ed.click(box[0])
    ed.type("Mind the nails")
    ed.key("Return")
    ed.type("Tip: steel pays more at the skip")
    c.settle()
    c.shot("tips-typed")
    c.click("Save tips")
    c.shot("saved")
    data = json.loads((pathlib.Path(game) / "game.json").read_text())
    tips = data.get("loading", {}).get("tips", [])
    if tips != ["Mind the nails", "Tip: steel pays more at the skip"]:
        raise Missing(f"game.json loading.tips is {tips!r}")
    (c.dir / "game.json-after-save.txt").write_text(json.dumps(data.get("loading"), indent=2) + "\n")
    return f"game.json loading = {json.dumps(data.get('loading'))}"


CHECKS = {"G324": g324_loading_screen}


def run(sess, args):
    game = prepare(args.repo)
    (game / "game.json").exists() or (game / "game.json").write_text(json.dumps({"id": "uitest.lua", "title": "UI Test Lua Game"}, indent=2))
    only = [s for s in (getattr(args, "only", "") or "").split(",") if s] or list(CHECKS)
    ed = sess.start(repo=args.repo)
    open_project(ed, args.out)
    for ident in only:
        try:
            note = CHECKS[ident](ed, args.out, game) or ""
            RESULTS.append((ident, "passed", note))
        except (Missing, kkui.UiError) as ex:
            RESULTS.append((ident, "FAILED", str(ex)))
            (pathlib.Path(args.out) / ident / "BROKEN.txt").write_text(f"{ident}: {ex}\n")
    lines = ["# Proof by clicking", "", "| Item | Result | Note |", "|---|---|---|"] + [f"| {i} | {s} | {n} |" for i, s, n in RESULTS]
    (pathlib.Path(args.out) / "PROOF.md").write_text("\n".join(lines) + "\n")
    return sum(1 for r in RESULTS if r[1] != "passed")
