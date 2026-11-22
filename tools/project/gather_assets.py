#!/usr/bin/env python3
"""Copies every model, animation, texture and sound a project names into its own assets/ folder (task 223c).

    python3 tools/project/gather_assets.py games/racing [--dry] [--search DIR ...]
    python3 tools/project/gather_assets.py --find wolf idle            # which files have these words in their name
    python3 tools/project/gather_assets.py games/racing --add Wolf_Idle SK_Chr_Dog_01   # pull these by name into a project

Reads the project's C++, Lua, RML and data files and takes every quoted string that names an asset: a path ending in a model,
animation, texture or sound extension, or a bare name (SK_Chr_Dog_01) that is the name of one such file. Each is looked up BY NAME
under the search folders (default: <repo>/assets, $KKE_ASSETS_DIR, <repo>/assets/synty, <repo>/assets/animations and the project
itself), the whole tree below each, so a pack's own folder layout does not matter; a path that matches the end of a found path wins
over a same-named file elsewhere. Found files are copied to assets/ keeping their path relative to the folder they were found in. assets/MANIFEST.md lists what was copied and what was named but not found (generated or
downloaded at run time, or in a pack this machine doesn't have). Existing copies are left alone.
"""
import argparse, os, re, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXT = (".glb", ".gltf", ".fbx", ".obj", ".bvh", ".anim", ".png", ".jpg", ".jpeg", ".ktx2", ".wav", ".ogg", ".flac", ".mp3", ".vrm", ".kka", ".kkm")
STR = re.compile(r'"([^"\n\\]{3,200})"')


def index_roots(roots):
    """{lower-case file name: [paths]} and {lower-case stem: [paths]} for every asset file below the roots."""
    by_name, by_stem = {}, {}
    seen = set()
    every = by_name.setdefault("\0all", [])
    for r in roots:
        if not os.path.isdir(r):
            continue
        for dp, dn, fn in os.walk(r, followlinks=True):
            real = os.path.realpath(dp)
            if real in seen:
                dn[:] = []
                continue
            seen.add(real)
            for f in fn:
                if f.lower().endswith(EXT):
                    p = os.path.join(dp, f)
                    by_name.setdefault(f.lower(), []).append((r, p))
                    every.append((r, p))
                    by_name.setdefault("\0loose:" + loose(f), []).append((r, p))
                    by_stem.setdefault(os.path.splitext(f)[0].lower(), []).append((r, p))
    return by_name, by_stem


def loose(name):
    """A file name as the engine's clip finder reads it: letters and digits only, lower case, a browser's trailing " (1)" dropped
    ("Hanging Idle (1).fbx" and "Hanging_Idle.fbx" are both "hangingidle"; "Hanging Idle 2.fbx" stays "hangingidle2")."""
    stem = re.sub(r"\s*\(\d+\)$", "", os.path.splitext(name)[0])
    return re.sub(r"[^a-z0-9]", "", stem.lower())


def glob_hits(every, pattern):
    """Every indexed file whose path ends like the glob (`*` any name part, `{var}` any folder part), for names such as
    {forest}/Wolf/Anims/*.FBX that name a whole folder of animations."""
    rx = re.compile(re.sub(r"\\\{[^}]*\\\}", ".*", re.escape(pattern.replace("\\", "/").lower())).replace(r"\*", "[^/]*") + "$")
    return [(r, p) for r, p in every if rx.search(p.replace("\\", "/").lower())]


def pick(cands, wanted):
    """The candidate whose path ends with the wanted path; else the first."""
    w = wanted.replace("\\", "/").lstrip("./").lower()
    for r, p in cands:
        if p.replace("\\", "/").lower().endswith(w):
            return r, p
    return cands[0]


def words_match(path, words):
    """True when every word is in the file's name, in any spelling (case, spaces, underscores and dashes do not matter)."""
    flat = loose(os.path.basename(path))
    return all(loose(w) in flat for w in words)


def find_by_name(every, words, limit=60):
    """The indexed files whose name holds all the words, shortest names first (the closest match on top)."""
    hits = sorted({p: r for r, p in every if words_match(p, words)}.items(), key=lambda kv: (len(os.path.basename(kv[0])), kv[0]))
    return hits[:limit], len(hits)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project", nargs="?")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--search", nargs="*", default=[])
    ap.add_argument("--find", nargs="+", metavar="WORD", help="list the asset files whose name has all these words (no project needed)")
    ap.add_argument("--add", nargs="+", metavar="NAME", help="copy these models or animations, by name, into the project's assets/")
    a = ap.parse_args()
    if not a.project and not a.find:
        ap.error("name a project (games/racing) or use --find WORD...")
    proj = os.path.join(ROOT, a.project or "")
    roots = [os.path.join(ROOT, "assets"), os.path.join(ROOT, "assets", "synty"), os.path.join(ROOT, "assets", "animations")]
    if os.environ.get("KKE_ASSETS_DIR"):
        roots.append(os.environ["KKE_ASSETS_DIR"])
    roots += [os.path.abspath(s) for s in a.search] + [proj]
    by_name, by_stem = index_roots(roots)
    if a.find:
        hits, total = find_by_name(by_name["\0all"], a.find)
        for p, r in hits:
            print("%s  (%.1f KB)" % (os.path.relpath(p, r) if r else p, os.path.getsize(p) / 1024))
        print("%d file(s) match%s" % (total, "" if total <= len(hits) else ", the first %d shown" % len(hits)))
        return
    dest = os.path.join(proj, "assets")
    if a.add:
        copied = 0
        for n in a.add:
            base = os.path.basename(n.replace("\\", "/")).lower()
            cands = by_name.get(base) or by_stem.get(base) or by_name.get("\0loose:" + loose(base)) or [
                (r, p) for r, p in by_name["\0all"] if words_match(p, re.split(r"[\s_\-]+", os.path.splitext(base)[0]))]
            if not cands:
                print("not found:", n)
                continue
            root, hit = pick(cands, n)
            target = os.path.join(dest, os.path.relpath(hit, root))
            if not a.dry and os.path.abspath(hit) != os.path.abspath(target):
                os.makedirs(os.path.dirname(target), exist_ok=True)
                if not os.path.exists(target):
                    shutil.copy2(hit, target)
            print("%s -> %s" % (n, os.path.relpath(target, ROOT)))
            copied += 1
        print("%d of %d added%s" % (copied, len(a.add), " (dry run)" if a.dry else ""))
        return
    names = set()
    for dp, dn, fn in os.walk(proj):
        if os.path.abspath(dp).startswith(os.path.abspath(dest)):
            continue
        for f in fn:
            if f.endswith((".cpp", ".h", ".lua", ".rml", ".rcss", ".json", ".yaml", ".yml", ".md")):
                for m in STR.finditer(open(os.path.join(dp, f), encoding="utf-8", errors="replace").read()):
                    names.add(m.group(1))
    # assets/IGNORE.txt: names that only appear as examples in docs and code comments (one per line).
    ignore = set()
    ignore_file = os.path.join(dest, "IGNORE.txt")
    if os.path.exists(ignore_file):
        ignore = {l.strip().lower() for l in open(ignore_file, encoding="utf-8") if l.strip() and not l.startswith("#")}
    found, missing = [], []
    for n in sorted(names):
        base = os.path.basename(n.replace("\\", "/")).lower()
        if len(base) < 3 or base.startswith(".") or base in ignore or n.lower() in ignore:
            continue
        if "*" in n:
            if not n.lower().endswith(EXT) or n.startswith(("dir/", "./")):
                continue
            hits = glob_hits(by_name["\0all"], n)
            if not hits:
                missing.append(n)
            for root, hit in hits:
                rel = os.path.relpath(hit, root)
                target = os.path.join(dest, rel)
                if os.path.abspath(hit) != os.path.abspath(target) and not a.dry:
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    if not os.path.exists(target):
                        shutil.copy2(hit, target)
                found.append((rel, os.path.getsize(hit)))
            continue
        cands = by_name.get(base) if base.endswith(EXT) else by_stem.get(base)
        if not cands and base.endswith(EXT):
            cands = by_name.get("\0loose:" + loose(base))
        if not cands:
            if base.endswith(EXT):
                missing.append(n)
            continue
        root, hit = pick(cands, n)
        rel = os.path.relpath(hit, root)
        target = os.path.join(dest, rel)
        if os.path.abspath(hit) != os.path.abspath(target) and not a.dry:
            os.makedirs(os.path.dirname(target), exist_ok=True)
            if not os.path.exists(target):
                shutil.copy2(hit, target)
        found.append((rel, os.path.getsize(hit)))
    lines = ["# Assets this project uses", "", "Made by `tools/project/gather_assets.py`.", "", "## Copied here (%d)" % len(found), ""]
    lines += ["- `%s` (%.1f KB)" % (n, s / 1024) for n, s in found] or ["(none found on this machine)"]
    lines += ["", "## Named but not found (%d)" % len(missing), "", "Made at run time, downloaded by `kke_assets`, or in a pack this machine doesn't have.", ""]
    lines += ["- `%s`" % n for n in missing]
    print("%s: %d copied/found, %d not found" % (a.project, len(found), len(missing)))
    if a.dry:
        for n in missing[:40]:
            print("  not found:", n)
    if not a.dry:
        os.makedirs(dest, exist_ok=True)
        open(os.path.join(dest, "MANIFEST.md"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


main()
