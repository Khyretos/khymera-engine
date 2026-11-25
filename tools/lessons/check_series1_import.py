#!/usr/bin/env python3
"""Runs the scripts of lessons 2, 3 and 5 as a reader makes them by the Import route: a Blank project, Kenney's pictures in
assets/textures/ (where Import puts them), scripts/dungeon_game.lua typed from the page's pieces.

    python3 tools/lessons/check_series1_import.py --bin BUILD_BIN [--out DIR] [--tests KKE_TESTS]

BUILD_BIN is a build of batch 48 or newer (it finds imported pictures by their bare name): your own build folder, or a throwaway
copy of a shared build, never the shared one.

The pictures come from the 2D kits (the same files as Kenney's download, under the download's names). The dungeon is the one the
2D panel's Make dungeon makes (the TwoDFixtures test writes twod_project.json: floor tile 1, wall tile 7, seed 1). tools/check_game
runs each view headless with a tape (D held, key 2, J) and takes a picture. It fails when the typed pieces differ from the page's
whole script, when a run reports an error or a picture is not found, or when a picture is missing.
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
ap.add_argument("--tests", default=str(ROOT / "build-lessons" / "bin" / "tests" / "kke_tests"))
a = ap.parse_args()
if "/kk-engine-builds/" in os.path.realpath(a.bin) + "/" and "/kk-engine-builds/tmp/" not in os.path.realpath(a.bin) + "/":
    sys.exit("refusing to run from the shared builds folder: the game writes into it. Copy the build to a throwaway folder first.")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="kke-series1-import."))
out = pathlib.Path(a.out) if a.out else tmp / "pictures"
out.mkdir(parents=True, exist_ok=True)
D, TWO, J = (7, 100), (31, 50), (13, 106)
TAPE = [(30, D, 40), (80, TWO, 2), (100, J, 2)]
PAGES = {"lesson-2-top-down.md": ["top-down"], "lesson-3-isometric.md": ["isometric"],
         "lesson-5-scribble-dungeon.md": ["top-down", "isometric", "side-scroller"]}


def pictures_of(script):
    """The picture files the script asks for, each found in a 2D kit (item_spear.png is the side kit's)."""
    found = {}
    for name in re.findall(r'"([A-Za-z_]+\.png)"', script):
        hits = sorted((ROOT / "kits").glob(f"2d_*/scripts/kenney/{name}"))
        if not hits:
            sys.exit(f"no 2D kit holds the picture the script asks for: {name}")
        found[name] = hits[0]
    found["tilesheet.png"] = ROOT / "kits" / "2d_dungeon" / "assets" / "kenney" / "tilesheet.png"
    return found


def dungeon(view):
    fx = tmp / f"fixture-{view}"
    if not (fx / "twod_project.json").exists():
        (fx / "assets" / "textures").mkdir(parents=True)
        shutil.copy(ROOT / "kits" / "2d_dungeon" / "assets" / "kenney" / "tilesheet.png", fx / "assets" / "textures" / "tilesheet.png")
        r = subprocess.run([a.tests, "--gtest_filter=TwoDFixtures.*"], capture_output=True, text=True,
                           env=dict(os.environ, KKE_WRITE_FIXTURE_DIR=str(fx), KKE_FIXTURE_VIEW=view,
                                    KKE_FIXTURE_IMAGE="assets/textures/tilesheet.png", KKE_FIXTURE_FLOOR="1", KKE_FIXTURE_WALL="7"))
        if not (fx / "twod_project.json").exists():
            sys.exit(f"the TwoDFixtures test did not write the {view} dungeon:\n" + r.stdout[-1500:])
    return fx / "twod_project.json"


for page, views in PAGES.items():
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
        for file, source in pictures_of(script).items():
            shutil.copy(source, textures / file)
        shutil.copy(dungeon(view), project / "twod_project.json")
        (project / "scripts" / "dungeon_game.lua").write_text(script)
        lines = ["kke-input-tape 1"]
        for frame, (sc, code), length in TAPE:
            lines += [f"{frame} keydown {sc} {code} 0 0", f"{frame + length} keyup {sc} {code} 0 0"]
        (project / "keys.tape").write_text("\n".join(lines) + "\n")
        pic = out / f"{name}.png"
        cmd = [sys.executable, str(ROOT / "tools" / "check_game"), "starter_game", "--bin", a.bin, "--scripts", str(project / "scripts"),
               "--frames", "130", "--replay", str(project / "keys.tape"), "--shots", f"110:{pic}", "--headless", "--seconds", "900"]
        for _ in range(3):  # another test may have taken the virtual display this one picked a moment before
            r = subprocess.run(cmd, env=dict(os.environ, KKE_PROJECT_DIR=str(project)), capture_output=True, text=True, timeout=1200)
            log = r.stdout + r.stderr
            if "SDL_Init failed" not in log:
                break
        if "with no errors" not in log or "no image '" in log:
            sys.exit(f"{name}: the game did not run clean:\n" + log[-3000:])
        if not pic.exists() or pic.stat().st_size == 0:
            sys.exit(f"{name}: the picture is missing")
        warnings = re.search(r"\((\d+) warning", log)
        print(f"{name}: clean" + (f", {warnings.group(1)} warning(s)" if warnings else ""), flush=True)
        if warnings:
            print(log[log.find("-- warnings"):][:1500])
print("lessons 2, 3 and 5 by the Import route: all ran; pictures in", out)
