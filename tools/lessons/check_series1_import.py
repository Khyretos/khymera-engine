#!/usr/bin/env python3
"""Runs the scripts of lessons 2 to 5 as a reader makes them: a Blank project, the files the page's table names copied from Kenney's
unpacked download into assets/textures/ (where Import puts them), scripts/dungeon_game.lua typed from the page's pieces.

    python3 tools/lessons/check_series1_import.py --bin BUILD_BIN [--out DIR] [--tests KHY_TESTS] [--kenney DIR]

BUILD_BIN is a build of batch 48 or newer (it finds imported pictures by their bare name): your own build folder, or a throwaway
copy of a shared build, never the shared one. --kenney is the folder holding the unpacked packs (kenney_scribble-dungeons/,
kenney_scribble-platformer/); by default assets/sprites/kenney_scribble in the main checkout.

The dungeon is the one the 2D panel's Make dungeon makes (the TwoDFixtures test writes twod_project.json: the page's tile picture and
wall tile number, seed 1). tools/check_game runs each view headless with a tape (D held, key 2, J) and takes a picture. It fails when a
table's file is not in the pack's folder, when the typed pieces differ from the page's whole script, when a run reports an error or
a picture is not found, or when a picture is missing.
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
ap.add_argument("--tests", default=str(ROOT / "build-lessons" / "bin" / "tests" / "khy_tests"))
ap.add_argument("--kenney", default="/media/development/Software/khymera-engine/assets/sprites/kenney_scribble")
ap.add_argument("--sound", action="store_true", help="also take the page's \"Add a sound\" step (batch 53 or newer): the coin sound must play")
a = ap.parse_args()
a.bin, a.tests = os.path.abspath(a.bin), os.path.abspath(a.tests)   # check_game changes folder
if "/khymera-engine-builds/" in os.path.realpath(a.bin) + "/" and "/khymera-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="khy-series1-import."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
D, TWO, J = (7, 100), (31, 50), (13, 106)
TAPE = [(30, D, 40), (80, TWO, 2), (100, J, 2)]
# page: (views, the floor tile and the wall tile Make dungeon gets)
PAGES = {"lesson-2-top-down.md": (["top-down"], 1, 7), "lesson-3-isometric.md": (["isometric"], 1, 7),
         "lesson-4-side-scroller.md": (["side-scroller"], 1, 61),
         "lesson-5-scribble-dungeon.md": (["top-down", "isometric", "side-scroller"], 1, 7)}
PACKS = {"Scribble Dungeons": "kenney_scribble-dungeons", "Scribble Platformer": "kenney_scribble-platformer"}


def files_of(page, text):
    """The pictures the page's table says to import, as {name: file in the unpacked download}; the first row's first file is the tile picture."""
    found = {}
    for pack, folder, names in re.findall(r"^\s*\| (Scribble \w+) \| `([^`]+)` \| (.+?) \|$", text, re.M):
        for name in re.findall(r"`([^`]+)`", names):
            source = pathlib.Path(a.kenney) / PACKS[pack] / folder / name
            if not source.is_file():
                sys.exit(f"{page}: the table names {pack} {folder}/{name}, which is not in the download at {source}")
            found[name] = source
    if not found:
        sys.exit(f"{page}: no files table")
    return found


def dungeon(view, sheet, floor, wall):
    fx = tmp / f"fixture-{view}-{wall}"
    if not (fx / "twod_project.json").exists():
        (fx / "assets" / "textures").mkdir(parents=True)
        shutil.copy(sheet, fx / "assets" / "textures" / sheet.name)
        r = subprocess.run([a.tests, "--gtest_filter=TwoDFixtures.*"], capture_output=True, text=True,
                           env=dict(os.environ, KHY_WRITE_FIXTURE_DIR=str(fx), KHY_FIXTURE_VIEW=view,
                                    KHY_FIXTURE_IMAGE=f"assets/textures/{sheet.name}", KHY_FIXTURE_FLOOR=str(floor), KHY_FIXTURE_WALL=str(wall)))
        if not (fx / "twod_project.json").exists():
            sys.exit(f"the TwoDFixtures test did not write the {view} dungeon:\n" + r.stdout[-1500:])
    return fx / "twod_project.json"


for page, (views, floor, wall) in PAGES.items():
    text = (ROOT / "docs" / "manual" / page).read_text()
    typing = text[text.index("## Type the game"):text.index("## Play it")]
    script = "\n\n".join(re.findall(r"```lua\n(.*?)\n```", typing, re.S)) + "\n"
    whole = re.findall(r"```lua\n(.*?)\n```", text[text.index("## The whole script"):], re.S)[0]
    typed, full = [l for l in script.split("\n") if l.strip()], [l for l in whole.split("\n") if l.strip()]
    if typed != full:
        at = next((i for i, (x, y) in enumerate(zip(typed, full)) if x != y), min(len(typed), len(full)))
        sys.exit(f"{page}: the typed pieces differ from the whole script at line {at + 1} of {len(full)}: {typed[at:at + 1]} / {full[at:at + 1]}")
    print(f"{page}: {len(typed)} typed lines match the whole script", flush=True)
    for view in views:
        name = f"{page[:8]}-{view}"
        project = tmp / name
        shutil.copytree(ROOT / "kits" / "blank", project, ignore=shutil.ignore_patterns("kit.json"))
        textures = project / "assets" / "textures"
        textures.mkdir(parents=True)
        files = files_of(page, text)
        for file, source in files.items():
            shutil.copy(source, textures / file)
        shutil.copy(dungeon(view, next(iter(files.values())), floor, wall), project / "twod_project.json")
        run_script = script
        if a.sound:   # the page's step: import handleCoins.ogg, one line on the coin line, the credit; the hero is put on a coin
            for old, new in (("got = got + 1 end", 'got = got + 1; watched_play("assets/sounds/handleCoins.ogg") end'),
                             ("Art: Kenney (kenney.nl), CC0", "Art and sounds: Kenney (kenney.nl), CC0")):
                if old not in run_script:
                    sys.exit(f"{page}: the typed script has no '{old}' for the sound step")
                run_script = run_script.replace(old, new)
            if 'got = got + 1; audio.play("assets/sounds/handleCoins.ogg") end' not in text:
                sys.exit(f"{page}: the page does not show the line the sound step types")
            run_script = ('local function watched_play(f) local v, why = audio.play(f) print("PLAY " .. f .. " " .. (v and "ok" or tostring(why))) end\n' + run_script
                          + """
local checkframe, hero = 0, nil
hook.Add("Tick", "check_sound", function()
  checkframe = checkframe + 1
  if checkframe ~= 105 then return end
  local d = twod.dungeon("dungeon")
  local best
  for i = 1, 8000 do
    local ok, x, y = pcall(twod.position, i)
    if ok then local q = (x - d.start.x) ^ 2 + (y - d.start.y) ^ 2 if not best or q <= best then hero, best = i, q end end
  end
  twod.position(hero, d.coins[1].x, d.coins[1].y)
end)
""")
            (project / "assets" / "sounds").mkdir(parents=True)
            shutil.copy(ROOT / "kits" / "2d_topdown" / "assets" / "sounds" / "kenney" / "handleCoins.ogg", project / "assets" / "sounds" / "handleCoins.ogg")
        (project / "scripts" / "dungeon_game.lua").write_text(run_script)
        lines = ["khy-input-tape 1"]
        for frame, (sc, code), length in TAPE:
            lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
        (project / "keys.tape").write_text("\n".join(lines) + "\n")
        pic = out / f"{name}.png"
        cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(project / "scripts"),
               "--frames", "130", "--replay", str(project / "keys.tape"), "--shots", f"110:{pic}", "--headless", "--seconds", "900"]
        for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
            r = subprocess.run(cmd, env=dict(os.environ, KHY_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
            log = r.stdout + r.stderr
            if "SDL_Init failed" not in log:
                break
        if "with no errors" not in log or "no image '" in log:
            sys.exit(f"{name}: the game did not run clean:\n" + log[-3000:])
        if a.sound and "PLAY assets/sounds/handleCoins.ogg ok" not in log:
            sys.exit(f"{name}: the coin sound did not play: " + str([l for l in log.split("\n") if "PLAY" in l][:4]))
        if not pic.exists() or pic.stat().st_size == 0:
            sys.exit(f"{name}: the picture is missing")
        if a.sound:
            print("  " + next(l.strip() for l in log.split("\n") if "PLAY assets/sounds/handleCoins.ogg ok" in l), flush=True)
        warnings = re.search(r"\((\d+) warning", log)
        print(f"{name}: clean" + (f", {warnings.group(1)} warning(s)" if warnings else ""), flush=True)
        if warnings:
            print(log[log.find("-- warnings"):][:1500])
print("lessons 2 to 5 by the Import route: all ran; pictures in", out)
