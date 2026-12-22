#!/usr/bin/env python3
"""Opening another graph in the Dependencies panel asks about unsaved changes first (review R45), by mouse.

Makes a throw-away project whose script wires two things, reads that graph from the scene, adds a node by hand and waits:
the node must stay (it was wiped when the panel read the scene again). Then Generated dungeon must ask first: Cancel keeps
the graph, Save and open writes it to the path box's file. Before the fix the added node was gone at once, both times.

  python3 tools/editor/dependencies_unsaved_check.py BIN_DIR [PORT]     (BIN_DIR is the build's bin folder)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine): set DISPLAY and VK_ICD_FILENAMES as for the other checks.
"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "uitest"))
import kkui  # noqa: E402

GAME = {"id": "local.r45", "title": "R45", "host": "starter_game",
        "modules": ["Settings", "Input", "RigidBodies", "UI", "Audio", "Scripts", "GameShell"], "packs": []}
MAIN = """wire.thing{name = "button", pos = Vec(0, 1, 0), outputs = {"onPress"}}
wire.thing{name = "door", pos = Vec(0, 1, 4), inputs = {open = function() end}}
"""
WIRES = {"wires": [{"from": "button", "output": "onPress", "to": "door", "input": "open"}]}


def pick(ed, text, window="Dependencies"):
    """The control with `text` in its name or tooltip; waits for it."""
    got, _ = ed.wait_for(lambda f: f.find(text, window=window, exact=False), seconds=20)
    if not got:
        raise RuntimeError("no control '%s' in the %s panel" % (text, window))
    return got[0]


def check(ed, game):
    failures = []
    ed.ask("command", "editor.open")
    ed.settle(6)
    ed.ask("command", "view.dependencies")
    ed.settle(6)
    undo = lambda: pick(ed, "Undo the last change").enabled  # noqa: E731  (on while the added node is there to take back)
    ed.click(pick(ed, "From this scene"))
    ed.settle(6)
    ed.click(pick(ed, "Add a node of this kind"))
    ed.settle(4)
    if not undo():
        return ["Add made no change"]
    ed.settle(45)  # the panel looks at the scene every 20 frames
    if not undo():
        failures.append("the node added to the scene's graph was wiped when the panel read the scene again")
        ed.click(pick(ed, "Add a node of this kind"))
        ed.settle(4)
    ed.click(pick(ed, "Generated dungeon"))
    ed.settle(6)
    if not ed.frame().find("Open without saving"):
        failures.append("Generated dungeon dropped the unsaved node without a question")
        return failures
    ed.click(ed.frame().find("Cancel")[0])
    ed.settle(4)
    if not undo():
        failures.append("Cancel did not keep the graph")
    ed.click(pick(ed, "Generated dungeon"))
    ed.settle(6)
    ed.click(ed.frame().find("Save and open")[0])
    ed.settle(6)
    saved = game / "dependencies" / "scene.json"
    if not saved.is_file():
        failures.append("Save and open wrote no dependencies/scene.json")
    if undo():
        failures.append("Save and open did not open the dungeon")
    return failures


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 7872
    with tempfile.TemporaryDirectory(prefix="khy_r45_") as root:
        game = pathlib.Path(root) / "game"
        (game / "scripts").mkdir(parents=True)
        (game / "game.json").write_text(json.dumps(GAME))
        (game / "scripts" / "main.lua").write_text(MAIN)
        (game / "scripts" / "wires.json").write_text(json.dumps(WIRES))
        env = dict(os.environ, HOME=root, XDG_CONFIG_HOME=root + "/.config", XDG_DATA_HOME=root + "/.local", KHY_MAIN_MENU="0",
                   KHY_SKIP_INTRO="1", KHY_EDITOR="1", KHY_WINDOW="1600x900", KHY_QUALITY="low", KHY_PROJECT_DIR=str(game),
                   KHY_SCRIPTS_DIR=str(game / "scripts"), KHY_LIVE=str(port))
        with open(os.path.join(root, "editor.log"), "w") as log:
            proc = subprocess.Popen([os.path.join(bin_dir, "games", "starter_game")], cwd=bin_dir, env=env, stdout=log, stderr=subprocess.STDOUT)
        ed = kkui.Editor(port, root)
        try:
            ed.wait_alive(180)
            time.sleep(3)
            failures = check(ed, game)
        except (RuntimeError, OSError, kkui.UiError) as e:
            failures = [str(e)]
        finally:
            proc.terminate()
            try:
                proc.wait(20)
            except subprocess.TimeoutExpired:
                proc.kill()
    for f in failures:
        print("FAIL:", f)
    print("dependencies_unsaved_check:", "FAILED" if failures else "ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
