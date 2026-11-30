#!/usr/bin/env python3
"""Runs the scripts of docs/manual/lesson-0f-enemy-that-chases-you.md (on top of lessons 0d and 0e) with recorded key presses.

    python3 tools/lessons/check_chase.py [--bin BUILD_BIN] [--out DIR]

BUILD_BIN is your own build folder, or a throwaway copy of a shared build: never the shared one itself. It needs a build with
physics.setPosition.

Every file is built the way the reader builds it: the cube's script of lesson 0d, the coin's, goal's and main.lua lines of lesson 0e,
then this page's lines put where the page puts them. The scene (floor, cube, coins, goal and enemy at the pages' positions) is placed
by script lines from prefab files like the ones + Add writes (tools/lessons/goal_score/ and chase/). Runs, each on a frame-locked
input tape (docs/TEST_HARNESS.md):

  caught   the cube stands still: the enemy reaches it, the cube is back at the start, the enemy back home, the counter 0
  round    two coins taken, then caught: the counter goes back to 0, the coins are back and one counts again
  bait     the enemy rolls through two coins on its way: they are not counted; with lesson 0e's coin script they are (so the change is needed)
  flies    jumping as the enemy comes: with the page's script it stays on the floor, with the page's mistake it leaves the floor and hangs there
"""
import argparse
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
a.bin = os.path.abspath(a.bin)
if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")

PAGE = "lesson-0f-enemy-that-chases-you.md"


def blocks_of(name):
    return re.findall(r"```lua\n(.*?)\n```", (ROOT / "docs" / "manual" / name).read_text(), re.S)


keys, player_update = blocks_of("lesson-0d-make-the-cube-a-player.md")[:2]
coin_top, coin_update, goal_update, main_0e = blocks_of("lesson-0e-goal-and-score.md")[:4]
cube_says, cube_top, enemy_top, enemy_update, coin_player, coin_new, goal_player, goal_new, main_new, mistake = blocks_of(PAGE)[:10]
# the file Add component > Script writes, read from the editor's own source so it can not drift
src = (ROOT / "engine" / "src" / "modules" / "EditorAddUi.cpp").read_text()
chunk = src[src.index('out << "-- " << next.name'):]
chunk = chunk[:chunk.index("}\n")]


def component_script(prefab, after_copy, in_update):
    starter = "".join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', chunk.replace("<< next.name <<", f'<< "{prefab}" <<'))).encode().decode("unicode_escape")
    lines = starter.rstrip("\n").split("\n")
    if after_copy:
        at = next(i for i, l in enumerate(lines) if l.startswith("-- copy is")) + 1
        lines[at:at] = after_copy.split("\n")
    at = next(i for i, l in enumerate(lines) if l.strip().startswith("update = function(copy, dt)")) + 1
    lines[at:at] = in_update.split("\n")
    return "\n".join(lines) + "\n"


def after_line(text, starts, block, what):
    lines = text.split("\n")
    at = next((i for i, l in enumerate(lines) if l.strip().startswith(starts)), None)
    if at is None:
        sys.exit(f"{PAGE}: no line starting '{starts}' to type {what} after")
    lines[at + 1:at + 1] = block.split("\n")
    return "\n".join(lines)


# the cube: lesson 0d's keys and update, then this page's two pieces where it says
cube_lua = component_script("cube", after_line(keys, 'input.define("go.near"', cube_top, "step 5"),
                            after_line(player_update, "local here = physics.position(body)", cube_says, "step 4"))
enemy_lua = component_script("sphere2", enemy_top, enemy_update)
coin_lua = component_script("sphere", after_line(coin_top, "end)", coin_player, "step 8"), coin_new)
coin_0e = component_script("sphere", after_line(coin_top, "end)", coin_player, "step 8"), coin_update)
goal_lua = component_script("cylinder", goal_player, goal_new)
VEL = "physics.setVelocity(body, Vec(roll.x, physics.velocity(body).y, roll.z))"
if VEL not in enemy_lua:
    sys.exit(f"{PAGE}: the enemy's script no longer has the line its mistake changes: {VEL}")
mistaken = enemy_lua.replace("        " + VEL, mistake)
COINS = [(2, 0), (4, 0), (4, -2), (4, -4), (2, -4)]  # lesson 0e's positions
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-lesson0f."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
RIGHT, SPACE = (79, 1073741903), (44, 32)


def run(name, tape, frames, enemy=enemy_lua, coin=coin_lua, enemy_at=(-4, 2), shots=""):
    project = tmp / name
    shutil.copytree(ROOT / "kits" / "blank", project, ignore=shutil.ignore_patterns("kit.json"))
    for fixture in ("cube_player", "goal_score", "chase"):
        shutil.copytree(ROOT / "tools" / "lessons" / fixture, project, dirs_exist_ok=True)
    scripts = project / "scripts"
    for file, text in (("cube.lua", cube_lua), ("sphere.lua", coin), ("cylinder.lua", goal_lua), ("sphere2.lua", enemy)):
        (scripts / file).write_text(text)
    spawns = "\n".join(f'prefab.spawn("sphere", {{ pos = Vec({x}, 0.2, {z}), scale = 0.6 }})' for x, z in COINS)
    (scripts / "main.lua").write_text((scripts / "main.lua").read_text() + "\n\n" + main_0e + "\n\n" + main_new + f"""

-- the check's own lines: the scene, and what it reads
prefab.spawn("plane", {{ pos = Vec(0, 0, 0) }})
local the_cube = prefab.spawn("cube", {{ pos = Vec(0, 0, 0) }})
{spawns}
prefab.spawn("cylinder", {{ pos = Vec(-1, 0, -4) }})
local the_enemy = prefab.spawn("sphere2", {{ pos = Vec({enemy_at[0]}, 0, {enemy_at[1]}), scale = 0.8 }})
local frame, last, caught_at = 0, nil, nil
local function place(copy)
  local body = prefab.body(copy)
  return body and physics.position(body)
end
hook.Add("Tick", "check_0f", function()
  frame = frame + 1
  if coins ~= last then
    print(string.format("COINS %d %d", frame, coins))
    last = coins
  end
  local c, e = place(the_cube), place(the_enemy)
  if c and e then
    if frame % 5 == 0 then print(string.format("AT %d %.2f %.2f %.2f %.2f %.2f %.2f", frame, c.x, c.y, c.z, e.x, e.y, e.z)) end
    if caught_at and frame == caught_at + 2 then print(string.format("BACK %d %.2f %.2f %.2f %.2f %.2f %.2f", frame, c.x, c.y, c.z, e.x, e.y, e.z)) end
  end
end)
hook.Add("Caught", "check_0f_caught", function()
  caught_at = frame
  print(string.format("CAUGHT %d", frame))
end)
""")
    lines = ["khy-input-tape 1"]
    for frame, (sc, code), length in tape:
        lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
    (project / "keys.tape").write_text("\n".join(lines) + "\n")
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(scripts),
           "--frames", str(frames), "--replay", str(project / "keys.tape"), "--headless", "--seconds", "900",
           "--log", str(project / "game.log")]   # the whole log: the report prints only its last lines
    if shots:
        cmd += ["--shots", shots]
    for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
        log = r.stdout + r.stderr
        if "SDL_Init failed" not in log:
            break
    if "with no errors" not in log:
        sys.exit(f"{name}: the game did not run clean:\n" + log[-3000:])
    log = (project / "game.log").read_text(errors="replace")
    got = {"coins": [(int(f), int(n)) for f, n in re.findall(r"COINS (\d+) (\d+)", log)],
           "caught": [int(f) for f in re.findall(r"CAUGHT (\d+)", log)],
           "at": [(int(m[0]), *map(float, m[1:])) for m in re.findall(r"AT (\d+)" + r" (-?[\d.]+)" * 6, log)],
           "back": [(int(m[0]), *map(float, m[1:])) for m in re.findall(r"BACK (\d+)" + r" (-?[\d.]+)" * 6, log)]}
    print(name, "coins (frame, count):", got["coins"][:12])
    print(name, "caught at frames:", got["caught"][:6])
    if got["at"]:
        print(name, "enemy height: highest", max(row[5] for row in got["at"]))
    return got


def need(ok, why):
    if not ok:
        sys.exit("FAILED: " + why)
    print("ok:", why)


g = run("caught", [], 300, shots=f"60:{out / 'chase.png'}")
need(bool(g["caught"]), f"the enemy reaches a cube that stands still (frame {g['caught'][:1]})")
b = g["back"][0]
need(abs(b[1]) < 0.2 and abs(b[2] - 0.5) < 0.2 and abs(b[3]) < 0.2, f"the cube is back at the start: {b[1:4]}")
need(abs(b[4] + 4) < 0.3 and abs(b[6] - 2) < 0.3, f"the enemy is back home: {b[4:7]}")

g = run("round", [(40, RIGHT, 60), (420, RIGHT, 45)], 520, shots=f"110:{out / 'two-coins.png'}")
counts = [n for _, n in g["coins"]]
need(counts[:3] == [0, 1, 2] and bool(g["caught"]), f"two coins, then caught: {counts[:6]}, caught {g['caught'][:2]}")
after = [n for f, n in g["coins"] if f >= g["caught"][0]]
need(bool(after) and after[0] == 0, f"caught puts the counter back to 0: {after}")
need(1 in after[1:], f"a coin that came back counts again: {after}")
shot = g["caught"][0] + 3

g = run("round-picture", [(40, RIGHT, 60)], shot + 5, shots=f"{shot}:{out / 'caught.png'}")
need(bool(g["caught"]), "the picture run is caught too")

g = run("bait", [], 330, enemy_at=(4.8, 0))
need([n for _, n in g["coins"]] == [0] and bool(g["caught"]), f"the enemy rolls through two coins and none counts: {g['coins']}")
g = run("bait-0e", [], 330, coin=coin_0e, enemy_at=(4.8, 0))
need(max(n for _, n in g["coins"]) > 0, f"with lesson 0e's coin line the enemy would collect coins: {g['coins']}")

JUMPS = [(f, SPACE, 3) for f in range(60, 260, 45)]
g = run("flies-not", JUMPS, 240)
need(max(row[5] for row in g["at"]) < 0.7, f"jumping, the page's enemy stays on the floor (highest {max(row[5] for row in g['at'])})")
g = run("flies", JUMPS, 240, enemy=mistaken, shots=f"118:{out / 'mistake-flies.png'}")
high = max(row[5] for row in g["at"])
need(high > 0.65, f"with the mistake the enemy leaves the floor after the cube (middle {high} m high, on the floor 0.4)")
hanging = [row for row in g["at"] if row[2] < 0.52 and row[5] > 0.5]
need(bool(hanging), f"and it stays in the air after the cube has landed: {hanging[:2]}")
print("lesson 0f: all runs passed; pictures in", out)
