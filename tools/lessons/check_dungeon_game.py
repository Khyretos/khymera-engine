#!/usr/bin/env python3
"""Proves lesson 5 (Scribble Dungeon in three views, kits/2d_dungeon) in all three views with frame-locked input tapes.

  python3 tools/lessons/check_dungeon_game.py [--build build-lessons] [--out DIR]

For each view (top-down, isometric, side-scroller) a project is made in a temp folder: the kit's scripts and art, and the dungeon the
2D panel's Make dungeon makes (the TwoDFixtures test writes the twod_project.json: Dungeons tile sheet, floor tile 1, wall tile 7, seed 1).
tools/check_game runs it headless with a tape (keys play in the game frame written here, 1/60 s a frame, so load changes nothing):

  weapons   keys 2 and 3 with J: the bow lets an arrow go, the spear thrusts (pictures at the start, the arrow, the thrust)
  locked    the hero starts beside the door with no coins, E: "The door is locked"
  won       the same with all five coins counted: E: "Level won!"
  restart   the dungeon changes while the game runs: the game takes itself away and starts again, no error
  jumpkill  (side-scroller) the hero starts above a red bean and lands on it: red beans left 18 -> 17

`locked`, `won` and `jumpkill` change the copy of the script in the temp folder by one line each (the hero's start, the coins already
counted) so a tape can reach them; the kit itself is not changed. It fails when a run reports an error or a picture is missing.
"""
import argparse
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
ap.add_argument("--build", default="build-lessons")
ap.add_argument("--out", default=None)
ap.add_argument("--views", default="top-down,isometric,side-scroller")
a = ap.parse_args()
build = ROOT / a.build
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-lesson5."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
KEYS = {"1": (30, 49), "2": (31, 50), "3": (32, 51), "j": (13, 106), "e": (8, 101), "w": (26, 119)}  # USB scancode, key code


def tape(events):
    lines = ["khy-input-tape 1"]
    for frame, key, length in events:
        sc, code = KEYS[key]
        lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
    return "\n".join(lines) + "\n"


def fixture(view):
    fx = tmp / f"fixture-{view}"
    (fx / "assets" / "kenney").mkdir(parents=True)
    shutil.copy(ROOT / "kits" / "2d_dungeon" / "assets" / "kenney" / "tilesheet.png", fx / "assets" / "kenney" / "tilesheet.png")
    r = subprocess.run([str(build / "bin" / "tests" / "khy_tests"), "--gtest_filter=TwoDFixtures.*"],
                       env=dict(os.environ, KHY_WRITE_FIXTURE_DIR=str(fx), KHY_FIXTURE_VIEW=view, KHY_FIXTURE_IMAGE="assets/kenney/tilesheet.png",
                                KHY_FIXTURE_FLOOR="1", KHY_FIXTURE_WALL="7"), capture_output=True, text=True)
    if not (fx / "twod_project.json").exists():
        sys.exit(f"the TwoDFixtures test did not write the {view} dungeon:\n" + r.stdout[-1500:])
    return fx / "twod_project.json"


def run(view, name, events, frames, shots, edit=None):
    project = tmp / f"{view}-{name}"
    shutil.copytree(ROOT / "kits" / "2d_dungeon", project, ignore=shutil.ignore_patterns("kit.json", "CREDITS.md"))
    shutil.copy(JSON[view], project / "twod_project.json")
    script = project / "scripts" / "dungeon_game.lua"
    if edit:
        text = script.read_text()
        for old, new in edit:
            if old not in text:
                sys.exit(f"{name}: the kit script no longer has the line to change: {old}")
            text = text.replace(old, new, 1)
        script.write_text(text)
    (project / "keys.tape").write_text(tape(events))
    pics = {label: out / f"{view}-{name}-{label}.png" for label, _ in shots}
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", str(build / "bin"), "--scripts", str(project / "scripts"),
           "--frames", str(frames), "--replay", str(project / "keys.tape"), "--shots", ",".join(f"{f}:{pics[label]}" for label, f in shots),
           "--headless", "--seconds", "900"]
    for attempt in range(3):  # another test may have taken the virtual display this one picked a moment before: try again
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
        text = r.stdout + r.stderr
        if "SDL_Init failed" not in text:
            break
        print(f"{view} {name}: no virtual display, trying again", flush=True)
    if "with no errors" not in text:
        sys.exit(f"{view} {name}: the game did not run clean:\n" + text[-3000:])
    if not all(p.exists() and p.stat().st_size > 0 for p in pics.values()):
        sys.exit(f"{view} {name}: a picture is missing")
    print(f"{view} {name}: clean", flush=True)


HERO = "local hero = body { pos = d.start,"
NEAR_DOOR = "local hero = body { pos = d.exit + Vec(-0.8, 0),"
ALL_COINS = "local totalCoins, got = #coins, 0"
try:
    views = a.views.split(",")
    JSON = {v: fixture(v) for v in views}
    for v in views:
        run(v, "weapons", [(40, "2", 2), (60, "j", 2), (90, "3", 2), (105, "j", 2)], 130, [("start", 30), ("arrow", 70), ("thrust", 112)])
        run(v, "locked", [(40, "e", 2)], 70, [("note", 60)], [(HERO, NEAR_DOOR)])
        run(v, "won", [(40, "e", 2)], 70, [("note", 60)], [(HERO, NEAR_DOOR), (ALL_COINS, "local totalCoins, got = #coins, #coins")])
        # restart: the dungeon "changes" at frame 60 (the signature is made to differ in the temporary copy): the game must take itself away and build again, no error
        run(v, "restart", [], 150, [("after", 140)], [("local function sign(d) return d.view", "local ticks = 0\nlocal function sign(d) ticks = ticks + 1; return (ticks > 120 and \"b\" or \"a\") .. d.view")])
        if v == "side-scroller":
            run(v, "jumpkill", [], 120, [("before", 3), ("after", 100)], [(HERO, "local hero = body { pos = d.enemies[1] + Vec(0, 4),")])
    print(f"lesson 5: all three views ran clean; pictures in {out}")
finally:
    shutil.rmtree(tmp / "unused", ignore_errors=True)
