#!/usr/bin/env python3
"""The sound rules of task 145: recordings, not generated sounds, and never
the ripped Silent Hill sounds.

    python3 tools/ci/check_sound_events.py            (CI: fails on a broken rule)
    python3 tools/ci/check_sound_events.py --list     (also: each event and its files)
    python3 tools/ci/check_sound_events.py --list --require-files
                                                      (and fails when a mapped file is missing)

It fails when
  - a sound mapping (the local assets/sounds/sound_events.yaml, or one
    named with --mapping) names a file from a SILENT HILL folder: it is a
    rip of a commercial game and must never be used or shipped;
  - tools/sounds/sound_rules.json would read such a folder, or the
    AI-generated free-ambience-loops-audio pack (task 145b);
  - a mapping names a file from that pack, or from a music pack (an
    effect or an ambience is a recording, never a music track);
  - code in demos/ or games/ makes its own sounds (synthesizes impacts,
    footsteps, menu sounds or engine notes, or writes samples into a
    SoundBuffer) outside the list below, each with its reason. Sounds are
    events of the sound library (AudioModule::playEvent, playImpact, ...).

--list prints every event the rules know, the engine events among them,
and the files the local mapping gives each (or "silent").
"""

import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RULES = os.path.join(ROOT, "tools", "sounds", "sound_rules.json")
sys.path.insert(0, os.path.join(ROOT, "tools", "sounds"))
import map_sounds  # noqa: E402  (the same word rules and music-pack test as the tool)

# Places that still make their own sound, and why. Task 145 round 2 moves
# the engine notes to recorded loops once the mixer can change a playing
# voice's pitch (a car's revs) and the packs turn out to have engine loops.
ALLOWED = {
    "games/racing/src/Sound.cpp": "car engines and tyres: khy::EngineSound follows the revs (task 145 round 2)",
    "games/racing/src/RacingModule.h": "the same",
    "games/showcase/src/Vehicles.cpp": "the ridden vehicle's engine: khy::EngineSound (task 145 round 2)",
    "games/showcase/src/ShowcaseModule.h": "the same",
    "games/showcase/src/ShowcaseModule.cpp": "the same",
    "demos/flying_demo/src/FlyingModule.cpp": "plane engines follow the throttle (task 145 round 2)",
    "demos/flying_demo/src/FlyingModule.h": "the same",
}

GENERATED = re.compile(r"synthesize(Impact|Footstep|Earcon|Ping)\s*\(|\bEngineSound\b|make_shared<(const )?khy::SoundBuffer>")
FORBIDDEN = "silenthill"
# Packs whose sounds are AI-generated (their README says so): never used.
GENERATED_PACKS = ["free-ambience-loops-audio"]


def squeeze(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def tracked(*paths):
    try:
        out = subprocess.run(["git", "ls-files", *paths], cwd=ROOT, capture_output=True, text=True, check=True).stdout
        return [p for p in out.splitlines() if p]
    except (OSError, subprocess.CalledProcessError):
        files = []
        for top in paths:
            for root, dirs, names in os.walk(os.path.join(ROOT, top)):
                dirs.sort()  # same order as git ls-files
                files += [os.path.relpath(os.path.join(root, n), ROOT) for n in sorted(names)]
        return files


def music_event_files(text):
    """The files listed under a music.* event (a music event plays tracks, so a music pack is right there)."""
    files, event = set(), None
    for line in text.splitlines():
        m = re.match(r'^  ([\w.]+):\s*$', line)
        if m:
            event = m.group(1)
            continue
        if event and event.startswith("music."):
            files.update(mapping_files(line))
    return files


def mapping_files(text):
    """File paths in a sound_events.yaml/.json, without a YAML library: every quoted or listed path."""
    paths = []
    for line in text.splitlines():
        s = line.strip()
        if s.startswith("#"):
            continue
        m = re.match(r'^-\s*"?(.*?)"?\s*$', s)
        if m and m.group(1):
            paths.append(m.group(1))
        for q in re.findall(r'"([^"]+\.(?:wav|ogg|flac|mp3))"', s, re.I):
            paths.append(q)
        m = re.match(r'^[\w.]+:\s*\[(.*)\]\s*$', s)
        if m:
            paths += [p.strip().strip('"') for p in m.group(1).split(",") if p.strip()]
    return paths


def mapping_events(text):
    """{event: [files]} from a sound_events.yaml written by map_sounds.py (or by hand in the same shape)."""
    events, current, in_events = {}, None, False
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        if re.match(r"^events:\s*$", line):
            in_events = True
            continue
        if re.match(r"^\S", line):
            in_events = False
            continue
        if not in_events:
            continue
        m = re.match(r"^  ([\w.]+):\s*(\[.*\])?\s*$", line)
        if m:
            current = m.group(1)
            events[current] = []
            if m.group(2):
                events[current] += [p.strip().strip('"') for p in m.group(2)[1:-1].split(",") if p.strip()]
            continue
        m = re.match(r'^\s+-\s*"?(.*?)"?\s*$', line)
        if m and current:
            events[current].append(m.group(1))
    return events


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mapping", help="a sound_events.yaml (default: assets/sounds/sound_events.yaml if there is one)")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--require-files", action="store_true")
    a = ap.parse_args()
    errors = []

    # 1. no generated sounds in the demos and games, but for the listed engine notes
    for path in tracked("demos", "games"):
        if not path.endswith((".cpp", ".h")) or path in ALLOWED:
            continue
        try:
            with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            continue
        for n, line in enumerate(text.splitlines(), 1):
            if GENERATED.search(line):
                errors.append("%s:%d makes its own sound; play a sound library event instead "
                              "(AudioModule::playEvent, docs/AUDIO.md \"Sound library\"): %s" % (path, n, line.strip()))

    # 2. the rules never read a Silent Hill folder
    with open(RULES, encoding="utf-8") as f:
        rules = json.load(f)
    if not any(FORBIDDEN in squeeze(x) for x in rules.get("excludePacks", [])):
        errors.append("tools/sounds/sound_rules.json: excludePacks must keep \"SILENT HILL\"")
    # ... nor a pack of AI-generated sounds (Kees wants recordings, task 145b)
    for g in GENERATED_PACKS:
        if not any(squeeze(x) == squeeze(g) for x in rules.get("excludePacks", [])):
            errors.append("tools/sounds/sound_rules.json: excludePacks must keep \"%s\" (AI-generated sounds)" % g)

    # 3. no mapping names a Silent Hill file
    mapping = a.mapping or next((os.path.join(ROOT, "assets", "sounds", n) for n in
                                 ("sound_events.yaml", "sound_events.yml", "sound_events.json")
                                 if os.path.isfile(os.path.join(ROOT, "assets", "sounds", n))), None)
    candidates = [mapping] if mapping else []
    candidates += [os.path.join(ROOT, p) for p in tracked("assets", "games", "demos") if os.path.basename(p).startswith("sound_events.")]
    events = {}
    for m in dict.fromkeys(candidates):
        if not os.path.isfile(m):
            if m == mapping and a.mapping:
                errors.append("no such mapping: " + m)
            continue
        with open(m, encoding="utf-8", errors="replace") as f:
            text = f.read()
        music_files = music_event_files(text)
        for p in dict.fromkeys(mapping_files(text)):
            if FORBIDDEN in squeeze(p):
                errors.append("%s names %s: the SILENT HILL sounds are ripped from a commercial game and must never be used"
                              % (os.path.relpath(m, ROOT), p))
            pack = re.split(r"[/\\]", p, maxsplit=1)[0]
            if any(squeeze(pack) == squeeze(g) for g in GENERATED_PACKS):
                errors.append("%s names %s: that pack's sounds are AI-generated; re-run tools/sounds/map_sounds.py"
                              % (os.path.relpath(m, ROOT), p))
            elif "/" in p and p not in music_files and map_sounds.is_music_pack(pack, {}, rules):
                errors.append("%s names %s from a music pack: effects and ambience are recordings, not tracks; "
                              "re-run tools/sounds/map_sounds.py" % (os.path.relpath(m, ROOT), p))
        if m == mapping:
            events = mapping_events(text)
            if a.require_files:
                root = os.path.dirname(m)
                for ev, files in events.items():
                    for f in files:
                        if not os.path.isfile(os.path.join(root, f)):
                            errors.append("%s: %s is not there" % (ev, f))

    if a.list:
        print("Sound events (tools/sounds/sound_rules.json) and their files%s:" %
              ((" in " + os.path.relpath(mapping, ROOT)) if mapping else " (no local mapping: every event is silent)"))
        for r in rules["rules"]:
            ev = r["event"]
            files = events.get(ev, [])
            print("  %-26s %s" % (ev, files[0] + (" (+%d more)" % (len(files) - 1) if len(files) > 1 else "") if files else "silent"))
        extra = sorted(set(events) - {r["event"] for r in rules["rules"]})
        for ev in extra:
            print("  %-26s %s (hand-made)" % (ev, events[ev][0] if events[ev] else "silent"))
        print("Still made in code (task 145 round 2):")
        for path, why in ALLOWED.items():
            if why != "the same":
                print("  %s: %s" % (path, why))

    for e in errors:
        print("error: " + e, file=sys.stderr)
    if errors:
        return 1
    if not a.list:
        print("sound events OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
