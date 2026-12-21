#!/usr/bin/env python3
"""Runs the node lessons' graphs in a real Blank project, so a lesson can not pass on paper and fail in the game.

  python3 tools/lessons/check_node_lessons.py [--build build-lessons] [--out DIR] [--keep]

1. khy_tests writes the lesson graphs (NodeLesson tests, KHY_WRITE_LESSON_DIR): walk (lesson n1), dungeon (n2), side (n3), iso (n4), arena (n5, U4b) and base (n6, U4b: the 2D base kit's game);
2. for each, a Blank project is made in a temp folder (kits/blank) with the graph in its graphs/ folder;
3. tools/check_game runs it headless with an input tape (keys held for a number of game frames, so load does not change what happens) and takes pictures;
4. it fails when a run reports an error, when a picture is missing or when the two walk pictures are the same (the model did not move).
The pictures are left in --out (default: a temp folder, printed) for a person to look at: this checks that the game runs, not that it looks right.
"""
import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
ap.add_argument("--build", default="build-lessons")
ap.add_argument("--bin", default=None, help="the game to run (default BUILD/bin): a build of batch 48 or newer, never the shared builds folder itself")
ap.add_argument("--out", default=None)
ap.add_argument("--keep", action="store_true")
ap.add_argument("--only", default=None, help="a comma list of the graphs to run (walk, dungeon, side, iso, arena, base); default all")
a = ap.parse_args()
build = ROOT / a.build
game_bin = a.bin or str(build / "bin")
if "/khymera-engine-builds/" in os.path.realpath(game_bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(game_bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-nodelesson."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
def dungeon_with_art(project, view):
    """Puts into the project what the reader's Import and Make dungeon put there: the 2D kits' copies of Kenney's pictures (the download's
    names) in assets/textures/, and twod_project.json (the Dungeons sheet, floor tile 1, wall tile 7, seed 1). Returns its path."""
    art = project / "assets" / "textures"
    art.mkdir(parents=True)
    for kit in ("2d_side", "2d_dungeon"):
        for png in (ROOT / "kits" / kit / "scripts" / "kenney").glob("*.png"):
            shutil.copy(png, art / png.name)
    shutil.copy(ROOT / "kits" / "2d_dungeon" / "assets" / "kenney" / "tilesheet.png", art / "tilesheet.png")
    fx = tmp / f"fixture-{view}"
    (fx / "assets" / "textures").mkdir(parents=True)
    shutil.copy(art / "tilesheet.png", fx / "assets" / "textures" / "tilesheet.png")
    r = subprocess.run([str(build / "bin" / "tests" / "khy_tests"), "--gtest_filter=TwoDFixtures.*"],
                       env=dict(os.environ, KHY_WRITE_FIXTURE_DIR=str(fx), KHY_FIXTURE_VIEW=view, KHY_FIXTURE_IMAGE="assets/textures/tilesheet.png",
                                KHY_FIXTURE_FLOOR="1", KHY_FIXTURE_WALL="7"), capture_output=True, text=True)
    if not (fx / "twod_project.json").exists():
        sys.exit(f"the TwoDFixtures test did not write the {view} dungeon:\n" + r.stdout[-1500:])
    shutil.copy(fx / "twod_project.json", project / "twod_project.json")
    return fx / "twod_project.json"


try:
    written = tmp / "written"
    written.mkdir()
    env = dict(os.environ, KHY_WRITE_LESSON_DIR=str(written))
    r = subprocess.run([str(build / "bin" / "tests" / "khy_tests"), "--gtest_filter=NodeLesson.*"], env=env, capture_output=True, text=True)
    if r.returncode != 0 or not (written / "walk.graph.json").exists() or not (written / "dungeon.graph.json").exists() or not (written / "side.graph.json").exists() or not (written / "iso.graph.json").exists() or not (written / "arena.graph.json").exists() or not (written / "base.graph.json").exists():
        sys.exit("the NodeLesson test failed:\n" + r.stdout[-2000:])
    # Key presses are tapes (docs/TEST_HARNESS.md "Tapes"): each event plays in the game frame written here, and the game runs 1/60 s a
    # frame, so what the hero does does not depend on how busy the machine is. USB scancodes: A 4, D 7, E 8, W 26, Space 44.
    def hold(scancode, key, down, up):
        return [f"{down} keydown {scancode} {key} 0 0", f"{up} keyup {scancode} {key} 0 0"]
    def iso_route(fixture_json):
        """Keys that walk the bean over the real isometric dungeon: through all five coins (nearest first), then to the door, and E.
        The bean moves 1 unit in 15 game frames (4 units a second at 1/60 s a frame) along one axis at a time, from cell centre to cell centre,
        so the walk is the same on every machine. Returns (tape events, [frame after each coin], frame of E)."""
        import collections
        import json
        j = json.loads(pathlib.Path(fixture_json).read_text())
        d = j["dungeons"][0]
        m = j["maps"][0]
        w, h, tiles = m["width"], m["height"], m["tiles"]
        wall = d["wallTile"]
        def free(x, y):
            return 0 <= x < w and 0 <= y < h and tiles[y * w + x] != wall
        def path(a, b):
            prev = {a: None}
            q = collections.deque([a])
            while q:
                cur = q.popleft()
                if cur == b:
                    break
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    n = (cur[0] + dx, cur[1] + dy)
                    if n not in prev and free(*n):
                        prev[n] = cur
                        q.append(n)
            cells = []
            cur = b
            while cur is not None:
                cells.append(cur)
                cur = prev[cur]
            return cells[::-1]
        here = tuple(d["start"])
        todo = [tuple(c) for c in d["coinCells"]]
        goals = []
        while todo:
            best = min(todo, key=lambda c: len(path(here, c)))
            goals.append(best)
            todo.remove(best)
            here = best
        goals.append(tuple(d["exit"]))
        keys = {(1, 0): D, (-1, 0): A, (0, 1): W, (0, -1): (22, ord("s"))}
        frame, here, runs, arrivals = 20, tuple(d["start"]), [], []   # runs: [key, first frame, last frame]
        for goal in goals:
            cells = path(here, goal)
            for a_, b_ in zip(cells, cells[1:]):
                key = keys[(b_[0] - a_[0], b_[1] - a_[1])]
                if runs and runs[-1][0] == key and runs[-1][2] == frame:
                    runs[-1][2] = frame + 15           # the same way again: the key stays down
                else:
                    if runs and runs[-1][2] == frame:
                        frame += 1                      # a new key: one frame with none, so the old one is up first
                    runs.append([key, frame, frame + 15])
                frame += 15
            arrivals.append(frame)
            here = goal
        events = []
        for key, a_, b_ in runs:
            events += hold(*key, a_, b_)
        eframe = frame + 12
        events += hold(*E, eframe, eframe + 2)
        return events, arrivals, eframe

    W, D, E, SPACE, A = (26, ord("w")), (7, ord("d")), (8, ord("e")), (44, 32), (4, ord("a"))
    runs = [
        # walk: W held from frame 30 to 226; the mannequin (speed 3) reaches the first step near frame 166, step 3 near 200 and the top
        # step (height 1.0) near 222; then it stands there while the camera settles (frame 330)
        ("walk", hold(*W, 30, 226), [("early", 60), ("mid", 200), ("steps", 330)], 340, True),
        # dungeon: W for 1.5 s (all five coins, close to the door), then E at frame 150; the camera settles by frame 330
        ("dungeon", hold(*W, 30, 120) + hold(*E, 150, 152), [("early", 90), ("won", 330)], 340, False),
        # side: D held from frame 30 (5 units a second): all five coins by frame 128, then Space at frame 135 for a jump beside the red bean
        ("side", hold(*D, 30, 128) + hold(*SPACE, 135, 137), [("early", 40), ("mid", 100), ("late", 150)], 160, True),
        # iso: A from frame 30 to 78 (three coins on the grid), D from 80 to 160 (the other two), E at the door at frame 170
        ("iso", None, None, None, True),   # the route over the real dungeon is worked out once the dungeon is made (iso_route)
        # arena (lesson n5, U4b): W from frame 30 to 150 (the walker and the mannequin on it go 6 m towards the gate), E at 170 (the gate
        # named "gate" lifts and turns green), Space at 200 (a jump); the enemy walks up to the guard and they fight (healths on screen by 560)
        ("arena", hold(*W, 30, 150) + hold(*E, 170, 172) + hold(*SPACE, 200, 202), [("early", 40), ("walked", 150), ("gate", 205), ("fight", 560)], 570, True),
        # base (lesson n6, U4b): D from frame 30 to 150 (5 units a second: past the first coin at x 9 by frame ~102, up to the red bean at
        # x 14), E at 160 (the sword touches the bean: "The red bean is beaten"); the camera follows the bean all the way
        ("base", hold(*D, 30, 150) + hold(*E, 160, 162), [("early", 40), ("coin", 110), ("beaten", 180)], 190, True),
    ]
    for name, keys, shots, frames, must_move in runs:
        if a.only and name not in a.only.split(","):
            continue
        project = tmp / f"project-{name}"
        shutil.copytree(ROOT / "kits" / "blank", project)
        (project / "graphs").mkdir()
        if name == "iso":  # the isometric dungeon the 2D panel makes (seed 1) and Kenney's art, imported (assets/textures/)
            fx = dungeon_with_art(project, "isometric")
            keys, arrivals, eframe = iso_route(fx)
            shoot = arrivals[0] + 4        # J just after the first coin: an arrow flies along the way the bean faces
            keys += hold(13, ord("j"), shoot, shoot + 2)
            shots = [("early", 40), ("first", arrivals[0] + 2), ("arrow", shoot + 14), ("mid", arrivals[2] + 6), ("won", eframe + 40)]
            frames = eframe + 50
            print(f"iso route: {len(keys) // 2} key holds, five coins by frame {arrivals[4]}, E at frame {eframe}", flush=True)
        if name == "side":  # the ground the 2D panel makes (Side-scroller dungeon, seed 1) and Kenney's art, imported
            dungeon_with_art(project, "side-scroller")
        if name == "base":  # only the 2D base kit's own pictures (Kenney, CC0), imported: the level is painted by the graph, no dungeon
            art = project / "assets" / "textures"
            art.mkdir(parents=True)
            for png in (ROOT / "kits" / "2d_base" / "scripts" / "kenney").glob("*.png"):
                shutil.copy(png, art / png.name)
        shutil.copy(written / f"{name}.graph.json", project / "graphs" / f"{name}.graph.json")
        pics = {label: out / f"{name}-{label}.png" for label, _ in shots}
        tape = project / "keys.tape"
        tape.write_text("khy-input-tape 1\n" + "\n".join(keys) + "\n")
        cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", game_bin, "--scripts", str(project / "scripts"),
               "--frames", str(frames), "--replay", str(tape), "--shots", ",".join(f"{f}:{pics[label]}" for label, f in shots),
               "--headless", "--seconds", "1200"]
        for attempt in range(3):  # another test may have taken the virtual display this one picked a moment before: try again
            r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1500)
            text = r.stdout + r.stderr
            if "SDL_Init failed" not in text:
                break
            print(f"{name}: no virtual display, trying again", flush=True)
        if "with no errors" not in text:
            sys.exit(f"{name}: the game did not run clean:\n" + text[-3000:])
        if not all(p.exists() and p.stat().st_size > 0 for p in pics.values()):
            sys.exit(f"{name}: a picture is missing")
        if must_move:
            hashes = [hashlib.sha256(p.read_bytes()).hexdigest() for p in pics.values()]
            if hashes[0] == hashes[-1]:
                sys.exit(f"{name}: the first and the last picture are the same: the model did not move")
        print(f"node lessons: the {name} graph ran clean in a Blank project; pictures in {out}")
finally:
    if not a.keep:
        for d in list(tmp.glob("project-*")) + [tmp / "written"]:
            shutil.rmtree(d, ignore_errors=True)
