#!/usr/bin/env python3
"""Builds the engine's sound mapping from a folder of sound packs (task 145).

    python3 tools/sounds/map_sounds.py --source ~/Server-Media/Kees/GameDev \\
        --out assets/sounds                       (index, pick, unpack, write)
    python3 tools/sounds/map_sounds.py --source ... --out ... --dry-run
                                                  (index and pick only: read the report)

The packs (zips, or folders already unpacked) stay where they are: only
the files picked for an event are unpacked, into --out/<pack>/..., so a
library of thousands of sounds costs a few hundred MB on this machine and
reads only those files from a network share. Ogg files are converted to
FLAC on the way (ffmpeg): the engine's decoder reads WAV, FLAC and MP3.

What it writes into --out (all of it ignored by git: the packs are paid
or licensed, docs/AUDIO.md "Sound library"):

  sound_events.yaml        the mapping the engine loads (kke::SoundLibrary);
                           edit it by hand freely, a re-run overwrites it
  sound_mapping_report.md  per event: the files picked, the next best, how
                           many matched; events with nothing are listed first
  sound_index.json         every sound in every pack with its length (a
                           cache: --reindex reads the packs again)
  licences/<pack>/...      each pack's licence and readme files, for the
                           licence check (pdftotext makes a .txt beside a PDF)

The rules (which words make a file fit an event) are in
tools/sounds/sound_rules.json. A folder whose name says SILENT HILL is
never read: it is a rip of a commercial game (TASKS.md task 145).
"""

import argparse
import io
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


def squeeze(s):
    return re.sub(r"[^a-z0-9]", "", s.lower())


def forbidden(path):
    """Same test as kke::SoundLibrary::isForbidden."""
    return "silenthill" in squeeze(path)


def tokens(path):
    """'Essentials/Impacts/MetalHit_Heavy-01.wav' -> ['essentials', 'impacts', 'metal', 'hit', 'heavy', '01', 'wav']"""
    s = re.sub(r"([a-z])([A-Z])", r"\1 \2", path)
    return [t for t in re.split(r"[^a-zA-Z0-9]+", s.lower()) if t]


def has_word(toks, joined, word):
    """A rule word in a path: several words as a phrase, a short word whole, a longer one inside a word."""
    word = word.lower()
    if " " in word:
        return (" " + word) in joined
    if len(word) <= 3:
        return word in toks
    return any(word in t for t in toks)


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
        files, licences = [], []
        if entry.lower().endswith(".zip") and os.path.isfile(full):
            try:
                with zipfile.ZipFile(full) as z:
                    for info in z.infolist():
                        n = info.filename
                        if info.is_dir() or "__MACOSX" in n or os.path.basename(n).startswith("._") or forbidden(n):
                            continue
                        if LICENCE.search(n):
                            licences.append(n)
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
            packs[name] = {"source": entry, "kind": kind, "files": files, "licences": licences}
            log("pack  %-55s %5d sounds" % (name, len(files)))
    return packs


# ---------------------------------------------------------------- matching

def matches(rule, toks, joined):
    for group in rule.get("all", []):
        if not any(has_word(toks, joined, w) for w in group):
            return False
    return not any(has_word(toks, joined, w) for w in rule.get("not", []))


def candidates(rule, defaults, packs):
    lo = rule.get("minSeconds", defaults["minSeconds"])
    hi = rule.get("maxSeconds", defaults["maxSeconds"])
    prefer_packs = [squeeze(p) for p in rule.get("packs", [])]
    out = []
    for pack, info in packs.items():
        pk = squeeze(pack)
        pack_rank = next((i for i, p in enumerate(prefer_packs) if pk.startswith(p)), None)
        for f in info["files"]:
            if not (lo <= f["seconds"] <= hi):
                continue
            path = pack + "/" + f["path"]
            toks = tokens(path)
            joined = " " + " ".join(toks)
            if not matches(rule, toks, joined):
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
            out.append((score, path, pack, f))
    # best first; same score: spread over packs, then by name (stable across runs)
    out.sort(key=lambda c: (-c[0], c[1]))
    return out


def pick(cands, count):
    """The best `count`, at most half of them from one folder, so the variations differ."""
    chosen, per_folder = [], {}
    limit = max(1, (count + 1) // 2)
    for c in cands:
        folder = os.path.dirname(c[1])
        if per_folder.get(folder, 0) >= limit:
            continue
        # a pack shipping the same sound as .wav and .ogg: keep one
        stem = os.path.splitext(c[1])[0]
        if any(os.path.splitext(x[1])[0] == stem for x in chosen):
            continue
        chosen.append(c)
        per_folder[folder] = per_folder.get(folder, 0) + 1
        if len(chosen) >= count:
            break
    return chosen


# ---------------------------------------------------------------- unpacking

def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


def target_name(path):
    """Where a picked file lands under --out (ogg becomes flac)."""
    base, ext = os.path.splitext(path)
    return base + ".flac" if ext.lower() == ".ogg" else path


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
                if rel.lower().endswith(".ogg"):
                    if not ffmpeg:
                        log("no ffmpeg: cannot convert %s/%s to FLAC (skipped)" % (pack, rel))
                        continue
                    with tempfile.NamedTemporaryFile(suffix=".ogg", delete=False) as t:
                        t.write(data)
                    try:
                        r = subprocess.run([ffmpeg, "-v", "error", "-y", "-i", t.name, "-c:a", "flac", dest],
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


def write_mapping(path, events, packs_used, packs, rules):
    lines = [
        "# The engine's sound events and the recordings they play (task 145).",
        "# Written by tools/sounds/map_sounds.py from tools/sounds/sound_rules.json;",
        "# edit freely (a re-run overwrites it). Paths are relative to this folder.",
        "# docs/AUDIO.md \"Sound library\" explains the format.",
        "version: 1",
        "packs:",
    ]
    for p in sorted(packs_used):
        lic = ", ".join(os.path.basename(x) for x in packs[p]["licences"]) or "none inside the pack: check before shipping"
        lines.append("  %s:" % yq(p))
        lines.append("    licence: %s" % yq(lic))
        lines.append("    ship: check")
    lines.append("events:")
    for rule in rules:
        ev = rule["event"]
        if ev not in events:
            continue
        e = events[ev]
        lines.append("  %s:" % ev)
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


def write_report(path, rules, results):
    empty = [r["event"] for r in rules if not results[r["event"]]["files"]]
    out = ["# Sound mapping report", "",
           "Made by tools/sounds/map_sounds.py. %d events, %d with no file (silent in the engine)." % (len(rules), len(empty)), ""]
    if empty:
        out += ["## Events with no file", "", "Loosen their rule in tools/sounds/sound_rules.json, or name files by hand in sound_events.yaml.", ""]
        out += ["- `%s`" % e for e in empty] + [""]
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
        out.append("")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--source", required=True, help="folder of sound packs (zips or folders)")
    ap.add_argument("--out", required=True, help="the engine's assets/sounds folder")
    ap.add_argument("--rules", default=os.path.join(HERE, "sound_rules.json"))
    ap.add_argument("--dry-run", action="store_true", help="pick and report; unpack and write nothing else")
    ap.add_argument("--reindex", action="store_true", help="read the packs again instead of sound_index.json")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()

    log = (lambda _m: None) if a.quiet else (lambda m: print(m, flush=True))
    with open(a.rules, encoding="utf-8") as f:
        rules_doc = json.load(f)
    defaults = rules_doc["defaults"]
    rules = rules_doc["rules"]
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
    if not packs:
        print("No sound packs found in " + a.source, file=sys.stderr)
        return 1

    results, events, used = {}, {}, set()
    for r in rules:
        count = r.get("max", defaults["max"])
        cands = candidates(r, defaults, packs)
        chosen = pick(cands, count)
        heavy_chosen = []
        if "heavy" in r and chosen:
            hr = dict(r)
            hr["all"] = r.get("all", []) + r["heavy"].get("all", [])
            heavy_chosen = pick([c for c in candidates(hr, defaults, packs) if c not in chosen], max(1, count // 2))
        heavy_paths = {c[1] for c in heavy_chosen}
        if heavy_chosen and any(c[1] not in heavy_paths for c in chosen):
            chosen = [c for c in chosen if c[1] not in heavy_paths]  # the loud ones play only for hard hits
        rest = [c for c in cands if c not in chosen and c[1] not in heavy_paths][:5]
        results[r["event"]] = {"count": len(cands), "chosen": chosen, "heavy_chosen": heavy_chosen, "next": rest,
                               "files": [c[1] for c in chosen]}
        if chosen:
            events[r["event"]] = {"files": [c[1] for c in chosen], "heavy": [c[1] for c in heavy_chosen]}
            used.update(c[2] for c in chosen + heavy_chosen)
        log("%-26s %4d matched, %d picked%s" % (r["event"], len(cands), len(chosen),
                                                  (", %d heavy" % len(heavy_chosen)) if heavy_chosen else ""))

    write_report(os.path.join(a.out, "sound_mapping_report.md"), rules, results)
    if a.dry_run:
        log("dry run: report in " + os.path.join(a.out, "sound_mapping_report.md"))
        return 0
    all_paths = {p for e in events.values() for p in e["files"] + e["heavy"]}
    n = extract(os.path.expanduser(a.source), packs, all_paths, a.out, log)
    extract_licences(os.path.expanduser(a.source), packs, a.out, log)
    write_mapping(os.path.join(a.out, "sound_events.yaml"), events, used, packs, rules)
    log("unpacked %d new files; %d events mapped of %d; mapping: %s" %
        (n, len(events), len(rules), os.path.join(a.out, "sound_events.yaml")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
