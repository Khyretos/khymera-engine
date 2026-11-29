#!/usr/bin/env python3
"""Undo check: every scene tree edit (Duplicate, Copy + Paste, Cut, Delete) is undone and redone exactly.

    python3 tools/editor/undo_check.py BIN_DIR [--keep DIR]

BIN_DIR holds games/starter_game (build/bin). It makes a small project in a temporary folder (a cube a script places, and
a cube placed in the editor), runs the editor on it with the live link, and for each edit on each cube checks:

    the edit changes the scene;
    Ctrl+Z (edit.undo) gives back exactly the scene before: the same rows with the same "#N", the same pick, the same UUID;
    Ctrl+Y (edit.redo) gives back exactly the scene after.

It prints one line a check and exits 1 when one fails. Needs a display (DISPLAY, or xvfb-run in front). This is the
command-level twin of the mouse test's undo suite (tools/editor/uitest/undo.py), which does the same edits with real keys.
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import shutil
import socket
import subprocess
import sys
import tempfile
import time

CUBE = """v -0.5 0 -0.5
v 0.5 0 -0.5
v 0.5 1 -0.5
v -0.5 1 -0.5
v -0.5 0 0.5
v 0.5 0 0.5
v 0.5 1 0.5
v -0.5 1 0.5
f 1 2 3 4
f 5 8 7 6
f 1 5 6 2
f 2 6 7 3
f 3 7 8 4
f 5 1 4 8
"""

MAIN = """-- undo_check.py: one cube a script places (the editor can only hide it), the editor places the other.
local cube = models.load("models/cube.obj")
models.spawn(cube, { pos = Vec(4, 0, 0) })
"""


class Editor:
    def __init__(self, port: int):
        self.port = port

    def ask(self, what: str, arg: str = "") -> dict:
        for _ in range(300):
            try:
                s = socket.create_connection(("127.0.0.1", self.port), timeout=60)
                break
            except OSError:
                time.sleep(0.2)
        else:
            raise RuntimeError("the editor's live link never answered")
        s.sendall((json.dumps({"what": what, "arg": arg}) + "\n").encode())
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            buf += chunk
        s.close()
        return json.loads(buf)

    def lua(self, code: str) -> list:
        r = self.ask("lua", code)
        return r.get("output", [])

    def command(self, cmd: str) -> dict:
        r = self.ask("command", cmd)
        time.sleep(0.15)  # a frame or two: the tree is drawn again
        return r

    def state(self) -> str:
        rows = self.ask("objects", "cube.obj").get("objects", [])
        picked = self.lua("local i = editor.selected(); print(i and (tostring(i) .. ' ' .. tostring(scene.idOf(i))) or '-')")
        return json.dumps({"rows": sorted(r["name"] for r in rows), "picked": picked}, sort_keys=True)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("bin", help="the folder with games/starter_game (build/bin)")
    ap.add_argument("--keep", help="make the project here and keep it")
    ap.add_argument("--port", type=int, default=7593)
    args = ap.parse_args()
    exe = pathlib.Path(args.bin) / "games" / "starter_game"
    if not exe.exists():
        print(f"no {exe}", file=sys.stderr)
        return 2
    root = pathlib.Path(args.keep or tempfile.mkdtemp(prefix="khy-undo-"))
    proj = root / "undo-check"
    (proj / "models").mkdir(parents=True, exist_ok=True)
    (proj / "scripts").mkdir(exist_ok=True)
    (proj / "models" / "cube.obj").write_text(CUBE)
    (proj / "scripts" / "main.lua").write_text(MAIN)
    (proj / "game.json").write_text(json.dumps({"title": "Undo check", "packs": [], "host": "starter_game", "mood": "studio"}))
    home = root / "home"
    home.mkdir(exist_ok=True)
    env = dict(os.environ, HOME=str(home), KHY_MAIN_MENU="0", KHY_SKIP_INTRO="1", KHY_EDITOR="1", KHY_WINDOW="1000x700",
               KHY_PROJECT_DIR=str(proj), KHY_SCRIPTS_DIR=str(proj / "scripts"), KHY_LIVE=str(args.port))
    log = open(root / "editor.log", "w")
    p = subprocess.Popen([str(exe.resolve())], cwd=str(exe.parent), env=env, stdout=log, stderr=subprocess.STDOUT)
    ed = Editor(args.port)
    failed = 0

    def check(ok: bool, line: str) -> None:
        nonlocal failed
        print(("ok    " if ok else "FAIL  ") + line)
        failed += 0 if ok else 1

    try:
        ed.ask("ping")
        ed.command("editor.open")
        time.sleep(1.0)
        placed = ed.lua('local i = editor.add("models/cube.obj", {0, 0, 0}); print(i)')
        check(bool(placed) and placed[0] not in ("nil", ""), f"a cube placed in the editor ({placed})")
        rows = sorted(r["name"] for r in ed.ask("objects", "cube.obj").get("objects", []))
        check(len(rows) == 2, f"two cubes in the tree: {rows}")
        if len(rows) != 2:
            return 1
        mine = ed.lua("print(editor.selected())")[0]
        edits = [("duplicate", ["edit.duplicate"]), ("copy and paste", ["edit.copy", "edit.paste"]), ("cut", ["edit.cut"]),
                 ("delete", ["edit.delete"])]
        for who in ("placed in the editor", "made by a script"):
            for name, cmds in edits:
                # Pick the cube: the editor's one by its instance, the script's one as the other row.
                rows = sorted(r["name"] for r in ed.ask("objects", "cube.obj").get("objects", []))
                target = [r for r in rows if r.endswith("#" + mine)] if who.startswith("placed") else [r for r in rows if not r.endswith("#" + mine)]
                if not target:
                    check(False, f"{name} on the cube {who}: not in the tree ({rows})")
                    continue
                ed.ask("select", target[0])
                time.sleep(0.15)
                before = ed.state()
                for c in cmds:
                    r = ed.command(c)
                    if not r.get("ok"):
                        check(False, f"{name} on the cube {who}: {c} did not run ({r.get('error')})")
                after = ed.state()
                check(after != before, f"{name} on the cube {who} changes the scene")
                ed.command("edit.undo")
                undone = ed.state()
                check(undone == before, f"{name} on the cube {who}: Ctrl+Z gives back the scene before" +
                      ("" if undone == before else f"\n        before {before}\n        undone {undone}"))
                ed.command("edit.redo")
                redone = ed.state()
                check(redone == after, f"{name} on the cube {who}: Ctrl+Y gives back the scene after" +
                      ("" if redone == after else f"\n        after  {after}\n        redone {redone}"))
                ed.command("edit.undo")  # back to the two cubes for the next edit
                check(ed.state() == before, f"{name} on the cube {who}: undone again for the next check")
    finally:
        try:
            ed.ask("quit")
        except Exception:
            pass
        try:
            p.wait(timeout=20)
        except subprocess.TimeoutExpired:
            p.kill()
        log.close()
        if not args.keep:
            shutil.rmtree(root, ignore_errors=True)
    print(f"{'FAILED' if failed else 'PASSED'}: {failed} check(s) failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
