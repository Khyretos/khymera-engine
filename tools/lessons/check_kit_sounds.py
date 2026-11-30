#!/usr/bin/env python3
"""Runs every starter kit that has sounds, as New project makes it, and checks that each sound loads and is played.

    python3 tools/lessons/check_kit_sounds.py --bin BUILD_BIN [--tests KHY_TESTS] [--only 2d_side,3d_base]

BUILD_BIN is your own build folder or a throwaway copy of a shared build, never the shared one. A project is made in a temp folder
from kit.json alone (include, from/files, copy, game.json), so a sound the list leaves out is missing, as it would be for a user; the
project holds nothing else of the repository (R7: a kit reads only its own folder). A check script added to the copy asks
audio.sound for every .ogg in assets/sounds/kenney, writes down every audio.play and its answer, and moves the hero to the coins and
the door so those events happen; the keys (walk, jump, weapons, attack, E) come from a frame-locked input tape. It fails when a run
reports an error, a sound does not load, a play is refused, or an expected event's sound was never played.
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
ap.add_argument("--tests", default=str(ROOT / "build-lessons" / "bin" / "tests" / "khy_tests"))
ap.add_argument("--only", default=None)
a = ap.parse_args()
a.bin, a.tests = os.path.abspath(a.bin), os.path.abspath(a.tests)   # check_game changes folder
if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-kitsounds."))
A, D, W, S, E, J, SPACE, ONE, TWO, THREE = (4, 97), (7, 100), (26, 119), (22, 115), (8, 101), (13, 106), (44, 32), (30, 49), (31, 50), (32, 51)
# frames: walk, weapons and attack first; then the check script moves the hero (frame 200 on) and E is pressed at the door
COMMON = [(20, D, 50), (80, TWO, 2), (95, J, 2), (120, ONE, 2), (135, J, 2), (150, SPACE, 3), (170, A, 20)]
KITS = {"2d_base": (COMMON + [(190, THREE, 2)], None), "2d_topdown": (COMMON + [(215, E, 2), (330, E, 2), (197, J, 2)], "top-down"),
        "2d_iso": (COMMON + [(215, E, 2), (330, E, 2), (197, J, 2)], "isometric"), "2d_side": (COMMON + [(215, E, 2), (330, E, 2), (197, J, 2)], "side-scroller"),
        "2d_dungeon": (COMMON + [(215, E, 2), (330, E, 2), (197, J, 2)], "top-down"), "3d_base": ([(40, W, 90), (150, SPACE, 3), (180, W, 60)], None)}
EXPECT = {"2d_base": ["footstep", "click_001", "pluck_001", "knifeSlice", "phaseJump1", "handleCoins", "impactPunch"],
          "2d_topdown": ["footstep", "click_001", "pluck_001", "knifeSlice", "handleCoins", "doorOpen_1", "threeTone1", "impactPunch"],
          "2d_iso": ["footstep", "click_001", "pluck_001", "knifeSlice", "handleCoins", "doorOpen_1", "threeTone1", "impactPunch"],
          "2d_side": ["footstep", "click_001", "pluck_001", "knifeSlice", "phaseJump1", "handleCoins", "doorOpen_1", "threeTone1", "impactPunch"],
          "2d_dungeon": ["footstep", "click_001", "pluck_001", "knifeSlice", "handleCoins", "doorOpen_1", "threeTone1", "impactPunch"],
          "3d_base": ["footstep", "phaseJump1"]}
# put at the top of each copied script that plays a sound, with its audio.play calls renamed to watched_play (engine tables are read-only)
WRAP = '''local function watched_play(file, opts) local v, why = audio.play(file, opts) print("PLAY " .. tostring(file) .. " " .. (v and "ok" or ("refused: " .. tostring(why)))) return v, why end
'''
WATCH = '''for _, f in ipairs { %s } do
  local id, why = audio.sound(f)
  print("LOAD " .. f .. " " .. (id and "ok" or ("failed: " .. tostring(why))))
end
'''
MOVE = '''local frame, hero, route, enemy = 0, nil, {}, nil
hook.Add("Tick", "zz.move", function()
  frame = frame + 1
  if frame < 195 then return end
  local d = twod.dungeon and twod.dungeon("dungeon")
  if not hero then
    local best
    for i = 1, 8000 do
      local ok, x, y = pcall(twod.position, i)
      if ok and d then
        local q = (x - d.start.x) ^ 2 + (y - d.start.y) ^ 2
        if not best or q <= best then hero, best = i, q end
      elseif ok and not d and not hero then hero = i end
    end
    if d then
      route = { [195] = d.enemies[1] + Vec(0.8, 0), [202] = d.exit }   -- the hit first (the last walk was A: the sword faces left), before the win stops attacks
      for n, c in ipairs(d.coins) do route[225 + n * 15] = c end
      route[320] = d.exit
    else
      route = { [200] = Vec(9, 2.2), [230] = Vec(12.8, 2) }
    end
  end
  local p = route[frame]
  if p and hero then twod.position(hero, p.x, p.y); twod.velocity(hero, 0, 0) end
end)
'''


def make(kit):
    about = json.loads((ROOT / "kits" / kit / "kit.json").read_text())
    p = tmp / kit
    p.mkdir()

    def copy(src, rel):
        to = p / rel
        to.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(src, to)

    for f in about.get("include", []):
        copy(ROOT / "kits" / kit / f, f)
    for f in about.get("files", []):
        copy(ROOT / about["from"] / f, f)
    for f in about.get("copy", []):
        for base in (ROOT, pathlib.Path(a.bin) / "runtime"):
            if (base / f).is_file():
                copy(base / f, f)
                break
    shutil.copy(ROOT / "kits" / kit / "game.json", p / "game.json")
    return p


failed = []
for kit, (tape, view) in KITS.items():
    if a.only and kit not in a.only.split(","):
        continue
    p = make(kit)
    sounds = sorted(str(f.relative_to(p)) for f in (p / "assets" / "sounds" / "kenney").glob("*.ogg"))
    if view:
        fx = tmp / f"fx-{kit}"
        sheet = next((p / "assets" / "kenney").glob("*.png"))
        (fx / "assets" / "kenney").mkdir(parents=True)
        shutil.copy(sheet, fx / "assets" / "kenney" / sheet.name)
        subprocess.run([a.tests, "--gtest_filter=TwoDFixtures.*"], capture_output=True, text=True,
                       env=dict(os.environ, KHY_WRITE_FIXTURE_DIR=str(fx), KHY_FIXTURE_VIEW=view, KHY_FIXTURE_IMAGE=f"assets/kenney/{sheet.name}",
                                KHY_FIXTURE_FLOOR="2" if sheet.name == "tiles.png" else "1", KHY_FIXTURE_WALL="1" if sheet.name == "tiles.png" else "7"))
        shutil.copy(fx / "twod_project.json", p / "twod_project.json")
    for script in (p / "scripts").glob("*.lua"):
        body = script.read_text()
        if "audio.play(" in body:
            script.write_text(WRAP + body.replace("audio.play(", "watched_play("))
    (p / "scripts" / "zz_watch.lua").write_text(WATCH % ", ".join(json.dumps(s) for s in sounds))
    if kit != "3d_base":
        (p / "scripts" / "zz_move.lua").write_text(MOVE)
    lines = ["khy-input-tape 1"]
    for frame, (sc, code), length in tape:
        lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
    (p / "keys.tape").write_text("\n".join(lines) + "\n")
    cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(p / "scripts"), "--frames", "420",
           "--replay", str(p / "keys.tape"), "--headless", "--seconds", "900"]
    for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
        r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(p)), capture_output=True, text=True, timeout=1200)
        log = r.stdout + r.stderr
        if "SDL_Init failed" not in log:
            break
    loads = re.findall(r"LOAD (\S+) (.+)", log)
    plays = re.findall(r"PLAY (\S+) (.+)", log)
    bad_load = [x for x in loads if x[1].strip() != "ok"]
    bad_play = [x for x in plays if x[1].strip() != "ok"]
    never = [e for e in EXPECT[kit] if not any(e in f for f, _ in plays)]
    count = {}
    for f, _ in plays:
        count[pathlib.Path(f).stem] = count.get(pathlib.Path(f).stem, 0) + 1
    errors = "with no errors" not in log
    size = sum((p / s).stat().st_size for s in sounds)
    print(f"{kit}: {len(loads) - len(bad_load)}/{len(sounds)} sounds load ({size / 1024:.0f} KB); played {count}; "
          f"{'ERRORS' if errors else 'no errors'}" + (f"; refused {bad_play[:3]}" if bad_play else "") + (f"; never played {never}" if never else ""), flush=True)
    warn = log[log.find("-- warnings"):][:900] if "-- warnings" in log else ""
    print(warn, flush=True)
    if errors or bad_load or bad_play or never or len(loads) != len(sounds):
        failed.append(kit)
        print(log[-3000:])
print("kit sounds: " + (f"FAILED {failed}" if failed else "all kits ran, every sound loads and is played"), "; projects in", tmp)
sys.exit(1 if failed else 0)
