#!/usr/bin/env python3
"""Saving a mood while "Before" shows the old one keeps the change (review R42), by mouse.

Makes a throw-away project, opens the Lighting panel in the real editor, drags the sun's strength, switches Before on
(the game shows the mood as its file has it) and presses Ctrl+S. The game's own mood file must hold the new strength.
Before the fix it held the old mood, the editor said "Mood saved" and the change was lost when the editor closed.

  python3 tools/editor/mood_before_check.py BIN_DIR [PORT]     (BIN_DIR is the build's bin folder)
Needs a display (Xvfb) and a Vulkan driver (lavapipe is fine): set DISPLAY and VK_ICD_FILENAMES as for the other checks.
"""
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent / "uitest"))
import kkui  # noqa: E402

GAME = {"id": "local.r42", "title": "R42", "host": "starter_game",
        "modules": ["Settings", "Input", "RigidBodies", "UI", "Audio", "Scripts", "GameShell"], "packs": []}
MOODS = pathlib.Path(__file__).resolve().parents[2] / "assets" / "moods"
STRENGTH = "How strong the sunlight is"


def pick(ed, text, window="Lighting"):
    """The control with `text` in its name or tooltip; waits for it."""
    got, _ = ed.wait_for(lambda f: f.find(text, window=window, exact=False), seconds=20)
    if not got:
        raise RuntimeError("no control '%s' in the %s panel" % (text, window))
    return got[0]


def strength(file):
    """The sun's strength in a mood file, None when it has none."""
    inside = False
    for line in file.read_text().splitlines():
        if not line.startswith(" "):
            inside = line.startswith("sun:")
        found = re.search(r"\bintensity:\s*([-0-9.eE]+)", line)
        if inside and found:
            return float(found.group(1))
    return None


def check(ed, game):
    ed.ask("command", "editor.open")
    ed.settle(6)
    ed.ask("command", "view.lighting")
    ed.ask("command", "view.tallPanel")
    ed.settle(6)
    ed.click(pick(ed, "Moods, sky, sun, fog", window="OverViewport"))
    x, y = pick(ed, STRENGTH).centre
    ed.drag(x, y, x - 25, y, steps=5)
    ed.settle(4)
    if "Lighting" not in ed.frame().raw.get("undo", ""):
        return ["dragging the sun's strength made no undo step"]
    before = "Shows the mood as its file has it"
    ed.click(pick(ed, before))
    ed.settle(4)
    ed.key("S", "ctrl")
    ed.settle(6)
    said = ed.frame().raw.get("status", {}).get("text", "")
    files = sorted((game / "moods").glob("*.yaml"))
    if "Mood saved" not in said or len(files) != 1:
        return ["Ctrl+S did not save the mood (it said: %s)" % said]
    shipped = strength(MOODS / files[0].name)
    kept = strength(files[0])
    print("the sun's strength: %s in the engine's mood, %s in the game's file after the drag to the left" % (shipped, kept))
    if kept is None or shipped is None or kept >= shipped:
        return ["Ctrl+S with Before on wrote the old mood: the changed strength is in no file"]
    return []


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    bin_dir = os.path.abspath(sys.argv[1])
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 7871
    with tempfile.TemporaryDirectory(prefix="khy_r42_") as root:
        game = pathlib.Path(root) / "game"
        (game / "scripts").mkdir(parents=True)
        (game / "game.json").write_text(json.dumps(GAME))
        (game / "scripts" / "main.lua").write_text("-- empty\n")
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
    print("mood_before_check:", "FAILED" if failures else "ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
