#!/usr/bin/env python3
"""Builds the engine's sound mapping from a folder of sound packs (task 145).

    python3 tools/sounds/map_sounds.py --source ~/Server-Media/Kees/GameDev \\
        --out assets/sounds                       (index, pick, unpack, write)
    python3 tools/sounds/map_sounds.py --source ... --out ... --dry-run
                                                  (index and pick only: read the report)

A library of the CC0 packs only, for the website's demos (docs/WEB.md, anyone may take these files):

    python3 tools/sounds/map_sounds.py --source ~/Server-Media/Kees/GameDev --out DIR \
        --only Essentials_Series_NOX_SOUND --only inteface_sfx_pack_1 --only "Convenience Store" \
        --skip "*/music/*" --pins tools/sounds/cc0_pins.json --flac --trim "inteface*"

  --only NAME   read only the packs whose name starts with NAME (repeat for more)
  --skip PATTERN  never take a file whose "pack/path" matches (the Convenience Store's music is not CC0)
  --pins FILE   JSON {event: [patterns]}: files those events always take, for packs whose names the rules' words miss
  --flac        convert WAV to 16-bit FLAC too (about half the size to download)
  --trim PATTERN  cut the silence at the end of converted files that match (ObsydianX's tones are 6 s, mostly silence)

The packs (zips, or folders already unpacked) stay where they are: only
the files picked for an event are unpacked, into --out/<pack>/..., so a
library of thousands of sounds costs a few hundred MB on this machine and
reads only those files from a network share. Ogg files are converted to
FLAC on the way (ffmpeg): the engine's decoder reads WAV, FLAC and MP3.

What it writes into --out (all of it ignored by git: the packs are paid
or licensed, docs/AUDIO.md "Sound library"):

  sound_events.yaml        the mapping the engine loads (khy::SoundLibrary);
                           edit it by hand freely, a re-run overwrites it
  sound_mapping_report.md  per event: the files picked, the next best, how
                           many matched; events with nothing, events that
                           borrow another's files, and the music packs
                           kept out are listed first
  SOUND_CREDITS.txt        the credit lines the packs in use ask for
                           (docs/AUDIO.md "Licences and credits")
  sound_index.json         every sound in every pack with its length (a
                           cache: --reindex reads the packs again)
  licences/<pack>/...      each pack's licence and readme files, for the
                           licence check (pdftotext makes a .txt beside a PDF)

The rules (which words make a file fit an event) are in
tools/sounds/sound_rules.json: whole words only, music packs never used
for effects or ambience (task 145b). A folder whose name says SILENT
HILL is never read: it is a rip of a commercial game (TASKS.md task 145);
excludePacks also keeps out the AI-generated free-ambience-loops-audio.
"""

import argparse
import fnmatch
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
AUDIO = (".wav", ".ogg", ".mp3", ".flac")
LICENCE = re.compile(r"(licen[cs]e|eula|readme|credits|terms|agreement)[^/]*\.(pdf|txt|md|rtf|html?)$", re.I)
# Row 28 round 2: the licence files read as text while indexing (their first LICENCE_BYTES), so a pack not named in the
# rules' packLicences still counts as free when its own LICENSE.txt says CC0 or CC BY (round 1 knew only the names).
TEXT_LICENCE = (".txt", ".md", ".rtf", ".html", ".htm")
LICENCE_BYTES = 8192


def squeeze(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def forbidden(path):
    """Same test as khy::SoundLibrary::isForbidden."""
    return "silenthill" in squeeze(path)


def tokens(path):
    """'Essentials/Impacts/MetalHit_Heavy-01.wav' -> ['essentials', 'impacts', 'metal', 'hit', 'heavy', '01', 'wav'];
    'GUNAuto_Assault' -> ['gun', 'auto', 'assault'] (an all-caps run ends before a capitalised word)."""
    s = re.sub(r"([a-z])([A-Z])", r"\1 \2", path)
    s = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1 \2", s)
    return [t for t in re.split(r"[^a-zA-Z0-9]+", s.lower()) if t]


# Endings a rule word may take and still be the same word: "step" finds
# "steps", "break" finds "breaking", "drip" finds "dripping". Never a word
# inside another word: "back" is not in "feedback", "ball" not in "fireball".
ENDINGS = ("", "s", "ing", "ed", "er", "ers", "y")


def word_forms(word):
    if len(word) <= 2:
        return {word}                                             # "on", "ok": only themselves
    forms = {word + e for e in ENDINGS}
    if word.endswith(("s", "x", "z", "ch", "sh", "o")):
        forms.add(word + "es")                                    # crash -> crashes
    if word.endswith("e"):
        forms |= {word + "d", word + "s", word[:-1] + "ing", word[:-1] + "y"}  # crumble -> crumbled, crumbling
    if word[-1] not in "aeiouwxy" and word[-2] in "aeiou" and word[-3] not in "aeiou":
        forms |= {word + word[-1] + e for e in ("ing", "ed", "er", "y")}       # drip -> dripping
    return forms


def has_word(toks, joined, word):
    """A rule word in a path, whole words only: several words as a phrase
    ('machine gun'), one word as a whole word or that word with a common
    ending (ENDINGS)."""
    word = word.lower()
    if " " in word:
        return re.search(r"(^| )" + re.escape(word) + r"($| )", joined.strip()) is not None
    forms = word_forms(word)
    return any(t in forms for t in toks)


# ---------------------------------------------------------------- lengths

def wav_seconds(head, size):
    """Length of a WAV from its first bytes (the fmt chunk); None if unsure."""
    if len(head) < 12 or head[:4] != b"RIFF" or head[8:12] != b"WAVE":
        return None
    pos = 12
    byte_rate = None
    while pos + 8 <= len(head):
        cid, clen = head[pos:pos + 4], struct.unpack("<I", head[pos + 4:pos + 8])[0]
        if cid == b"fmt " and pos + 16 <= len(head):
            byte_rate = struct.unpack("<I", head[pos + 16:pos + 20])[0] if pos + 20 <= len(head) else None
        if cid == b"data" and byte_rate:
            return clen / byte_rate
        pos += 8 + clen + (clen & 1)
    return size / byte_rate if byte_rate else None


def guess_seconds(name, size, head):
    ext = os.path.splitext(name)[1].lower()
    if ext == ".wav":
        s = wav_seconds(head, size)
        if s is not None:
            return s
        return size / 176400.0  # 44.1 kHz 16-bit stereo
    if ext == ".flac":
        return size / 100000.0
    if ext == ".mp3":
        return size / 24000.0   # ~192 kbit/s
    return size / 20000.0       # ogg ~160 kbit/s


# ---------------------------------------------------------------- index

def pack_name(entry):
    return os.path.splitext(entry)[0] if entry.lower().endswith(".zip") else entry


def index_packs(source, exclude, log):
    """Every sound file in every pack under `source`: zips and folders."""
    packs = {}
    for entry in sorted(os.listdir(source)):
        full = os.path.join(source, entry)
        name = pack_name(entry)
        if forbidden(entry) or any(squeeze(x) == squeeze(name) or squeeze(name).startswith(squeeze(x)) for x in exclude):
            log("skip  " + entry)
            continue
        files, licences, texts = [], [], []
        if entry.lower().endswith(".zip") and os.path.isfile(full):
            try:
                with zipfile.ZipFile(full) as z:
                    for info in z.infolist():
                        n = info.filename
                        if info.is_dir() or "__MACOSX" in n or os.path.basename(n).startswith("._") or forbidden(n):
                            continue
                        if LICENCE.search(n):
                            licences.append(n)
                            if n.lower().endswith(TEXT_LICENCE):
                                with z.open(info) as f:
                                    texts.append(f.read(LICENCE_BYTES).decode("utf-8", "ignore"))
                        if n.lower().endswith(AUDIO):
                            head = b""
                            if n.lower().endswith(".wav"):
                                with z.open(info) as f:
                                    head = f.read(4096)
                            files.append({"path": n, "bytes": info.file_size,
                                          "seconds": round(guess_seconds(n, info.file_size, head), 3)})
            except (zipfile.BadZipFile, OSError) as e:
                log("cannot read %s: %s" % (entry, e))
                continue
            kind = "zip"
        elif os.path.isdir(full):
            for root, dirs, names in os.walk(full):
                dirs.sort()  # same order on every PC
                for fn in sorted(names):
                    p = os.path.join(root, fn)
                    rel = os.path.relpath(p, full).replace(os.sep, "/")
                    if forbidden(rel) or fn.startswith("._"):
                        continue
                    if LICENCE.search(rel):
                        licences.append(rel)
                        if fn.lower().endswith(TEXT_LICENCE):
                            with open(p, "rb") as f:
                                texts.append(f.read(LICENCE_BYTES).decode("utf-8", "ignore"))
                    if fn.lower().endswith(AUDIO):
                        size = os.path.getsize(p)
                        head = b""
                        if fn.lower().endswith(".wav"):
                            with open(p, "rb") as f:
                                head = f.read(4096)
                        files.append({"path": rel, "bytes": size, "seconds": round(guess_seconds(fn, size, head), 3)})
            kind = "folder"
        else:
            # loose licence files beside the zips (BLEEOOP_Sound_Library_License.pdf, ...)
            continue
        if files:
            packs[name] = {"source": entry, "kind": kind, "files": files, "licences": licences,
                           "licenceText": "\n".join(texts)[:LICENCE_BYTES]}
            log("pack  %-55s %5d sounds" % (name, len(files)))
    return packs


# ---------------------------------------------------------------- matching

MUSIC_WORDS = ("music", "tracks", "trakcs", "tunes", "chiptunes", "piano", "loops", "synthwave", "lofi", "ost", "soundtrack")
EFFECT_WORDS = ("sfx", "sound", "sounds", "effects", "fx")


def is_music_pack(name, info, doc):
    """Music packs never give an effect or an ambience (an ambience must be a
    recording of a place, not a track): named so in the rules' musicPacks /
    effectPacks, else a pack whose name says music, tracks, loops... and not
    sfx or sounds ("Free Fantasy SFX Pack By TomMusic" holds effects), or one
    that carries AlkaKrab's music licence."""
    sq = squeeze(name)
    if any(sq.startswith(squeeze(x)) for x in doc.get("effectPacks", [])):
        return False
    if any(sq.startswith(squeeze(x)) for x in doc.get("musicPacks", [])):
        return True
    words = set(tokens(name))
    if words & set(EFFECT_WORDS):
        return False
    if words & set(MUSIC_WORDS):
        return True
    return any("alkakrab" in squeeze(os.path.basename(x)) for x in info.get("licences", []))


def matches(rule, toks, joined):
    for group in rule.get("all", []):
        if not any(has_word(toks, joined, w) for w in group):
            return False
    return not any(has_word(toks, joined, w) for w in rule.get("not", []))


def pinned(rule, path):
    """The rule's 'files': shell patterns of files it always takes first (fnmatch, case-insensitive)."""
    p = path.lower()
    return any(fnmatch.fnmatchcase(p, pat.lower()) for pat in rule.get("files", []))


def free_licence(licence):
    """Row 28: a licence that lets anyone use, change and hand on the sounds (CC0, CC BY, public domain), not a
    non-commercial one: "SFX CC0, music CC BY-NC 4.0" is free for its sound effects."""
    return bool(FREE_LICENCE.search(licence.upper()))


FREE_LICENCE = re.compile(r"\bCC0\b|PUBLIC DOMAIN|CREATIVE COMMONS ZERO|\bCC[ -]BY(?![ -]?NC)(?:[ -]SA)?\b")


def candidates(rule, defaults, packs, music=frozenset(), free=None):
    lo = rule.get("minSeconds", defaults["minSeconds"])
    hi = rule.get("maxSeconds", defaults["maxSeconds"])
    prefer_packs = [squeeze(p) for p in rule.get("packs", [])]
    only = rule.get("onlyPacks", False)
    out = []
    for pack, info in packs.items():
        if pack in music and not rule.get("music", False):
            continue
        if rule.get("free") and free is not None and pack not in free:
            continue  # row 28: "free": true takes only packs under a free licence (free_licence), or nothing
        pk = squeeze(pack)
        if only and not any(pk.startswith(p) or p.startswith(pk) for p in prefer_packs):
            continue
        for f in info["files"]:
            path = pack + "/" + f["path"]
            # a 'packs' entry is a pack, or a pack and a folder in it ("400 Sounds Pack/UI")
            sq = squeeze(path)
            pack_rank = next((i for i, p in enumerate(prefer_packs) if sq.startswith(p)), None)
            if only and pack_rank is None:
                continue
            pin = pinned(rule, path)
            if not pin and not (lo <= f["seconds"] <= hi):
                continue
            toks = tokens(path)
            joined = " " + " ".join(toks)
            if not pin and not matches(rule, toks, joined):
                continue
            if not pin and rule.get("inName"):
                own = tokens(os.path.basename(f["path"]))
                if not matches({"all": rule.get("all", [])}, own, " " + " ".join(own)):
                    continue
            score = sum(1 for w in rule.get("prefer", []) if has_word(toks, joined, w))
            # words of the rule found in the file's own name count more than in its folders
            name_toks = tokens(os.path.basename(f["path"]))
            name_joined = " " + " ".join(name_toks)
            score += sum(0.5 for g in rule.get("all", []) for w in g if has_word(name_toks, name_joined, w))
            if pack_rank is not None:
                score += 3.0 - 0.3 * pack_rank
            if f["path"].lower().endswith((".wav", ".flac")):
                score += 0.2  # lossless first when a pack ships both
            if pin:
                score += 100.0
            out.append((score, path, pack, f))
    # best first; same score: by name (stable across runs)
    out.sort(key=lambda c: (-c[0], c[1]))
    return out


def same_sound(path):
    """Packs ship one sound several times (WAV/ and OGG/ folders, Mono/ and
    Stereo/, HD and SD, a pack zipped twice): the file name without its
    extension, squeezed, names the sound."""
    return squeeze(os.path.splitext(os.path.basename(path))[0])


def pick(cands, count):
    """The best `count` different sounds, at most half of them from one folder, so the variations differ."""
    chosen, per_folder, sounds = [], {}, set()
    limit = max(1, (count + 1) // 2)
    for c in cands:
        folder = os.path.dirname(c[1])
        if per_folder.get(folder, 0) >= limit and c[0] < 100.0:
            continue
        key = same_sound(c[1])
        if key in sounds:
            continue
        chosen.append(c)
        sounds.add(key)
        per_folder[folder] = per_folder.get(folder, 0) + 1
        if len(chosen) >= count:
            break
    return chosen


def narrow(packs, only=(), skip=()):
    """The packs whose name starts with one of `only` (all, when empty), without the files that match a `skip` pattern."""
    out = {}
    for name, info in packs.items():
        if only and not any(squeeze(name).startswith(squeeze(o)) for o in only):
            continue
        files = [f for f in info["files"]
                 if not any(fnmatch.fnmatchcase((name + "/" + f["path"]).lower(), p.lower()) for p in skip)]
        if files:
            out[name] = dict(info, files=files)
    return out


# ---------------------------------------------------------------- unpacking

def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


# What becomes FLAC on the way out: Ogg always (the decoder's lossless form), WAV too with --flac.
TO_FLAC = [".ogg"]
TRIM = []  # --trim: converted files that match lose their silent tail


def target_name(path):
    """Where a picked file lands under --out (ogg, and with --flac wav, becomes flac)."""
    base, ext = os.path.splitext(path)
    return base + ".flac" if ext.lower() in TO_FLAC else path


def extract(source, packs, picked_paths, out, log):
    ffmpeg = shutil.which("ffmpeg")
    done = 0
    by_pack = {}
    for path in sorted(picked_paths):
        pack, rel = path.split("/", 1)
        by_pack.setdefault(pack, []).append(rel)
    for pack, rels in by_pack.items():
        info = packs[pack]
        src = os.path.join(source, info["source"])
        z = zipfile.ZipFile(src) if info["kind"] == "zip" else None
        try:
            for rel in rels:
                dest = os.path.join(out, pack, target_name(rel))
                if os.path.isfile(dest) and os.path.getsize(dest) > 0:
                    continue
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                data = z.read(rel) if z else read_bytes(os.path.join(src, rel))
                ext = os.path.splitext(rel)[1].lower()
                if ext in TO_FLAC:
                    if not ffmpeg:
                        log("no ffmpeg: cannot convert %s/%s to FLAC (skipped)" % (pack, rel))
                        continue
                    with tempfile.NamedTemporaryFile(suffix=ext, delete=False) as t:
                        t.write(data)
                    try:
                        short = ["-sample_fmt", "s16"] if ext == ".wav" else []
                        if any(fnmatch.fnmatchcase((pack + "/" + rel).lower(), p.lower()) for p in TRIM):
                            short += ["-af", "areverse,silenceremove=start_periods=1:start_threshold=-55dB,areverse"]
                        r = subprocess.run([ffmpeg, "-v", "error", "-y", "-i", t.name, "-c:a", "flac"] + short + [dest],
                                           capture_output=True, text=True, check=False)
                        if r.returncode != 0:
                            log("ffmpeg failed on %s/%s: %s" % (pack, rel, r.stderr.strip()[:200]))
                    finally:
                        os.unlink(t.name)
                else:
                    with open(dest, "wb") as f:
                        f.write(data)
                done += 1
        finally:
            if z:
                z.close()
    return done


def extract_licences(source, packs, out, log):
    pdftotext = shutil.which("pdftotext")
    for pack, info in packs.items():
        if not info["licences"]:
            continue
        src = os.path.join(source, info["source"])
        z = zipfile.ZipFile(src) if info["kind"] == "zip" else None
        try:
            for rel in info["licences"]:
                dest = os.path.join(out, "licences", pack, os.path.basename(rel))
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                data = z.read(rel) if z else read_bytes(os.path.join(src, rel))
                with open(dest, "wb") as f:
                    f.write(data)
                if dest.lower().endswith(".pdf") and pdftotext:
                    subprocess.run([pdftotext, "-layout", dest, dest[:-4] + ".txt"], capture_output=True, check=False)
        finally:
            if z:
                z.close()
    # loose licence files beside the packs
    for entry in sorted(os.listdir(source)):
        full = os.path.join(source, entry)
        if os.path.isfile(full) and LICENCE.search(entry):
            dest = os.path.join(out, "licences", "_loose", entry)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            shutil.copyfile(full, dest)
            if dest.lower().endswith(".pdf") and pdftotext:
                subprocess.run([pdftotext, "-layout", dest, dest[:-4] + ".txt"], capture_output=True, check=False)


# ---------------------------------------------------------------- writing

def yq(s):
    """A YAML double-quoted string."""
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def pack_licence(doc, pack, packs):
    """What the rules' packLicences say about a pack (the first entry whose
    name the pack's name starts with), with the licence files found in it."""
    sq = squeeze(pack)
    info = {}
    for name, entry in doc.get("packLicences", {}).items():
        if name.startswith("//"):
            continue
        if sq.startswith(squeeze(name)):
            info = dict(entry)
            break
    found = ", ".join(os.path.basename(x) for x in packs.get(pack, {}).get("licences", []))
    if "licence" not in info:
        said = FREE_LICENCE.search(packs.get(pack, {}).get("licenceText", "").upper())
        if said:  # row 28 round 2: the pack's own licence file says so
            info["licence"] = "%s (read in %s)" % (said.group(0), found or "its licence file")
    info.setdefault("licence", found or "none inside the pack: say which store it came from before a release")
    info.setdefault("ship", "check")
    return info


def write_mapping(path, events, packs_used, packs, rules, doc):
    lines = [
        "# The engine's sound events and the recordings they play (task 145).",
        "# Written by tools/sounds/map_sounds.py from tools/sounds/sound_rules.json;",
        "# edit freely (a re-run overwrites it). Paths are relative to this folder.",
        "# docs/AUDIO.md \"Sound library\" explains the format. ship: packed = only",
        "# inside a game, cooked (never as loose files); check = say where it came",
        "# from before a release; no = never in a release.",
        "version: 1",
        "packs:",
    ]
    for p in sorted(packs_used):
        lic = pack_licence(doc, p, packs)
        lines.append("  %s:" % yq(p))
        lines.append("    licence: %s" % yq(lic["licence"]))
        lines.append("    ship: %s" % lic["ship"])
        if lic.get("credit"):
            lines.append("    credit: %s" % yq(lic["credit"]))
        if lic.get("note"):
            lines.append("    note: %s" % yq(lic["note"]))
    lines.append("events:")
    for rule in rules:
        ev = rule["event"]
        if ev not in events:
            continue
        e = events[ev]
        lines.append("  %s:" % ev)
        if e.get("borrowed"):
            lines.append("    # no recording of its own in the library: the files of %s" % e["borrowed"])
        lines.append("    files:")
        for f in e["files"]:
            lines.append("      - %s" % yq(target_name(f)))
        if e["heavy"]:
            lines.append("    heavy:")
            for f in e["heavy"]:
                lines.append("      - %s" % yq(target_name(f)))
        if "gain" in rule:
            lines.append("    gain: %s" % rule["gain"])
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")


def credits_text(packs_used, packs, doc):
    """The sound credits a release must carry (CC BY and the packs that ask for it)."""
    lines = []
    for p in sorted(packs_used):
        lic = pack_licence(doc, p, packs)
        if lic.get("credit"):
            lines.append("- %s (%s)" % (lic["credit"], lic["licence"]))
    return lines


def write_credits(path, packs_used, packs, doc):
    lines = credits_text(packs_used, packs, doc)
    out = ["Sound credits", "",
           "Sound effects in this game come from these packs, whose licences ask for credit:", ""]
    out += lines or ["(none of the packs in use asks for credit)"]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")


def write_report(path, rules, results, music, events):
    empty = [r["event"] for r in rules if not results[r["event"]]["files"]]
    borrowed = [(ev, e["borrowed"]) for ev, e in events.items() if e.get("borrowed")]
    out = ["# Sound mapping report", "",
           "Made by tools/sounds/map_sounds.py. %d events, %d with no file (silent in the engine), %d borrowing another event's files." %
           (len(rules), len(empty), len(borrowed)), ""]
    if empty:
        out += ["## Events with no file", "", "Loosen their rule in tools/sounds/sound_rules.json, or name files by hand in sound_events.yaml.", ""]
        for e in empty:
            res = results[e]
            if res.get("unfree"):
                out.append("- `%s`: free packs have none; others do (%s): add the pack to packLicences if its licence is free, or --free-pack NAME" %
                           (e, "; ".join("`%s`" % u[0] for u in res["unfree"])))
            else:
                out.append("- `%s`" % e)
        out.append("")
    if borrowed:
        out += ["## Events with no recording of their own", "", "They play another event's files (the rule's 'fallback'):", ""]
        out += ["- `%s` plays `%s`" % b for b in borrowed] + [""]
    out += ["## Music packs (never used for effects or ambience)", ""]
    out += ["- %s" % m for m in sorted(music)] + [""]
    out += ["## Every event", ""]
    for r in rules:
        res = results[r["event"]]
        out.append("### %s (%d matched)" % (r["event"], res["count"]))
        out.append("")
        for c in res["chosen"]:
            out.append("- picked: `%s` (%.1f s, score %.1f)" % (c[1], c[3]["seconds"], c[0]))
        for c in res["heavy_chosen"]:
            out.append("- heavy: `%s` (%.1f s)" % (c[1], c[3]["seconds"]))
        for c in res["next"]:
            out.append("- next: `%s` (%.1f s, score %.1f)" % (c[1], c[3]["seconds"], c[0]))
        for path_, lic in res.get("unfree", []):
            out.append("- not free, passed over: `%s` (licence: %s)" % (path_, lic))
        out.append("")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")


# What may follow an excluded pack's name for a copy of the same pack: "(1)", "-main", "v2", "copy" (squeezed).
COPY_TAIL = re.compile(r"(\d+|main|master|copy|v\d+|ogg|wav|mp3|flac)*")


def excluded(name, doc):
    """An excluded pack, or a copy of one ("Pack (1)", "pack-main"). Not every pack whose name only starts the same:
    "Sounds" (a loose folder) must not take "Sounds of Megacity" with it (map_sounds removed that track on the PC)."""
    sq = squeeze(name)
    return forbidden(name) or any(sq.startswith(squeeze(x)) and COPY_TAIL.fullmatch(sq[len(squeeze(x)):])
                                  for x in doc.get("excludePacks", []))


def build_mapping(doc, packs, log=lambda _m: None):
    """Picks the files of every event. Returns (results, events, packs used, music packs)."""
    defaults = doc["defaults"]
    rules = doc["rules"]
    packs = {k: v for k, v in packs.items() if not excluded(k, doc)}
    music = {k for k, v in packs.items() if is_music_pack(k, v, doc)}
    free = {k for k in packs if free_licence(pack_licence(doc, k, packs)["licence"])}
    results, events, used = {}, {}, set()
    for r in rules:
        count = r.get("max", defaults["max"])
        cands = candidates(r, defaults, packs, music, free)
        chosen = pick(cands, count)
        heavy_chosen = []
        if "heavy" in r and chosen:
            hr = dict(r)
            hr["all"] = r.get("all", []) + r["heavy"].get("all", [])
            hr.pop("files", None)
            if r["heavy"].get("files"):
                hr["files"] = r["heavy"]["files"]  # the heavy ones' own pins
            heavy_chosen = pick([c for c in candidates(hr, defaults, packs, music, free) if c not in chosen], max(1, count // 2))
        heavy_paths = {c[1] for c in heavy_chosen}
        if heavy_chosen and any(c[1] not in heavy_paths for c in chosen):
            chosen = [c for c in chosen if c[1] not in heavy_paths]  # the loud ones play only for hard hits
        rest = [c for c in cands if c not in chosen and c[1] not in heavy_paths][:5]
        # row 28 round 2: a free rule with nothing says what the other packs have, and under which licence, so one
        # line in packLicences (or --free-pack) settles it, instead of a bare "0 matched"
        unfree = []
        if r.get("free") and not cands:
            unfree = [(c[1], pack_licence(doc, c[2], packs)["licence"]) for c in candidates(r, defaults, packs, music)[:3]]
        results[r["event"]] = {"count": len(cands), "chosen": chosen, "heavy_chosen": heavy_chosen, "next": rest,
                               "files": [c[1] for c in chosen], "unfree": unfree}
        if chosen:
            events[r["event"]] = {"files": [c[1] for c in chosen], "heavy": [c[1] for c in heavy_chosen]}
            used.update(c[2] for c in chosen + heavy_chosen)
        log("%-26s %4d matched, %d picked%s" % (r["event"], len(cands), len(chosen),
                                                  (", %d heavy" % len(heavy_chosen)) if heavy_chosen else ""))
    # An event the library has no recording for plays the nearest one that
    # has (the rule's 'fallback', first that has files), named as such.
    for r in rules:
        if r["event"] in events:
            continue
        for fb in r.get("fallback", []):
            if fb in events and not events[fb].get("borrowed"):
                events[r["event"]] = {"files": list(events[fb]["files"]), "heavy": list(events[fb]["heavy"]), "borrowed": fb}
                log("%-26s plays %s's files (no recording of its own)" % (r["event"], fb))
                break
    return results, events, used, music


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--source", required=True, help="folder of sound packs (zips or folders)")
    ap.add_argument("--out", required=True, help="the engine's assets/sounds folder")
    ap.add_argument("--rules", default=os.path.join(HERE, "sound_rules.json"))
    ap.add_argument("--dry-run", action="store_true", help="pick and report; unpack and write nothing else")
    ap.add_argument("--reindex", action="store_true", help="read the packs again instead of sound_index.json")
    ap.add_argument("--quiet", action="store_true")
    ap.add_argument("--only", action="append", default=[], metavar="NAME", help="only the packs whose name starts with NAME")
    ap.add_argument("--skip", action="append", default=[], metavar="PATTERN", help="never a file whose pack/path matches")
    ap.add_argument("--pins", metavar="FILE", help="JSON {event: [patterns]}: files those events always take")
    ap.add_argument("--flac", action="store_true", help="convert WAV to 16-bit FLAC too")
    ap.add_argument("--trim", action="append", default=[], metavar="PATTERN", help="cut the silent tail of converted files that match")
    ap.add_argument("--free-pack", action="append", default=[], metavar="NAME",
                    help="row 28: count the pack whose name starts with NAME as free (CC0 / CC BY) for this run, as you know its licence")
    a = ap.parse_args()
    if a.flac:
        TO_FLAC.append(".wav")
    TRIM.extend(a.trim)

    log = (lambda _m: None) if a.quiet else (lambda m: print(m, flush=True))
    with open(a.rules, encoding="utf-8") as f:
        rules_doc = json.load(f)
    rules = rules_doc["rules"]
    if a.pins:
        with open(a.pins, encoding="utf-8") as f:
            pins = {k: v for k, v in json.load(f).items() if not k.startswith("//")}
        unknown = sorted(set(pins) - {r["event"] for r in rules})
        if unknown:
            print("--pins names events the rules don't have: " + ", ".join(unknown), file=sys.stderr)
            return 1
        for r in rules:
            if r["event"] in pins:
                r["files"] = pins[r["event"]]
    os.makedirs(a.out, exist_ok=True)

    index_file = os.path.join(a.out, "sound_index.json")
    if os.path.isfile(index_file) and not a.reindex:
        with open(index_file, encoding="utf-8") as f:
            packs = json.load(f)
        log("index: %s (%d packs; --reindex to read the packs again)" % (index_file, len(packs)))
    else:
        packs = index_packs(os.path.expanduser(a.source), rules_doc.get("excludePacks", []), log)
        with open(index_file, "w", encoding="utf-8") as f:
            json.dump(packs, f)
    if packs and not any("licenceText" in v for v in packs.values()):
        log("index: made before map_sounds read licence files: --reindex so packs whose own licence says CC0 / CC BY count as free")
    if a.free_pack:  # row 28 round 2: first, so they win over the rules' own line for the pack
        given = {n: {"licence": "CC0 or CC BY (--free-pack, this run)", "ship": "check"} for n in a.free_pack}
        rules_doc["packLicences"] = {**given, **{k: v for k, v in rules_doc.get("packLicences", {}).items() if k not in given}}
    packs = narrow(packs, a.only, a.skip)
    if not packs:
        print("No sound packs found in " + a.source, file=sys.stderr)
        return 1

    results, events, used, music = build_mapping(rules_doc, packs, log)
    write_report(os.path.join(a.out, "sound_mapping_report.md"), rules, results, music, events)
    if a.dry_run:
        log("dry run: report in " + os.path.join(a.out, "sound_mapping_report.md"))
        return 0
    # Files unpacked earlier from a pack that is now excluded (the
    # AI-generated free-ambience-loops-audio) go: nothing may play them.
    for name in sorted(packs):
        folder = os.path.join(a.out, name)
        if excluded(name, rules_doc) and os.path.isdir(folder) and not os.path.islink(folder):
            shutil.rmtree(folder)
            log("removed %s (an excluded pack)" % folder)
    all_paths = {p for e in events.values() for p in e["files"] + e["heavy"]}
    n = extract(os.path.expanduser(a.source), packs, all_paths, a.out, log)
    extract_licences(os.path.expanduser(a.source), {k: v for k, v in packs.items() if k in used}, a.out, log)
    write_mapping(os.path.join(a.out, "sound_events.yaml"), events, used, packs, rules, rules_doc)
    write_credits(os.path.join(a.out, "SOUND_CREDITS.txt"), used, packs, rules_doc)
    own = sum(1 for e in events.values() if not e.get("borrowed"))
    log("unpacked %d new files; %d events mapped of %d (%d with their own recordings); mapping: %s" %
        (n, len(events), len(rules), own, os.path.join(a.out, "sound_events.yaml")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
