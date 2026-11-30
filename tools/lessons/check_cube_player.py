#!/usr/bin/env python3
"""Runs the player script of docs/manual/lesson-0d-make-the-cube-a-player.md (the cube from + Add with a Script component) with
recorded key presses and checks where the cube goes.

    python3 tools/lessons/check_cube_player.py [--bin BUILD_BIN] [--out DIR]

BUILD_BIN is your own build folder, or a throwaway copy of a shared build: never the shared one itself.

The file is built from the editor's own starter script plus the page's ```lua blocks, so page and check can not drift apart. The scene is what Lesson 0b leaves
behind (a 10 x 10 floor, a dynamic cube 3 metres up), as prefab files in tools/lessons/cube_player/, spawned by a small main.lua that
also prints the cube's place every frame. Runs, each on a frame-locked input tape (docs/TEST_HARNESS.md):

  move     falls and lands; Right held for 60 frames moves it right; Space jumps and it lands again; a second Space in the air does nothing
  wall     the same Right key held with a second cube in the way: it stops at the wall
  mistake  the page's deliberate mistake (up = 0): it never falls and Space does nothing
"""
import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser()
ap.add_argument("--bin", default=str(ROOT / "build-lessons" / "bin"))
ap.add_argument("--out", default=None)
a = ap.parse_args()
if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
page = (ROOT / "docs" / "manual" / "lesson-0d-make-the-cube-a-player.md").read_text()
blocks = re.findall(r"```lua\n(.*?)\n```", page, re.S)
keys, update, mistake_line = blocks[0], blocks[1], blocks[2].strip()
# the file Add component > Script writes for a prefab called "cube", read from the editor's own source so it can not drift
src = (ROOT / "engine" / "src" / "modules" / "EditorAddUi.cpp").read_text()
chunk = src[src.index('out << "-- " << next.name'):]
chunk = chunk[:chunk.index("}\n")]
starter = "".join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', chunk.replace("<< next.name <<", '<< "cube" <<'))).encode().decode("unicode_escape")
lines = starter.rstrip("\n").split("\n")
at_key = next(i for i, l in enumerate(lines) if l.startswith("-- copy is")) + 1
lines[at_key:at_key] = keys.split("\n")
at_up = next(i for i, l in enumerate(lines) if l.strip().startswith("update = function(copy, dt)")) + 1
lines[at_up:at_up] = update.split("\n")
script = "\n".join(lines)
GOOD = "local up = speed.y"
if GOOD not in script or mistake_line == GOOD:
    sys.exit("the page's script no longer has the line its mistake changes: " + GOOD)
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-lesson0d."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
RIGHT, SPACE = (79, 1073741903), (44, 32)
# (frame, key, frames held): Right from 90 for 60 frames, Space on the ground at 180, Space again in the air at 200
TAPE = [(90, RIGHT, 60), (180, SPACE, 3), (200, SPACE, 3), (320, SPACE, 2), (440, SPACE, 1)]
FRAMES = 520


def run(name, text, wall=False):
    project = tmp / name
    shutil.copytree(ROOT / "kits" / "blank", project, ignore=shutil.ignore_patterns("kit.json"))
    shutil.copytree(ROOT / "tools" / "lessons" / "cube_player", project, dirs_exist_ok=True)
    # lesson 0b's floor and cube (as prefab files, the way + Add writes them), the cube's script as the page builds it, and a
    # main.lua that places them and prints where the cube is
    (project / "scripts" / "cube.lua").write_text(text + "\n")
    (project / "scripts" / "main.lua").write_text(f"""prefab.spawn("plane", {{ pos = Vec(0, 0, 0) }})
local cube = prefab.spawn("cube", {{ pos = Vec(0, 3, 0) }})
{'prefab.spawn("cube2", { pos = Vec(3, 0, 0) })' if wall else ''}
local frame = 0
hook.Add("Tick", "check_0d", function()
  frame = frame + 1
  local body = prefab.body(cube)          -- made on the first game frame
  if not body then return end
  local p = physics.position(body)
  if frame == 2 or frame == 30 or frame == 60 or frame == 80 or frame == 89 or frame == 120 or frame == 150 or frame == 155
     or frame == 179 or (frame >= 182 and frame <= 262 and frame % 4 == 2) or frame == 270 or frame == 318 or frame == 345
     or frame == 438 or frame == 465 then
    print(string.format("AT %d %.3f %.3f %.3f", frame, p.x, p.y, p.z))
  end
end)
""")
    lines = ["khy-input-tape 1"]
    for frame, (sc, code), length in TAPE:
        lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
    (project / "keys.tape").write_text("\n".join(lines) + "\n")
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(project / "scripts"),
           "--frames", str(FRAMES), "--replay", str(project / "keys.tape"), "--shots", f"170:{out / (name + '-after-right.png')},195:{out / (name + '-jump.png')}",
           "--headless", "--seconds", "900"]
    for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
        text_out = r.stdout + r.stderr
        if "SDL_Init failed" not in text_out:
            break
    if "with no errors" not in text_out:
        sys.exit(f"{name}: the game did not run clean:\n" + text_out[-3000:])
    at = {int(m[0]): (float(m[1]), float(m[2]), float(m[3])) for m in re.findall(r"AT (\d+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", text_out)}
    if len(at) < 28:
        sys.exit(f"{name}: only {len(at)} places were printed:\n" + text_out[-3000:])
    return at


def need(ok, why):
    if not ok:
        sys.exit("FAILED: " + why)
    print("ok:", why)


def show(name, at):
    print(name, " | ".join(f"{f}: x {at[f][0]:.2f} y {at[f][1]:.2f}" for f in (2, 30, 60, 89, 120, 150, 179, 186, 194, 202, 210, 230, 262, 270) if f in at))


move = run("move", script)
show("move", move)
ground = move[89][1]
need(move[2][1] > ground + 2.0 and abs(move[80][1] - ground) < 0.02, f"the cube falls from {move[2][1]:.2f} and rests at {ground:.2f}")
need(move[150][0] - move[89][0] > 2.5, f"60 frames of Right move it from x {move[89][0]:.2f} to {move[150][0]:.2f}")
need(abs(move[179][0] - move[155][0]) < 0.3, f"it stops when the key is let go (x {move[155][0]:.2f} at 155, {move[179][0]:.2f} at 179)")
top = max(move[f][1] for f in range(180, 271) if f in move)
need(top > ground + 0.8, f"Space lifts it from {ground:.2f} to {top:.2f}")
need(top < ground + 1.6, f"the second Space in the air gives no second jump (top {top:.2f})")
need(abs(move[270][1] - ground) < 0.05, f"it lands again (y {move[270][1]:.2f} at frame 270)")
for press, at in ((320, 345), (440, 465)):  # Space again from where it came to rest after a landing, also as a one-frame tap
    need(move[at][1] > move[at - 27][1] + 0.5, f"Space at frame {press}, resting at {move[at - 27][1]:.3f}: up to {move[at][1]:.2f} at frame {at}")
wall = run("wall", script, wall=True)
show("wall", wall)
need(wall[150][0] < 2.1, f"with a cube in the way (its side at x 2.5) it stops at x {wall[150][0]:.2f}")
bad = run("mistake", script.replace(GOOD, mistake_line))
show("mistake", bad)
need(bad[89][1] > 2.5, f"with the mistake it never falls (y {bad[89][1]:.2f} at frame 89)")
need(max(bad[f][1] for f in range(180, 271) if f in bad) - bad[179][1] < 0.3, "with the mistake Space does not make it jump")
print("lesson 0d: all runs passed; pictures in", out)
