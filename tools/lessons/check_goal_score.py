#!/usr/bin/env python3
"""Runs the scripts of docs/manual/lesson-0e-goal-and-score.md (coins, counter, goal) with recorded key presses and checks the score.

    python3 tools/lessons/check_goal_score.py [--bin BUILD_BIN] [--out DIR]

BUILD_BIN is your own build folder, or a throwaway copy of a shared build: never the shared one itself.

Every file is built the way the reader builds it: a new Blank project's main.lua with the page's lines at its end, the player of
Lesson 0d from that page, and the coin's and goal's scripts from the editor's own starter file plus the page's lines. The scene
(floor, cube, five coins, goal at the page's positions) is placed by script lines from prefab files like the ones + Add writes
(tools/lessons/goal_score/). Runs, each on a frame-locked input tape (docs/TEST_HARNESS.md):

  play     Right, Up, Left along the coins to the goal: 1..5 coins, the goal with 5; R puts it back to 0; one coin taken again
  skip     straight to the goal without a coin: no win
  mistake  the page's deliberate mistake (the coin is never written down as taken): the counter runs far past 5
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
if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")


def blocks_of(name):
    return re.findall(r"```lua\n(.*?)\n```", (ROOT / "docs" / "manual" / name).read_text(), re.S)


player = blocks_of("lesson-0d-make-the-cube-a-player.md")
coin_top, coin_update, goal_update, main_lines = blocks_of("lesson-0e-goal-and-score.md")[:4]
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


cube_lua = component_script("cube", player[0], player[1])
coin_lua = component_script("sphere", coin_top, coin_update)
goal_lua = component_script("cylinder", "", goal_update)
TAKEN = "            taken[copy] = true\n"
if TAKEN not in coin_lua:
    sys.exit("the page's coin script no longer has the line its mistake deletes: " + TAKEN.strip())
COINS = [(2, 0), (4, 0), (4, -2), (4, -4), (2, -4)]  # x, z as the page types them (y 0.2, scale 0.6)
page = (ROOT / "docs" / "manual" / "lesson-0e-goal-and-score.md").read_text()
for x, z in COINS[1:]:
    if f"`{x}`, `0.2`, `{z}`" not in page:
        sys.exit(f"the page no longer places a coin at {x}, 0.2, {z}")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-lesson0e."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
RIGHT, UP, LEFT, R = (79, 1073741903), (82, 1073741906), (80, 1073741904), (21, 114)


def run(name, coin, tape, frames, shots=""):
    project = tmp / name
    shutil.copytree(ROOT / "kits" / "blank", project, ignore=shutil.ignore_patterns("kit.json"))
    shutil.copytree(ROOT / "tools" / "lessons" / "cube_player", project, dirs_exist_ok=True)
    shutil.copytree(ROOT / "tools" / "lessons" / "goal_score", project, dirs_exist_ok=True)
    scripts = project / "scripts"
    (scripts / "cube.lua").write_text(cube_lua)
    (scripts / "sphere.lua").write_text(coin)
    (scripts / "cylinder.lua").write_text(goal_lua)
    spawns = "\n".join(f'prefab.spawn("sphere", {{ pos = Vec({x}, 0.2, {z}), scale = 0.6 }})' for x, z in COINS)
    (scripts / "main.lua").write_text((scripts / "main.lua").read_text() + "\n\n" + main_lines + f"""

-- the check's own lines: the scene, and what it reads
prefab.spawn("plane", {{ pos = Vec(0, 0, 0) }})
local player = prefab.spawn("cube", {{ pos = Vec(0, 3, 0) }})
{spawns}
prefab.spawn("cylinder", {{ pos = Vec(-1, 0, -4) }})
local frame, last, at_goal = 0, nil, false
hook.Add("Tick", "check_0e", function()
  frame = frame + 1
  if coins ~= last then
    print(string.format("COINS %d %d", frame, coins))
    last = coins
    if coins == 0 then at_goal = false end
  end
  local body = prefab.body(player)
  if body and frame % 40 == 0 then
    local p = physics.position(body)
    print(string.format("AT %d %.2f %.2f %.2f", frame, p.x, p.y, p.z))
  end
end)
hook.Add("AtGoal", "check_0e_goal", function()
  if not at_goal then
    at_goal = true
    print(string.format("GOAL %d %d", frame, coins))
  end
end)
""")
    lines = ["khy-input-tape 1"]
    for frame, (sc, code), length in tape:
        lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
    (project / "keys.tape").write_text("\n".join(lines) + "\n")
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(scripts),
           "--frames", str(frames), "--replay", str(project / "keys.tape"), "--headless", "--seconds", "900"]
    if shots:
        cmd += ["--shots", shots]
    for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
        text = r.stdout + r.stderr
        if "SDL_Init failed" not in text:
            break
    if "with no errors" not in text:
        sys.exit(f"{name}: the game did not run clean:\n" + text[-3000:])
    coins = [(int(f), int(n)) for f, n in re.findall(r"COINS (\d+) (\d+)", text)]
    goals = [(int(f), int(n)) for f, n in re.findall(r"GOAL (\d+) (\d+)", text)]
    where = " | ".join(f"{f}: x {x} y {y} z {z}" for f, x, y, z in re.findall(r"AT (\d+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", text))
    print(name, "coins (frame, count):", coins if len(coins) < 14 else coins[:7] + ["..."] + coins[-4:])
    print(name, "goal (frame, coins then):", goals)
    print(name, "cube:", where)
    return coins, goals


def need(ok, why):
    if not ok:
        sys.exit("FAILED: " + why)
    print("ok:", why)


ROUTE = [(90, RIGHT, 60), (170, UP, 60), (250, LEFT, 75)]
coins, goals = run("play", coin_lua, ROUTE + [(400, R, 3), (430, RIGHT, 45)], 520,
                   f"145:{out / 'play-two-coins.png'},370:{out / 'play-win.png'},425:{out / 'play-new-round.png'}")
counts = [n for _, n in coins]
need(counts[:6] == [0, 1, 2, 3, 4, 5], f"driving the route counts each coin once: {counts[:6]}")
need(bool(goals) and goals[0][1] == 5 and goals[0][0] < 400, f"the goal is reached with all 5 coins (frame {goals[0][0] if goals else None})")
need(counts[6:7] == [0], f"R puts the counter back to 0: {counts[6:]}")
need(counts[7:] == [1], f"a coin that came back is taken again, once: {counts[7:]}")
coins, goals = run("skip", coin_lua, [(90, UP, 60), (170, LEFT, 15)], 260)
need([n for _, n in coins] == [0] and bool(goals) and goals[0][1] == 0, f"straight to the goal: reached with 0 coins, so no win: {goals}")
coins, goals = run("mistake", coin_lua.replace(TAKEN, ""), ROUTE, 400, f"145:{out / 'mistake-counting.png'}")
need(max(n for _, n in coins) > 15, f"with the mistake the counter runs far past 5: {max(n for _, n in coins)}")
print("lesson 0e: all runs passed; pictures in", out)
