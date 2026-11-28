#!/usr/bin/env python3
"""Runs every cookbook recipe in a real game, headless (docs/cookbook/).

Each Lua recipe in docs/cookbook/recipes/ (a file, or a folder of files
that go together) is copied next to the starter game's level into a
scripts folder of its own, and the game runs it for a few seconds. Any
script error fails the run. With --shots, a screenshot of each is saved to
docs/cookbook/media/ as it plays. The cookbook game's cameras are captured
the same way, one per camera type.

Needs a display (CI: Xvfb on :99) and a built build/bin. Usage:

    tools/docs_site/run_recipes.py [--bin build/bin] [--shots] [only ...]

Recipes that only run elsewhere are listed in SPECIAL below: play/ runs in
kke_tests (tests/test_cookbook.cpp) against a fake play world.
"""

import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
RECIPES = ROOT / "docs" / "cookbook" / "recipes"
MEDIA = ROOT / "docs" / "cookbook" / "media"
LEVEL = ROOT / "games" / "template" / "scripts" / "game.lua"
COOKBOOK_LEVEL = ROOT / "games" / "cookbook" / "scripts" / "level.lua"
# Engine checks that need a real game: each script prints its line when it holds.
CHECKS = {ROOT / "tools" / "docs_site" / "checks" / "load_order.lua": "load-order ok"}

# Each recipe runs in the starter game, the game the recipes are written
# for. With --shots it runs in the cookbook game instead (the same level,
# plus a few pillars, with its mannequins off), where view.path can hold
# the camera still for the picture: above and behind where the player
# starts, unless "camera" gives (position, target). "skip": runs
# elsewhere. "shot": seconds before the screenshot.
#
# Played input, so the parts of a recipe that wait for the player run too:
# "tape" is input-tape lines (docs/TEST_HARNESS.md, "frame kind fields"),
# "probe" a Lua script run beside the recipe that prints what happened,
# "expect" regular expressions its output must match, and "frames" how
# long the run is (the game quits by itself, at a fixed 1/60 s a frame;
# its screenshot is the engine's own, KKE_SHOTS, at "shot" seconds).
# "game": the game it runs in instead of the starter game (its own scripts
# go along, and its own camera takes the picture).
# Scancodes: W 26, B 5, E 8, F 9, G 10, H 11, J 13, K 14, M 16, N 17, O 18, P 19, T 23, U 24, L 15, Space 44,
# Up 82, Right 79, Left Shift 225 (its key code is 1073742049).
def keypress(frame, scancode, key, hold=6):
    return [f"{frame} keydown {scancode} {key} 0 0", f"{frame + hold} keyup {scancode} {key} 0 0"]


SPECIAL = {
    "play": {"skip": "runs in kke_tests (Cookbook.*)"},
    "maze.lua": {"camera": ("-2 14 22", "-10 0 12"), "shot": 4},
    "bullets.lua": {"camera": ("4.5 7.5 4.5", "-0.2 0.4 -4.6"), "shot": 9},
    "terrain.lua": {"camera": ("-3 10 -2", "10 0 12"), "shot": 4},
    "valley.lua": {"camera": ("-26 24 -30", "30 2 50"), "shot": 3},
    "astar.lua": {"camera": ("0 17 14", "0 0 5.5"), "shot": 6},
    "flocking.lua": {"camera": ("0 18 16", "0 0 2"), "shot": 8},
    "ik_arm.lua": {"camera": ("2.4 2.4 2.6", "0 1.7 0.3"), "shot": 5},
    "patrol.lua": {"camera": ("0 7 11", "0 0 0.5")},
    "net_scores": {"skip_shot": "nothing to see until someone presses J"},
    "throw.lua": {"skip_shot": "nothing to see until someone throws"},
    "prompts.lua": {"skip_shot": "media/prompts.jpg is six prompt styles side by side (KKE_PROMPT_STYLE)"},
    "glass.lua": {"skip_shot": "needs a FEMFX build"},
    "caterpillar.lua": {"shot": 6},
    "rain.lua": {"shot": 6},
    "pyramid.lua": {"shot": 3},
    "bounce.lua": {"shot": 3},
    "round.lua": {"shot": 3},
    "launch_pad.lua": {"shot": 6.3},
    "walls.lua": {"camera": ("0 4.5 7.5", "0 0.6 0"), "shot": 2},
    # Played input (see keypress above). 5: a click captures the mouse.
    "pond.lua": {"frames": 300, "probe": "timer.Simple(4.5, function()\n"
                 "  local hit = physics.raycast(Vec(9.2, 5, 10), Vec(0, -1, 0), 10)\n"
                 "  print(string.format('probe: crate top %.2f, water %.2f', hit and hit.pos.y or -1, water.height(9.2, 10) or -1))\n"
                 "end)\n",
                 "expect": [r"probe: crate top (1\.[0-9]+|0\.(8|9)[0-9]), water (0\.[6-9]|1\.[01])"]},
    "moods.lua": {"frames": 260, "tape": keypress(30, 17, 110) + keypress(120, 17, 110) + keypress(200, 17, 110),
                  "expect": [r"Mood: (\w+)[\s\S]*Mood: (?!\1)(\w+)[\s\S]*Mood: (?!\2)\w+"]},
    "decals.lua": {"frames": 260, "tape": ["5 mousedown 1 1 640 360", "6 mouseup 1 1 640 360",
                                           "20 keydown 26 119 0 0", "150 keyup 26 119 0 0"] + keypress(170, 8, 101),
                   "probe": "timer.Simple(4, function() print('probe: decals ' .. decal.count()) end)\n",
                   "expect": [r"probe: decals ([3-9]|[1-9][0-9])"]},
    "window_light.lua": {"expect": ["The hut is lit through its window"]},
    "endless_field.lua": {"frames": 420, "tape": ["5 mousedown 1 1 640 360", "6 mouseup 1 1 640 360",
                                                  "20 keydown 26 119 0 0", "400 keyup 26 119 0 0"],
                          "probe": "local first\ntimer.Simple(1, function() first = table.concat(world.loaded(), ',') end)\n"
                                   "timer.Simple(6.5, function() local now = table.concat(world.loaded(), ',') "
                                   "local p = player.position() print(string.format('probe: %d cells, changed %s, %d bodies, player at %.1f %.1f %.1f', #world.loaded(), tostring(now ~= first), physics.count(), p.x, p.y, p.z)) end)\n",
                          "expect": [r"cells loaded, \d+ loading, ready true", r"probe: \d+ cells, changed true"]},
    "languages.lua": {"frames": 200, "tape": keypress(30, 15, 108) + keypress(90, 15, 108) + keypress(150, 15, 108),
                      "expect": [r"7 languages: ar, de, en, es, fr, he, nl", r"Español \(es\): Jugar, En pausa, 1\.234\.567,89",
                                 r"\(he, right to left\)"]},
    "talking_head.lua": {"frames": 260, "tape": keypress(200, 9, 102),
                         "expect": [r"Her face can do: \w+", r"Mira \(happy\): Hello", r"Mira \(sad\): The bridge"]},
    "scenes.lua": {"frames": 240, "tape": keypress(150, 10, 103),
                   "expect": [r"3 scenes: farm, forest_trail, town_block", r"farm is in: \d+ model", r"forest_trail is in: \d+ model"]},
    "market.lua": {"frames": 720,
                   "expect": [r"Navmesh: \d+ polygons", r"30 shoppers", r"A cart parks in the middle", r"([1-9]\d*) visits to a stall so far"]},
    "sentry.lua": {"frames": 560, "tape": keypress(500, 5, 98),
                   "probe": "timer.Simple(3, function() local g = crowd.position(crowd.list()[1]) player.teleport(g + Vec(2, 0, 0)) end)\n"
                            "timer.Simple(5.5, function() player.teleport(Vec(-16, 0, 16)) end)\n",
                   "expect": [r"Guard: Hey, you!", r"Guard: Lost them", r"go after them"]},
    "villagers.lua": {"frames": 300, "tape": keypress(180, 11, 104) + keypress(240, 13, 106),
                      "expect": [r"6 villagers", r"Villager \d+: \w+", r"Villager \d+ heard something", r"Villager \d+ follows you"]},
    "saves.lua": {"frames": 240, "tape": keypress(60, 14, 107) + keypress(150, 24, 117),
                  "probe": "timer.Simple(1.5, function() player.teleport(Vec(6, 1, 6)) end)\n"
                           "timer.Simple(3.5, function() local p = player.position() print(string.format('probe: at %.1f %.1f', p.x, p.z)) end)\n",
                  "expect": [r"An old save, brought up to date: 7 coins", r"Saved: \d+ coins, at", r"Loaded \"The starter level\" \(\d+ s played\)",
                             r"Slot slot 1: The starter level"]},
    "rules.lua": {"frames": 220, "tape": ["70 keydown 26 119 0 0", "70 keydown 225 1073742049 0 0",
                                         "200 keyup 225 1073742049 0 0", "200 keyup 26 119 0 0"],
                  "probe": "timer.Simple(1, function() player.teleport(Vec(0, 1, 10)) end)\n",
                  "expect": [r"Sprinting in the hall would be against the rules: walk in the hall", r"Broken: walk in the hall"]},
    "accessibility.lua": {"frames": 150,
                          "probe": "timer.Simple(1, function() player.teleport(Vec(-3, 1, -4)) end)\n",
                          "expect": [r"Settings: reduce motion off, high contrast off, colour filter off", r"You have the red key"]},
    "window.lua": {"frames": 180, "tape": keypress(60, 19, 112) + keypress(120, 19, 112),
                   "expect": [r"Monitor 1: .*\d+x\d+", r"On monitor 1, in a window",
                              # Xvfb has no window manager to make it fullscreen: the answer says what happened
                              r"On monitor 1, in a window[\s\S]*\b(Fullscreen|In a window)\b[\s\S]*\b(Fullscreen|In a window)\b"]},
    "replay.lua": {"frames": 150,
                   "probe": "timer.Simple(1, function() player.teleport(Vec(0, 1, -16.5)) end)\n",
                   "expect": [r"At the flag in \d+\.\d{3} s", r"Saved the run: .*flag_run\.kkereplay"]},
    "tower.lua": {"frames": 400, "tape": keypress(60, 5, 98),
                  "expect": [r"1\d crates", r"[1-9]\d* hard knocks, [1-9]\d* of 1\d crates down"]},
    "motion_matching.lua": {"camera": ("0 3.5 10.5", "0 0.8 3"), "shot": 9},
    "material_graph.lua": {"camera": ("0 1.4 2.2", "0 0.5 -4"), "shot": 9},
    "levels_of_detail.lua": {"camera": ("1.5 1.7 7", "0 0.9 -20"), "shot": 8},
    "stroll.lua": {"frames": 400, "tape": keypress(360, 23, 116),
                   "probe": "local c = {} for _, n in ipairs(models.clips(models.load('assets/animations/UAL1_Standard.fbx'))) do if n:find('Interact') or n:find('Wave') then c[#c + 1] = n end end print('probe: clips ' .. table.concat(c, ','))\n",
                   "expect": ["He reached the lamp", "The lamp is on", r"Stroll paused at 6\.0 s"]},
    "anim_player.lua": {"camera": ("0 2.0 1.2", "0 1.0 -4"), "shot": 5.5},
    "cutscene.lua": {"shot": 4},
    "compass.lua": {"frames": 240, "shot": 2,
                    "probe": "timer.Simple(2.5, function() player.teleport(Vec(8, 1, -9)) end)\n",
                    "expect": [r"The beacon is at Vec\(8\.000, 1\.500, -10\.000\)",
                               r"Beacon \d+\.\d m away, (straight ahead|behind you|to your left|to your right) \(\d+ degrees off\)",
                               r"You're at the beacon"]},
    "score.lua": {"frames": 420, "tape": keypress(90, 17, 110), "shot": 6,
                  "probe": "timer.Simple(3, function() player.teleport(Vec(0, 1, -11)) end)\n",
                  "expect": [r"Now playing \"calm\": 90 bpm, 4 beats a bar", r"Stinger: drip",
                             r"Off to \"tense\" at the next bar", r"Now playing \"tense\": 120 bpm"]},
    "editing.lua": {"frames": 300, "tape": keypress(60, 8, 101) + keypress(120, 8, 101) + keypress(170, 29, 122)
                    + keypress(210, 28, 121) + keypress(250, 19, 112),
                    "expect": [r"Edited editing\.lua#1 and editing\.lua light#1; unsaved edits: true",
                               r"Undo: true", r"Redo: true", r"Saved: true \(.*\); unsaved edits: false"]},
    "orders.lua": {"game": "pet_companion", "frames": 420, "shot": 6,
                   "tape": keypress(60, 13, 106) + keypress(150, 14, 107) + keypress(240, 16, 109) + keypress(380, 18, 111),
                   "expect": [r"1 selected", r"Unit \d+ was told to follow", r"Unit \d+ was told to sit",
                              r"Unit \d+ was told to move", r"Unit \d+ was told to free"]},
    "arena_server": {"skip": "a dedicated server's script: runs in kke_tests (ServerScripts.CookbookArenaRecipe)"},
}

SHOT_CAMERA = ("0 5.5 12", "0 0.3 -0.5")
# The cookbook game itself, from a camera: (position, target, seconds).
GAME_SHOTS = {
    "mannequin": ("1.6 1.7 3.3", "3 1.15 1", 5),     # look-at, hand IK, a foot on the step
    "walker": ("-6.5 2.4 13", "-11 0.8 9", 5),       # the blend space going round
}
CAMERAS = ["first", "third", "orbit", "topdown", "iso", "side", "fixed", "cinematic"]

ERROR = re.compile(r"\]\[(Scripts|CookbookPlayer|Mannequin)\]\[[^\]]*\]\[(error|critical)\]|Fatal error")


def copy_cookbook_scripts(scripts):
    """The cookbook's scripts without its on-screen guide (not in the docs' pictures)."""
    for f in (ROOT / "games" / "cookbook" / "scripts").glob("*.lua"):
        if f.name != "guide.lua":
            shutil.copy(f, scripts)


def write_camera(scripts, pos, target):
    """A script that holds the cookbook game's camera still: view.path
    with two keyframes at the same place. (In Init: bindings a game adds
    exist once every module has started.)"""
    vec = lambda v: "Vec(" + ", ".join(v.split()) + ")"
    key = f"{{ pos = {vec(pos)}, target = {vec(target)}, time = %d }}"
    (pathlib.Path(scripts) / "zz_screenshot_camera.lua").write_text(
        f"hook.Add('Init', 'screenshot', function() view.path({{ {key % 0}, {key % 1000} }}, false) end)\n")


def run(binary, env, seconds, shot_at, shot_path):
    """Runs `binary` for `seconds`; returns its log. Takes a screenshot at
    `shot_at` seconds when shot_path is set. A game given KKE_QUIT_AT_FRAME
    (a played-input run) is waited for instead: it quits by itself."""
    with tempfile.TemporaryFile(mode="w+") as log:
        proc = subprocess.Popen([str(binary)], cwd=binary.parent, env=env, stdout=log, stderr=subprocess.STDOUT)
        try:
            if env.get("KKE_QUIT_AT_FRAME"):
                try:
                    proc.wait(timeout=max(seconds, 60) * 10)
                except subprocess.TimeoutExpired:
                    print(f"   (still running after {max(seconds, 60) * 10:.0f} s: stopped)")
                raw = shot_path.with_suffix(".raw.png") if shot_path else None
                if raw and raw.exists():  # the engine's own (KKE_SHOTS), taken at its frame
                    subprocess.run(["convert", str(raw), "-resize", "960x540", "-quality", "85", str(shot_path)], check=True)
                    raw.unlink()
            elif shot_path:
                time.sleep(shot_at)
                raw = shot_path.with_suffix(".raw.png")
                subprocess.run(["import", "-window", "root", str(raw)], env=env, check=True)
                # Half size, as JPEG: small enough for the docs, sharp enough to read.
                subprocess.run(["convert", str(raw), "-resize", "960x540", "-quality", "85", str(shot_path)], check=True)
                raw.unlink()
                time.sleep(max(0.0, seconds - shot_at))
            else:
                time.sleep(seconds)
        finally:
            proc.terminate()
            try:
                proc.wait(10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        log.seek(0)
        return log.read(), proc.returncode


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bin", default=str(ROOT / "build" / "bin"))
    ap.add_argument("--shots", action="store_true", help="save screenshots to docs/cookbook/media/")
    ap.add_argument("--seconds", type=float, default=0,
                    help="run each for at least this long (a slow build, e.g. coverage at -O0, starts slowly)")
    ap.add_argument("--recipes-only", action="store_true", help="leave out the cookbook game's cameras and shots")
    ap.add_argument("--prints", action="store_true", help="show what each script printed (its lines in the Scripts log)")
    ap.add_argument("only", nargs="*", help="recipe names (e.g. maze.lua) or camera:NAME; default all")
    args = ap.parse_args()
    bindir = pathlib.Path(args.bin).resolve()
    base_env = dict(os.environ, KKE_SKIP_INTRO="1", SDL_VIDEODRIVER=os.environ.get("SDL_VIDEODRIVER", "x11"))
    base_env.setdefault("KKE_MAIN_MENU", "0")  # the recipes run in the game, not on its title
    if args.shots:
        MEDIA.mkdir(parents=True, exist_ok=True)

    jobs = []
    for entry in sorted(RECIPES.iterdir()):
        if entry.name.startswith(".") or (entry.is_file() and entry.suffix != ".lua"):
            continue
        jobs.append(("recipe", entry.name, entry))
    for check in CHECKS:
        jobs.append(("check", "check:" + check.stem, check))
    if not args.recipes_only:
        for cam in CAMERAS:
            jobs.append(("camera", "camera:" + cam, cam))
        for shot in GAME_SHOTS:
            jobs.append(("game", "game:" + shot, shot))
    if args.only:
        jobs = [j for j in jobs if j[1] in args.only]

    failed = []
    for kind, name, what in jobs:
        spec = SPECIAL.get(name, {})
        if spec.get("skip"):
            print(f"== {name}: skipped here ({spec['skip']})")
            continue
        env = dict(base_env)
        with tempfile.TemporaryDirectory() as scripts:
            if kind == "game":
                game = "cookbook"
                pos, target, shot_at = GAME_SHOTS[what]
                copy_cookbook_scripts(scripts)
                write_camera(scripts, pos, target)
                env["KKE_SCRIPTS_DIR"] = scripts
                shot = MEDIA / f"{what}.jpg"
            elif kind == "camera":
                game = "cookbook"
                copy_cookbook_scripts(scripts)
                env["KKE_SCRIPTS_DIR"] = scripts
                env["KKE_COOKBOOK_VIEW"] = what
                shot = MEDIA / f"camera-{what}.jpg"
                shot_at = 7 if what == "cinematic" else 5
            elif kind == "check":
                game = "starter_game"
                shutil.copy(LEVEL, scripts)
                shutil.copy(what, scripts)
                env["KKE_SCRIPTS_DIR"] = scripts
                shot, shot_at = None, 0
            elif spec.get("game"):
                game = spec["game"]
                for f in (ROOT / "games" / game / "scripts").glob("*.lua"):
                    shutil.copy(f, scripts)
                shutil.copy(what, scripts)
                env["KKE_SCRIPTS_DIR"] = scripts
                shots = args.shots and not spec.get("skip_shot")
                shot = MEDIA / (pathlib.Path(name).stem + ".jpg")
                shot_at = spec.get("shot", 5)
            else:
                shots = args.shots and not spec.get("skip_shot")
                game = "cookbook" if shots else "starter_game"
                shutil.copy(COOKBOOK_LEVEL if game == "cookbook" else LEVEL, scripts)
                if what.is_dir():
                    for f in what.glob("*.lua"):
                        shutil.copy(f, scripts)
                else:
                    shutil.copy(what, scripts)
                env["KKE_SCRIPTS_DIR"] = scripts
                if shots:
                    env["KKE_COOKBOOK_MANNEQUINS"] = "0"
                    write_camera(scripts, *spec.get("camera", SHOT_CAMERA))
                shot = MEDIA / (pathlib.Path(name).stem + ".jpg")
                shot_at = spec.get("shot", 5)
            if spec.get("tape") or spec.get("probe") or spec.get("frames"):
                if spec.get("tape"):
                    tape = pathlib.Path(scripts) / "played.tape"
                    tape.write_text("kke-input-tape 1\n" + "\n".join(spec["tape"]) + "\n")
                    env["KKE_INPUT_PLAYBACK"] = str(tape)
                if spec.get("probe"):
                    (pathlib.Path(scripts) / "zz_probe.lua").write_text(spec["probe"])
                env["KKE_FIXED_DT"] = "60"
                env["KKE_QUIT_AT_FRAME"] = str(spec.get("frames", 240))
            # bin/games/ or bin/demos/ (docs/WHERE_IS_WHAT.md)
            binary = next((bindir / k / game for k in ("games", "demos") if (bindir / k / game).exists()), bindir / "games" / game)
            if not binary.exists():
                print(f"== {name}: {game} not built")
                failed.append(name)
                continue
            take = args.shots and kind != "check" and (kind != "recipe" or shots)
            if take and env.get("KKE_QUIT_AT_FRAME"):
                frame = min(int(shot_at * 60), int(env["KKE_QUIT_AT_FRAME"]) - 2)
                env["KKE_SHOTS"] = f"{frame}:{shot.with_suffix('.raw.png')}"
            log, code = run(binary, env, max(7, shot_at + 1, args.seconds), shot_at, shot if take else None)
        errors = [line for line in log.splitlines() if ERROR.search(line)]
        if kind == "check" and CHECKS[what] not in log:
            errors.append(f"{what.name} never printed '{CHECKS[what]}'")
        for want in spec.get("expect", []):
            if not re.search(want, log):
                errors.append(f"expected in the output: {want}")
        if errors or code not in (0, -15, 143):
            print(f"== {name}: FAILED (exit {code})")
            print("\n".join(errors or log.splitlines()[-30:]))
            failed.append(name)
        else:
            print(f"== {name}: ok" + (f" -> {shot.relative_to(ROOT)}" if take else ""))
        if args.prints:
            for line in log.splitlines():
                if "][Scripts][" in line and "script(s) from" not in line:
                    print("   " + line.split("]: ", 1)[-1])
    if failed:
        print("failed: " + ", ".join(failed))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
