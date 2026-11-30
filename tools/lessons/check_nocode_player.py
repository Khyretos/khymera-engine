#!/usr/bin/env python3
"""Runs the no-code player of docs/manual/lesson-0d-make-the-cube-a-player.md: the cube with the Player control and Follow camera
components, no script of the reader's, with recorded key presses.

    python3 tools/lessons/check_nocode_player.py --bin BUILD_BIN [--out DIR]

BUILD_BIN is a build of batch 45 or newer: your own build folder, or a throwaway copy of a shared build, never the shared one.

A new Blank project, lesson 0b's floor and cube as prefab files (the cube with "player" and "followCamera", their values the ones
+ Add component starts with), placed by two script lines; a third prints the cube's and the camera's place. The keys are played
back from a frame-locked tape (docs/TEST_HARNESS.md): D, then S, then Space, then Right (an arrow key: it walks the cube from batch 48,
gap G67; the run prints how far, and does not fail on an older build where it stays put).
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
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-lesson0d-nocode."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
D, S, RIGHT, SPACE = (7, 100), (22, 115), (79, 1073741903), (44, 32)
TAPE = [(90, D, 60), (180, S, 45), (260, SPACE, 3), (360, RIGHT, 45)]
FRAMES = 440
project = tmp / "nocode"
shutil.copytree(ROOT / "kits" / "blank", project, ignore=shutil.ignore_patterns("kit.json"))
shutil.copytree(ROOT / "tools" / "lessons" / "cube_player", project, dirs_exist_ok=True)
cube = project / "prefabs" / "cube.prefab.json"
data = json.loads(cube.read_text())
del data["script"]
data["about"] = "A fixture for lesson 0d's no-code check: the cube with Player control and Follow camera."
data["player"] = {"speed": 4.0, "jump": 5.0}
data["followCamera"] = {"distance": 5.0, "height": 3.0}
cube.write_text(json.dumps(data, indent=2) + "\n")
(project / "scripts" / "main.lua").write_text("""prefab.spawn("plane", { pos = Vec(0, 0, 0) })
local cube = prefab.spawn("cube", { pos = Vec(0, 3, 0) })
local frame = 0
hook.Add("Tick", "check_0d_nocode", function()
  frame = frame + 1
  local body = prefab.body(cube)
  if not body then return end
  local p, c = physics.position(body), camera.position()
  if frame == 30 or frame == 85 or frame == 175 or frame == 255 or (frame >= 260 and frame <= 320 and frame % 10 == 0) or frame == 355 or frame == 440 then print(string.format("AT %d %.3f %.3f %.3f %.3f %.3f %.3f", frame, p.x, p.y, p.z, c.x, c.y, c.z)) end
end)
""")
lines = ["khy-input-tape 1"]
for frame, (sc, code), length in TAPE:
    lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
(project / "keys.tape").write_text("\n".join(lines) + "\n")
cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(project / "scripts"),
       "--frames", str(FRAMES), "--replay", str(project / "keys.tape"),
       "--shots", f"140:{out / 'nocode-walk.png'},280:{out / 'nocode-jump.png'}", "--headless", "--seconds", "900"]
for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
    r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
    text = r.stdout + r.stderr
    if "SDL_Init failed" not in text:
        break
if "with no errors" not in text:
    sys.exit("the game did not run clean:\n" + text[-3000:])
at = {int(m[0]): tuple(float(v) for v in m[1:]) for m in re.findall(r"AT (\d+) " + r" ".join([r"(-?[\d.]+)"] * 6), text)}
for f in sorted(at):
    x, y, z, cx, cy, cz = at[f]
    print(f"frame {f}: cube x {x:.2f} y {y:.2f} z {z:.2f} | camera x {cx:.2f} y {cy:.2f} z {cz:.2f}")


def need(ok, why):
    if not ok:
        sys.exit("FAILED: " + why)
    print("ok:", why)


rest = at[85][1]
need(abs(rest - 0.5) < 0.05, f"the cube falls and rests at {rest:.2f}")
need(at[175][0] - at[85][0] > 2.5, f"60 frames of D move it right, x {at[85][0]:.2f} to {at[175][0]:.2f}")
need(at[255][2] - at[175][2] > 1.5, f"45 frames of S move it towards you, z {at[175][2]:.2f} to {at[255][2]:.2f}")
top = max(at[f][1] for f in range(260, 321, 10))
need(top > rest + 0.8, f"Space lifts it from {at[255][1]:.2f} to {top:.2f}")
need(abs(at[355][1] - rest) < 0.05, f"it lands again (y {at[355][1]:.2f})")
cx, cy, cz = at[355][3] - at[355][0], at[355][4] - at[355][1], at[355][5] - at[355][2]
need(abs(cx) < 0.3 and 2.0 < cy < 3.5 and 4.5 < cz < 5.5, f"the camera stays behind and above it: {cx:.2f} across, {cy:.2f} up, {cz:.2f} back")
arrow = at[440][0] - at[355][0]
print(f"RIGHT ARROW: 45 frames moved it {arrow:.2f} across" + ("" if arrow > 1.0 else " (the arrow keys do NOT walk it)"))
print("lesson 0d without code: run passed; pictures in", out)
