#!/usr/bin/env python3
"""Fails when docs/DEMO_COVERAGE.md and the demos disagree.

    python3 tools/ci/check_demo_coverage.py                 (from anywhere)
    python3 tools/ci/check_demo_coverage.py --write         (rewrites the tables)
    python3 tools/ci/check_demo_coverage.py --why tennis cloth   (shows the evidence)

The demo rule (TASKS.md, 2026-11-12): every demo features everything from
the engine. docs/DEMO_COVERAGE.md is the table of demo x engine system
that says how far each demo is. This script works every cell out again
from the game itself and compares:

  yes        the game.json "modules" list names one of the system's
             modules, or the game's own code or scripts use the system
             (the SYSTEMS table below says what counts as "use")
  no         neither
  stand-in   something simpler is on screen in its place; the reason is in
             tools/ci/demo_coverage_notes.json
  n/a        the system cannot apply to this demo; the reason is there too

A demo that gains or drops a module or a system without its row changing
is an error; so is a demo folder with no row. --write puts the tables and
the per-demo lists of what is missing back in step (the text outside the
two marker lines is kept).
"""

import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GAMES = os.path.join(ROOT, "games")
# Games and feature demos live in two folders side by side (games/, demos/).
GAME_FOLDERS = [GAMES, os.path.join(ROOT, "demos")]


def game_dir(name):
    """The folder of game or demo `name` (games/<name> or demos/<name>)."""
    for top in GAME_FOLDERS:
        if os.path.isdir(os.path.join(top, name)):
            return os.path.join(top, name)
    return os.path.join(GAMES, name)


def game_names():
    """Every folder name in games/ and demos/, sorted."""
    return sorted(n for top in GAME_FOLDERS if os.path.isdir(top) for n in os.listdir(top))
DOC = os.path.join(ROOT, "docs", "DEMO_COVERAGE.md")
NOTES = os.path.join(ROOT, "tools", "ci", "demo_coverage_notes.json")
START = "<!-- DEMO-COVERAGE-START (written by tools/ci/check_demo_coverage.py --write) -->"
END = "<!-- DEMO-COVERAGE-END -->"
SOURCE = (".cpp", ".h", ".lua", ".json", ".yaml", ".yml", ".rml", ".tmj")

# Every engine system a player can see or hear, most visible gap first:
# the order here is the order of each demo's "what is missing" list.
# (key, group, column title, what it is, game.json modules, pattern in the
# game's code and scripts). A pattern is searched with comments removed.
SYSTEMS = [
    # Kees's own list first: animations, volumetric clouds, destruction, sound.
    ("anim", "Characters", "Animated characters",
     "characters that play real animation clips (khy::Animator, AnimPlayer, playAnimation, "
     "the BigCrowd module's baked clips)",
     ["BigCrowd"], r"\bAnimator\b|\bAnimPlayer\b|playAnimation\(|khy/ai/Clips\.h|\banim\.\w+\("),
    ("clouds", "World", "Volumetric clouds",
     "the 3D clouds of the living sky (sky.cloudVolume above 0; the DayNight module's game.json \"dayNight\" clouds)",
     ["DayNight"], r"cloudVolume"),
    ("destruction", "Physics", "Destruction",
     "things that break into pieces, dent, melt or get cut (Breakables, RigidBreakables, "
     "RigidFracture, FracturePattern, MeltVolume, FEMFX fracture, the Lua breakable table)",
     [], r"\bBreakables?\b|RigidBreakables|RigidFracture|FracturePattern|VoronoiFracture|"
         r"ScriptBreakables|\bbreakable\.\w+\(|MeltVolume|MeltPieces|khy/Dents\.h|frameBreaks|[fF]ractureWorldSeed\("),
    ("sound", "Sound", "Sound",
     "the Audio module: physics impacts, the mood's background sound, 3D sound",
     ["Audio"], None),
    ("music", "Sound", "Music",
     "a music track or adaptive music (AudioModule::playMusic, MusicDirector, the Lua music table)",
     [], r"playMusic\(|MusicDirector|\bmusic\.\w+\(|\baudio\.music\(|\baudio\.event\(\s*\"music\."),
    ("weather", "World", "Weather",
     "rain, snow, storms, wet ground (ScriptWeather, the Lua weather table)",
     [], r"ScriptWeather|\bweather\.\w+\(|khy/Weather\.h"),
    ("sky", "World", "Sky and mood",
     "a mood: sky picture, sun, haze, colour look (Application::setMood, mood.set)",
     [], r"setMood\(|\bmood\.set\("),
    ("clock", "World", "Day and night",
     "a clock that moves the sun and the stars (ScriptClock, the Lua clock table, the DayNight module)",
     ["DayNight"], r"ScriptClock|\bclock\.\w+\(|khy/DayNight\.h"),
    ("cloth", "Characters", "Cloth",
     "cloth on soft bodies: capes, flags, clothes (khy::Cloth, Garment)",
     [], r"khy/Cloth(Gpu)?\.h|khy/Garment\.h|khy/HumanClothes\.h|khy/VrmClothes\.h"),
    ("hair", "Characters", "Hair",
     "strand hair (HairRenderer, HairStrands, HumanHair)",
     [], r"khy/Hair\w*\.h|khy/HumanHair\.h"),
    ("water", "World", "Water",
     "an ocean, a lake, a fluid or floating things (Ocean, FluidSurface, MpmWater, ParticleFluid, "
     "Buoyancy, the Lua water table)",
     [], r"khy/Ocean\w*\.h|khy/FluidSurface\.h|khy/FluidGpu\.h|khy/MpmWater\w*\.h|khy/ParticleFluid\.h|"
         r"khy/Buoyancy\.h|khy/FloatingBodies\.h|\bwater\.\w+\("),
    ("particles", "Physics", "Particle effects",
     "fire, smoke, sparks, dust, explosions (ParticleEffects, ParticleLibrary, the Lua fx table)",
     ["Particles"], r"khy/ParticleEffects\.h|khy/ParticleLibrary\.h|\bfx\.\w+\("),
    ("rigid", "Physics", "Rigid bodies",
     "Jolt rigid bodies and collision (the RigidBodies module)",
     ["RigidBodies"], None),
    ("soft", "Physics", "Soft bodies",
     "FEMFX soft bodies and jiggle physics (the Physics module, JigglePhysics)",
     ["Physics"], r"khy/JigglePhysics\.h|setSkinJiggle\("),
    ("npcs", "People", "NPCs and AI",
     "characters that think and find their way (AiWorld, NavMesh, behaviour scripts)",
     [], r"khy/ai/\w+\.h|\bai\.\w+\(|\bbt\.\w+\(|\bnav\.\w+\("),
    ("crowd", "People", "Crowds",
     "hundreds of people at once (the BigCrowd module, LifeSim)",
     ["BigCrowd"], r"khy/BigCrowd\.h|khy/LifeSim\.h|\bcrowd\.\w+\("),
    ("movement", "Characters", "Movement set",
     "walk, run, vault, mantle and climb with matched clips (Locomotion, Mantle, Climber)",
     [], r"khy/Locomotion\.h|khy/Mantle\.h|khy/Climber\.h|khy/MotionWarp\.h"),
    ("ik", "Characters", "IK and procedural animation",
     "feet and hands that reach for the world, creatures that walk without clips "
     "(CharacterIk, ProceduralAnim)",
     [], r"khy/CharacterIk\.h|khy/ProceduralAnim\.h"),
    ("ragdoll", "Characters", "Ragdolls",
     "bodies that fall as physics (khy::Ragdoll)",
     [], r"khy/Ragdoll\.h"),
    ("people", "Characters", "People and faces",
     "made people: the character creator, outfits, faces and morphs "
     "(CharacterCreator, PeopleLibrary, Outfit, FaceRig)",
     ["CharacterCreator"], r"khy/PeopleLibrary\.h|khy/Outfit\.h|khy/Human\w*\.h|khy/FaceRig\.h|"
                           r"\.face\(|setMorphWeights?\(|\bface\.\w+\("),
    ("terrain", "World", "Terrain",
     "hills, valleys and ground you can shape (khy::Terrain, the Lua terrain table)",
     [], r"khy/Terrain\w*\.h|khy/ScriptTerrain\.h|\bterrain\.\w+\("),
    ("fog", "World", "Fog and ground mist",
     "volumetric fog and the ground mist (setVolumetricFog, enableGroundMist, the Lua mist table)",
     [], r"setVolumetricFog\(|enableGroundMist\(|setGroundMist\w*\(|\bmist\.\w+\("),
    ("wind", "World", "Wind on plants",
     "trees, grass and cloth that sway in the wind (ModelModule::setSway, setWind, sway in a Lua scatter)",
     [], r"setSway\(|setWind\(|\bsway = [0-9.]+[,} ]"),
    ("lights", "Light", "Lamps",
     "lamps placed by the game besides the sun (Lighting::lights past the first, manyLights, "
     "the Lua light table)",
     [], r"\blights\[[1-9]\]|\blights\.(push|emplace)_back|manyLights|\blight\.\w+\(|setGlowLight\("),
    ("gi", "Light", "Bounce light",
     "light probes, screen GI or reflections set up by the game (setLightProbes, setScreenGi, "
     "setReflections, the Lua probes table)",
     [], r"setLightProbes\w*\(|setScreenGi\(|setReflections\(|\bprobes\.\w+\("),
    ("decals", "Physics", "Decals and dents",
     "marks left on the world: skid marks, scorch, bullet holes, dents (Decals, Dents)",
     [], r"khy/Decals\.h|khy/Dents\.h|\bdecal\.\w+\("),
    ("vehicles", "Physics", "Vehicles",
     "cars with tyres, engines and gears (khy::Vehicle)",
     [], r"khy/Vehicle\.h|khy/Tyre\.h|\bVehicleDesc\b"),
    ("combat", "People", "Combat",
     "melee hits, hitboxes and projectiles (Combat, Hitboxes, Projectiles, the Lua combat table)",
     [], r"khy/Combat\.h|khy/Hitbox\w*\.h|khy/Projectiles\.h|\bcombat\.\w+\("),
    ("items", "People", "Items in hand",
     "things a character holds or carries (Equipment, Inventory)",
     [], r"khy/Equipment\.h|khy/Inventory\.h|\bplayer\.hold\("),
    ("acoustics", "Sound", "Rooms, steps and engines",
     "sound made by the place and the motion: room reverb, footsteps, synthesized hits and "
     "engines (RoomAcoustics, ReverbZones, Footsteps, ImpactSynth, EngineSound)",
     [], r"khy/RoomAcoustics\.h|khy/ReverbZones\.h|khy/Footsteps\.h|khy/ImpactSynth\.h|"
         r"khy/EngineSound\.h|playFootstep\(|->room\(|playImpact\(|\baudio\.reverbZone\("),
    ("voice", "Sound", "Voice chat",
     "players talking to each other (the Voice module)",
     ["Voice"], None),
    ("ui", "Game", "UI",
     "RmlUi screens and HUD (the UI module)",
     ["UI"], None),
    ("menus", "Game", "Menus",
     "the start, pause and settings menus every game shares (the GameShell module)",
     ["GameShell"], None),
    ("settings", "Game", "Saved settings",
     "settings.json: graphics, sound and controls kept between runs (the Settings module)",
     ["Settings"], None),
    ("input", "Game", "Controller",
     "keyboard, mouse and controller through the action map (the Input module)",
     ["Input"], None),
    ("haptics", "Game", "Rumble",
     "controller rumble (Haptics, rumble calls)",
     [], r"khy/Haptics\.h|\b[Rr]umble\w*\("),
    ("saves", "Game", "Save game",
     "progress, scores or setups kept between runs (SaveSlots, SqliteStore, datafile::saveFile, "
     "the Lua store and saves tables)",
     [], r"khy/SaveSlots\.h|datafile::saveFile\(|khy/storage/\w+\.h|\bstore\.\w+\(|\bsaves\.\w+\("),
    ("lua", "Game", "Lua scripts",
     "game rules in Lua that reload while it runs (the Scripts module)",
     ["Scripts"], None),
    ("local", "Game", "Split screen and lobby",
     "several players on one screen and the shared start menu (Viewports, the Lobby module)",
     ["Lobby"], r"khy/Viewports\.h"),
    ("online", "Game", "Online play",
     "play over the network (the Network module, rollback netcode)",
     ["Network"], r"khy/net/Rollback\w*\.h|khy/Rollback\.h"),
]
KEYS = [s[0] for s in SYSTEMS]
GROUPS = ["Characters", "World", "Physics", "Light", "Sound", "People", "Game"]
VALUES = ("yes", "no", "stand-in", "n/a")


def strip_comments(text, lua):
    """The text without // and /* */ comments (or Lua's --), line count kept."""
    if lua:
        text = re.sub(r"--\[\[.*?\]\]", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
        return re.sub(r"--.*", "", text)
    text = re.sub(r"(?<![:\"'])//.*", "", text)  # first: a // line may hold "ui/*.rml"
    return re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)


def read_source(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return strip_comments(f.read(), path.endswith(".lua"))


def folder_files(folder, kinds=SOURCE):
    out = []
    for where, _, files in sorted(os.walk(folder)):
        for f in sorted(files):
            # zz_*.lua: proof-only scripts (they run only with a KHY_OPTION_PROOF), not what the game does
            if f.endswith(kinds) and f != "game.json" and not (f.startswith("zz_") and f.endswith(".lua")):
                out.append(os.path.join(where, f))
    return out


def shared_files(game):
    """Files of other games this game builds in (its CMakeLists.txt says which)."""
    cmake = os.path.join(game_dir(game), "CMakeLists.txt")
    if not os.path.isfile(cmake):
        return []
    with open(cmake, encoding="utf-8") as f:
        text = re.sub(r"#.*", "", f.read())
    out = []
    for other, name in re.findall(r"(?:games|demos)/(\w+)/([\w./]+\.(?:cpp|h))", text):
        path = os.path.join(game_dir(other), name)
        if other != game and os.path.isfile(path):
            out.append(path)
            header = os.path.splitext(path)[0] + ".h"  # a .cpp's own header is built in with it
            if path.endswith(".cpp") and os.path.isfile(header) and header not in out:
                out.append(header)
    for lib in re.findall(r"\bkhy_(\w+)\b", text):  # a library made by another game folder
        folder = game_libraries().get(lib)
        if folder and os.path.commonpath([folder, game_dir(game)]) != game_dir(game):
            out += folder_files(folder)
    return out


_LIBRARIES = None
_MODULES = None


def module_names():
    """Every module name some game.json lists."""
    global _MODULES
    if _MODULES is None:
        _MODULES = set()
        for game in game_names():
            path = os.path.join(game_dir(game), "game.json")
            if os.path.isfile(path):
                with open(path, encoding="utf-8") as f:
                    _MODULES.update(json.load(f).get("modules", []))
    return _MODULES


def game_libraries():
    """Library name (without khy_) -> the folder whose CMakeLists.txt makes it (add_library(khy_...)) under games/ and
    demos/: khy_player is games/template/animation/ (G639; the check looked for a games/player/ that never was)."""
    global _LIBRARIES
    if _LIBRARIES is None:
        _LIBRARIES = {}
        for top in GAME_FOLDERS:
            for where, dirs, files in sorted(os.walk(top)):
                dirs.sort()
                if "CMakeLists.txt" not in files:
                    continue
                with open(os.path.join(where, "CMakeLists.txt"), encoding="utf-8") as f:
                    text = re.sub(r"#.*", "", f.read())
                for lib in re.findall(r"add_library\(\s*khy_(\w+)", text):
                    _LIBRARIES.setdefault(lib, where)
    return _LIBRARIES


class Demo:
    def __init__(self, name, modules, files, host="", day_night=None):
        self.name, self.modules, self.files, self.host = name, modules, files, host
        self.day_night = day_night or {}  # game.json "dayNight": the DayNight module's options
        self.text = None

    def evidence(self, key):
        """Why this demo has the system: a list of short reasons, empty for none."""
        _, _, _, _, modules, pattern = SYSTEMS[KEYS.index(key)]
        found = [f"game.json lists the {m} module" for m in modules if m in self.modules
                 # the DayNight module draws volumetric clouds unless game.json "dayNight" says clouds 0 (G247)
                 and not (key == "clouds" and m == "DayNight" and not self.day_night.get("clouds", 1))]
        if pattern:
            if self.text is None:
                self.text = [(p, read_source(p)) for p in self.files]
            rx = re.compile(pattern)
            for path, text in self.text:
                for n, line in enumerate(text.split("\n"), 1):
                    m = rx.search(line)
                    if m:
                        found.append(f"{os.path.relpath(path, ROOT)}:{n}: {m.group(0)}")
                        break
        return found


def load_notes():
    with open(NOTES, encoding="utf-8") as f:
        return json.load(f)


def load_demos(notes):
    demos = {}
    for game in sorted(game_names()):
        path = os.path.join(game_dir(game), "game.json")
        if not os.path.isfile(path):
            continue
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        modules = data.get("modules", [])
        own = folder_files(game_dir(game))
        # A shared file named after a module (LocalPlayers.h in khy_player) is that module's: it counts only for a
        # game whose game.json lists the module (linking the library doesn't start it).
        shared = [f for f in shared_files(game)
                  if os.path.splitext(os.path.basename(f))[0] not in module_names() or
                  os.path.splitext(os.path.basename(f))[0] in modules]
        demos[game] = Demo(game, modules, own + shared, day_night=data.get("dayNight"))
    # Games made only of scripts run inside another demo's program.
    for game, how in sorted(notes.get("hosted", {}).items()):
        host = demos[how["host"]]
        files = folder_files(game_dir(game))
        if how.get("with_host_files"):  # the host's own scene and scripts run too
            files += host.files
        demos[game] = Demo(game, host.modules, files, how["host"], host.day_night)
    return dict(sorted(demos.items()))


def work_out(demos, notes):
    """demo -> key -> (value, reason). Also the list of mistakes in the notes."""
    cells, errors = {}, []
    stand_ins, cannot = notes.get("stand_in", {}), notes.get("not_applicable", {})
    for table, label in ((stand_ins, "stand_in"), (cannot, "not_applicable")):
        for game, entries in table.items():
            if game not in demos:
                errors.append(f"demo_coverage_notes.json: {label} names {game}, which is not a demo")
            for key, reason in entries.items():
                if key not in KEYS:
                    errors.append(f"demo_coverage_notes.json: {label}.{game} names the unknown system {key}")
                if not str(reason).strip():
                    errors.append(f"demo_coverage_notes.json: {label}.{game}.{key} has no reason")
    for name, demo in demos.items():
        row = {}
        for key in KEYS:
            has = bool(demo.evidence(key))
            if key in stand_ins.get(name, {}):
                row[key] = ("stand-in", stand_ins[name][key])
            elif key in cannot.get(name, {}):
                if has:
                    errors.append(f"demo_coverage_notes.json: not_applicable.{name}.{key}, but the demo has it: "
                                  + demo.evidence(key)[0])
                row[key] = ("n/a", cannot[name][key])
            else:
                row[key] = ("yes" if has else "no", "")
        cells[name] = row
    return cells, errors


def title_of(key):
    return SYSTEMS[KEYS.index(key)][2]


def render(demos, cells):
    """The generated part of the doc, as text."""
    out = [START, ""]
    total = len(KEYS)
    out += ["## How far each demo is", "",
            f"{len(demos)} demos, {total} systems. \"Has\" counts yes; stand-ins and n/a are listed apart.", "",
            "| Demo | Has | Stand-in | n/a | Missing | Modules in game.json |", "|---|---|---|---|---|---|"]
    for name, demo in demos.items():
        vals = [cells[name][k][0] for k in KEYS]
        where = f" (runs inside {demo.host})" if demo.host else ""
        out.append(f"| {name}{where} | {vals.count('yes')} of {total} | {vals.count('stand-in')} | "
                   f"{vals.count('n/a')} | {vals.count('no')} | {', '.join(demo.modules)} |")
    out += ["", "## How many demos have each system", "", "| System | Demos that have it | What counts |", "|---|---|---|"]
    for key, _, title, what, _, _ in SYSTEMS:
        n = sum(1 for d in demos if cells[d][key][0] == "yes")
        out.append(f"| {title} (`{key}`) | {n} of {len(demos)} | {what} |")
    for group in GROUPS:
        keys = [s[0] for s in SYSTEMS if s[1] == group]
        out += ["", f"## Table: {group}", "", "| Demo | " + " | ".join(title_of(k) for k in keys) + " |",
                "|---|" + "---|" * len(keys),
                "| <!-- keys --> | " + " | ".join(f"`{k}`" for k in keys) + " |"]
        for name in demos:
            out.append(f"| {name} | " + " | ".join(cells[name][k][0] for k in keys) + " |")
    out += ["", "## What each demo is missing", "",
            "Most visible gap first (the order of Kees's rule: animation, clouds, destruction, sound, then the rest)."]
    for name in demos:
        out += ["", f"### {name}", ""]
        missing = [title_of(k) for k in KEYS if cells[name][k][0] == "no"]
        out.append("- Missing: " + (", ".join(missing) if missing else "nothing") + ".")
        for value, label in (("stand-in", "Stand-in"), ("n/a", "Cannot apply")):
            for k in KEYS:
                if cells[name][k][0] == value:
                    out.append(f"- {label}, {title_of(k)}: {cells[name][k][1]}")
    out += ["", END]
    return "\n".join(out)


def read_tables(text):
    """demo -> key -> value, read back from the tables in the doc."""
    rows, keys = {}, None
    for line in text.split("\n"):
        parts = [p.strip() for p in line.strip().strip("|").split("|")]
        if line.startswith("| <!-- keys -->"):
            keys = [p.strip("`") for p in parts[1:]]
        elif keys and line.startswith("|") and len(parts) == len(keys) + 1:
            rows.setdefault(parts[0], {}).update(zip(keys, parts[1:]))
        elif not line.startswith("|"):
            keys = None
    return rows


def main():
    args = sys.argv[1:]
    notes = load_notes()
    demos = load_demos(notes)
    if args[:1] == ["--why"]:
        wanted = [d for d in demos if len(args) < 2 or d == args[1]]
        for name in wanted:
            for key in KEYS if len(args) < 3 else args[2:]:
                found = demos[name].evidence(key)
                print(f"{name} {key}: " + ("; ".join(found) if found else "nothing"))
        return 0
    cells, errors = work_out(demos, notes)
    for game in sorted(game_names()):  # a new game folder must be a demo or say why not
        folder = game_dir(game)
        if os.path.isdir(folder) and game not in demos and game not in notes.get("not_demos", {}):
            errors.append(f"{os.path.relpath(game_dir(game), ROOT)} has no game.json and no entry in demo_coverage_notes.json "
                          "(hosted or not_demos)")
    block = render(demos, cells)
    rel = os.path.relpath(DOC, ROOT)
    text = ""
    if os.path.isfile(DOC):
        with open(DOC, encoding="utf-8") as f:
            text = f.read()
    if START not in text or END not in text:
        errors.append(f"{rel} has no {START} ... {END} block")
        old = ""
    else:
        old = text[text.index(START):text.index(END) + len(END)]
    if "--write" in args:
        for e in errors:
            if "has no <!--" not in e:
                print("error: " + e)
                return 1
        if old:
            text = text.replace(old, block)
        else:
            text = (text.rstrip("\n") + "\n\n" if text else "# Demo coverage\n\n") + block + "\n"
        with open(DOC, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"wrote {rel}: {len(demos)} demos x {len(KEYS)} systems")
        return 0
    if old and old != block:
        written = read_tables(old)
        for name in demos:
            if name not in written:
                errors.append(f"{rel} has no row for {name} ({os.path.relpath(game_dir(name), ROOT)})")
                continue
            for key in KEYS:
                now, was = cells[name][key][0], written[name].get(key, "nothing")
                if now != was:
                    why = demos[name].evidence(key)
                    errors.append(f"{rel}: {name}, {title_of(key)} (`{key}`): the table says {was}, the game says "
                                  f"{now}" + (f" ({why[0]})" if why else ""))
        for name in written:
            if name not in demos:
                errors.append(f"{rel} has a row for {name}, which is not a demo any more")
        if not errors:
            errors.append(f"{rel}: the summary or the lists of what is missing are out of date")
    if errors:
        for e in errors:
            print("error: " + e)
        print("fix: python3 tools/ci/check_demo_coverage.py --write   (then read the diff: is the new cell right?)")
        return 1
    print(f"ok: {len(demos)} demos x {len(KEYS)} systems match {rel}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
