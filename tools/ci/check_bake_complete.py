#!/usr/bin/env python3
"""check_bake_complete.py (G121): a game must not be able to load an asset its bake did not pack.

    python3 tools/ci/check_bake_complete.py              # every game and demo with an assets/MANIFEST.md; exit 1 on a new gap
    python3 tools/ci/check_bake_complete.py games/racing # one project
    python3 tools/ci/check_bake_complete.py --update     # write the baseline (tools/ci/bake_complete_baseline.json)

The bake is tools/project/gather_assets.py: it copies the models, pictures and sounds a project names into its assets/ and
writes assets/MANIFEST.md ("Copied here", "Named but not found"). A friend's download carries only what the manifest copied.
This checks, with no art and no build (the manifests are in git), three kinds of gap per project:

  1. named, not baked: a name in the project's code/data that looks like an asset (a file with a model, picture or sound
     extension, or an SM_/SK_/SKM_ model name) is neither in "Copied here" nor in the project's assets/MISSING_OK.txt (names that are
     made at run time or downloaded on purpose; one per line, a "#" starts a comment).
  2. built at run time: a name put together in code ("SM_Prop_" .. kind, "Foo_%02d.png", "x" + ".fbx") cannot be found by reading
     strings, so the bake would miss what it names. The site must be covered by assets/EXTRA.txt (names or globs that
     gather_assets always copies: "SM_Prop_*", one per line) or listed in assets/RUNTIME_OK.txt ("file.lua: prefix  # why").
  3. promised, not baked: every EXTRA.txt entry must have at least one match in "Copied here".

Gaps that exist today are in tools/ci/bake_complete_baseline.json (a count per project and kind); the check fails when a count
grows or a project not in it has any, and says when one can be lowered (the same ratchet as gen_cpp_api.py --ratchet).
"""
import fnmatch
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BASELINE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "bake_complete_baseline.json")

EXT = (".glb", ".gltf", ".fbx", ".obj", ".dae", ".mtl", ".bvh", ".anim", ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".ktx2", ".wav", ".ogg",
       ".flac", ".mp3", ".vrm", ".kka", ".kkm")
SOURCE = (".cpp", ".h", ".lua", ".rml", ".rcss", ".json", ".yaml", ".yml")  # .md names examples, not assets (gather_assets reads it too; here it is skipped)
STR = re.compile(r'"([^"\n\\]{3,200})"|\'([^\'\n\\]{3,200})\'')
MODEL_NAME = re.compile(r"^(?:SM|SK|SKM)_[A-Za-z0-9_]+$")
# A name built at run time: a literal that is the start of a file name or path followed by a join, or one that ends in an
# extension and starts with a join, or a format string with a field inside an asset file name.
PREFIX_JOIN = re.compile(r'["\']((?:SM|SK|SKM|FX|POLYGON)_[A-Za-z0-9_]*|[A-Za-z0-9_\-./]*[/_])["\']\s*(?:\.\.|\+)\s*[A-Za-z_(]')
EXT_JOIN = re.compile(r'(?:\.\.|\+)\s*["\']\.?[A-Za-z0-9_]*\.(?:' + "|".join(e[1:] for e in EXT) + r')["\']')
FORMAT_NAME = re.compile(r'["\'][A-Za-z0-9_\-./]*%[0-9]*[sd][A-Za-z0-9_\-./]*\.(?:' + "|".join(e[1:] for e in EXT) + r')["\']')


# A shot list for a test run ("200:a.png,420:b.png": frame, then the picture file to write), never an asset to bake.
SHOT_LIST = re.compile(r"^\s*\d+\s*:[^,]+(?:,\s*\d+\s*:[^,]+)*\s*$")


def strip_comments(text, path):
    """The text with its comments blanked out (newlines kept, so line numbers stay): Lua -- and --[[ ]], C/C++ // and
    /* */. A string's contents stay as they are (a "--" or "//" inside one is not a comment). A comment's example (KD's
    tests/tipper.lua: -- tests/run.sh tipper 900 --shots "200:a.png,...") is a note, not a name the game loads."""
    lua = path.endswith(".lua")
    cpp = path.endswith((".cpp", ".h"))
    if not lua and not cpp:
        return text
    out, i, n = [], 0, len(text)

    def blank(a, b):
        out.append("".join(c if c == "\n" else " " for c in text[a:b]))

    while i < n:
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
            continue
        if lua and text.startswith("[[", i) or lua and re.match(r"\[=+\[", text[i:i + 8] or ""):
            m = re.match(r"\[(=*)\[", text[i:])
            close = "]" + m.group(1) + "]"
            j = text.find(close, i + len(m.group(0)))
            j = n if j < 0 else j + len(close)
            out.append(text[i:j])  # a long string: kept
            i = j
            continue
        if lua and text.startswith("--", i):
            m = re.match(r"--\[(=*)\[", text[i:])
            if m:
                close = "]" + m.group(1) + "]"
                j = text.find(close, i + len(m.group(0)))
                j = n if j < 0 else j + len(close)
            else:
                j = text.find("\n", i)
                j = n if j < 0 else j
            blank(i, j)
            i = j
            continue
        if cpp and text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
            continue
        if cpp and text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            blank(i, j)
            i = j
            continue
        out.append(c)
        i += 1
    return "".join(out)


def read_lines(path):
    if not os.path.isfile(path):
        return []
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if line:
                out.append(line)
    return out


def manifest(project):
    """(copied basenames and stems, not-found names) from assets/MANIFEST.md, lower case; None when there is no manifest."""
    path = os.path.join(project, "assets", "MANIFEST.md")
    if not os.path.isfile(path):
        return None
    copied, missing, section = set(), set(), ""
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("## "):
                section = line[3:].strip().lower()
                continue
            m = re.match(r"^- `(.+?)`", line)
            if not m:
                continue
            name = m.group(1).replace("\\", "/")
            base = os.path.basename(name).lower()
            if section.startswith("copied"):
                copied.add(base)
                copied.add(os.path.splitext(base)[0])
                copied.add(name.lower())
            elif section.startswith("named but not found"):
                missing.add(base)
                missing.add(name.lower())
    return copied, missing


def source_files(project):
    skip = os.path.abspath(os.path.join(project, "assets"))
    for dp, dn, fn in os.walk(project):
        dn[:] = [d for d in dn if not d.startswith(".") and d not in ("build", "node_modules")]
        if os.path.abspath(dp).startswith(skip):
            continue
        for f in fn:
            if f.endswith(SOURCE):
                yield os.path.join(dp, f)


def asset_like(name):
    base = os.path.basename(name.replace("\\", "/")).lower()
    if len(base) < 3 or base.startswith("."):
        return None
    if base.endswith(EXT):
        return base
    if MODEL_NAME.match(os.path.basename(name)):
        return base
    return None


def check_project(project):
    """{"unbaked": [...], "runtime": [...], "promised": [...]}: one text line per gap."""
    gaps = {"unbaked": [], "runtime": [], "promised": []}
    mani = manifest(project)
    if mani is None:
        return None
    copied, missing = mani
    ok = {l.lower() for l in read_lines(os.path.join(project, "assets", "MISSING_OK.txt"))}
    ignore = {l.lower() for l in read_lines(os.path.join(project, "assets", "IGNORE.txt"))}  # gather_assets' own: examples in comments
    extra = read_lines(os.path.join(project, "assets", "EXTRA.txt"))
    runtime_ok = read_lines(os.path.join(project, "assets", "RUNTIME_OK.txt"))
    seen = set()
    for path in source_files(project):
        rel = os.path.relpath(path, project).replace("\\", "/")
        with open(path, encoding="utf-8", errors="replace") as f:
            text = strip_comments(f.read(), path)
        for m in STR.finditer(text):
            name = m.group(1) or m.group(2)
            if SHOT_LIST.match(name):
                continue  # a test's --shots list: pictures the run writes, not assets
            base = asset_like(name)
            if not base or base in ignore or name.lower() in ignore or "*" in name or "%" in name or "{" in name:
                continue
            if base in copied or os.path.splitext(base)[0] in copied or name.lower() in copied:
                continue
            if base in ok or name.lower() in ok or os.path.splitext(base)[0] in ok:
                continue
            if any(fnmatch.fnmatch(base, g.lower()) or fnmatch.fnmatch(name.lower(), g.lower()) for g in extra):
                continue
            if base in seen:
                continue
            seen.add(base)
            where = "named in %s%s" % (rel, "" if base in missing or name.lower() in missing else " (not in the manifest at all)")
            gaps["unbaked"].append("%s: %s" % (name, where))
        # Names put together at run time.
        for pattern in (PREFIX_JOIN, EXT_JOIN, FORMAT_NAME):
            for m in pattern.finditer(text):
                site = m.group(1) if pattern is PREFIX_JOIN and m.groups() else m.group(0)
                line = text.count("\n", 0, m.start()) + 1
                lit = site if pattern is PREFIX_JOIN else ""  # an extension join or a format string has no usable start
                if pattern is PREFIX_JOIN and not re.match(r"^(?:SM|SK|SKM|FX|POLYGON)_", lit) and not re.search(
                        r"(?:assets|models|textures|sounds|audio|sprites|impostors)/", lit):
                    continue  # a folder path joined to a name that is not obviously art: not an asset name
                covered = bool(extra) if not lit else any(
                    lit.lower().startswith(g.lower().split("*")[0]) or g.lower().split("*")[0].startswith(lit.lower()) for g in extra)
                waived = any(l.lower().startswith("%s:" % rel.lower()) and lit.lower().startswith(l.split(":", 1)[1].strip().lower())
                             for l in runtime_ok)
                if not covered and not waived:
                    gaps["runtime"].append("%s:%d builds an asset name at run time (%s): list its names in assets/EXTRA.txt or waive it in "
                                           "assets/RUNTIME_OK.txt" % (rel, line, lit or site))
    for g in extra:
        pattern = g.lower()
        if not any(fnmatch.fnmatch(c, pattern) or fnmatch.fnmatch(os.path.splitext(c)[0], pattern) for c in copied):
            gaps["promised"].append("%s is in EXTRA.txt but nothing in the manifest matches it (run gather_assets, or the pack is missing)" % g)
    for kind in gaps:
        gaps[kind] = sorted(set(gaps[kind]))
    return gaps


def projects(only):
    if only:
        return [os.path.normpath(os.path.join(ROOT, p)) for p in only]
    out = []
    for top in ("games", "demos"):
        base = os.path.join(ROOT, top)
        for name in sorted(os.listdir(base)) if os.path.isdir(base) else []:
            if os.path.isfile(os.path.join(base, name, "assets", "MANIFEST.md")):
                out.append(os.path.join(base, name))
    return out


def main(argv):
    update = "--update" in argv
    only = [a for a in argv if not a.startswith("--")]
    counts, details = {}, {}
    for project in projects(only):
        gaps = check_project(project)
        if gaps is None:
            print("%s: no assets/MANIFEST.md (run tools/project/gather_assets.py)" % os.path.relpath(project, ROOT))
            continue
        key = os.path.relpath(project, ROOT).replace("\\", "/")
        counts[key] = {k: len(v) for k, v in gaps.items() if v}
        details[key] = gaps
    if update:
        with open(BASELINE, "w", encoding="utf-8") as f:
            json.dump({k: v for k, v in sorted(counts.items()) if v}, f, indent=1, sort_keys=True)
            f.write("\n")
        print("check_bake_complete: baseline written for %d project(s) with gaps" % sum(1 for v in counts.values() if v))
        return 0
    base = {}
    if os.path.isfile(BASELINE):
        with open(BASELINE, encoding="utf-8") as f:
            base = json.load(f)
    worse, better = [], []
    for key, got in counts.items():
        allowed = base.get(key, {})
        for kind in ("unbaked", "runtime", "promised"):
            n, a = got.get(kind, 0), allowed.get(kind, 0)
            if n > a:
                worse.append((key, kind, n, a))
            elif n < a and not only:
                better.append((key, kind, n, a))
    for key, kind, n, a in worse:
        print("%s: %d %s gap(s), the baseline allows %d:" % (key, n, kind, a))
        for line in details[key][kind][:20]:
            print("    " + line)
    for key, kind, n, a in better:
        print("%s: %s gaps fell from %d to %d: run --update to lower the baseline" % (key, kind, a, n))
    total = sum(sum(v.values()) for v in counts.values())
    print("check_bake_complete: %d project(s), %d known gap(s), %s" % (len(counts), total, "FAILED" if worse else "ok"))
    return 1 if worse else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
