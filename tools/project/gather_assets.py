#!/usr/bin/env python3
"""Copies every model, animation, texture and sound a project names into its own assets/ folder (task 223c).

    python3 tools/project/gather_assets.py games/racing [--dry] [--search DIR ...]
    python3 tools/project/gather_assets.py --find wolf idle            # which files have these words in their name
    python3 tools/project/gather_assets.py games/racing --add Wolf_Idle SK_Chr_Dog_01   # pull these by name into a project

Reads the project's C++, Lua, RML and data files and takes every quoted string that names an asset: a path ending in a model,
animation, texture or sound extension, or a bare name (SK_Chr_Dog_01) that is the name of one such file. Each is looked up BY NAME
under the search folders (default: <repo>/assets, $KHY_ASSETS_DIR, <repo>/assets/synty, <repo>/assets/animations and the project
itself), the whole tree below each, so a pack's own folder layout does not matter; a path that matches the end of a found path wins
over a same-named file elsewhere. Found files are copied to assets/ keeping their path relative to the folder they were found in. assets/MANIFEST.md lists what was copied and what was named but not found (generated or
downloaded at run time, or in a pack this machine doesn't have). Existing copies are left alone.

When a bare name is in more than one pack (SM_Prop_Crate_01 is in 15 Synty packs), the pick is, in order (TD-24):
  1. a pack-qualified name, "POLYGON_Construction/SM_Prop_Crate_01": every folder named must be in the found path;
  2. the pack named on the same line as the file in the project's docs/ASSETS.md;
  3. any pack the project's docs/ASSETS.md names;
  4. else the first match, with a warning that lists the packs, so the name can be qualified.
assets/EXTRA.txt lists names or globs a project builds at run time ("SM_Prop_Rock_*"); they are copied like named ones. tools/ci/check_bake_complete.py (G121) fails a
project whose code names or builds an asset its manifest did not pack.
A copied model brings the textures it names (an .obj's .mtl and its maps; texture file names inside .fbx, .gltf and .dae),
taken from the same pack folder when the name is in several. A model from a pack with a MaterialList_*.txt (Synty) also brings
that list, the images it names for the model and the pack's first atlas (..._Texture_01, ..._Texture_01_A): the FBX often names a
file the pack does not ship, and the engine then takes the look from the list or the atlas, inside the project only.
When khy_impostor is built (build*/bin/tools, or $KHY_IMPOSTOR), a copied model also brings every picture the engine itself draws
it with (khy_impostor --list-textures: the pack's atlas, a tree's leaf and bark pictures, also for packs with no MaterialList),
so a project's copy looks as it does from the shared packs (b68: the town's forest trees came without theirs and drew grey).
"""
import argparse, glob, os, re, shutil, subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXT = (".glb", ".gltf", ".fbx", ".obj", ".dae", ".mtl", ".bvh", ".anim", ".png", ".jpg", ".jpeg", ".tga", ".bmp", ".ktx2", ".wav", ".ogg",
       ".flac", ".mp3", ".vrm", ".kka", ".kkm")
TEX = (".png", ".jpg", ".jpeg", ".tga", ".bmp", ".ktx2")
MODEL = (".fbx", ".obj", ".gltf", ".dae")
TEXREF = re.compile(rb"[A-Za-z0-9_\-. /\\:]{1,240}\.(?:png|jpg|jpeg|tga|bmp|ktx2)", re.IGNORECASE)
WORD = re.compile(r"[A-Za-z][A-Za-z0-9_\-]{3,}")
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
            dn[:] = [d for d in dn if not d.startswith(".")]  # .khy (assistant screenshots), .git: never art (n111)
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


def bring(hit, root, dest, dry):
    """Copies `hit` (found below search folder `root`) into the project's assets/ `dest` keeping its path below `root`, and
    returns that path relative to `dest`. A file already in the project (its assets/, or its own models/) is the project's:
    not copied again, its path given relative to `dest` (n111: the project is a search folder too, so its own
    assets/synty/X came back as assets/assets/synty/X, KD 1714 files, 210 MB)."""
    h, dest_abs = os.path.abspath(hit), os.path.abspath(dest)
    if h.startswith(os.path.dirname(dest_abs) + os.sep):
        return os.path.relpath(h, dest_abs)
    rel = os.path.relpath(h, root)
    target = os.path.join(dest_abs, rel)
    if not dry and not os.path.exists(target):
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copy2(h, target)
    return rel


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


def parts(path):
    return [c for c in path.replace("\\", "/").lower().split("/") if c]


def pack_of(root, path):
    """The first folder below the search root: the pack's own folder (POLYGON_Construction) for Synty packs."""
    rel = parts(os.path.relpath(path, root))
    return rel[0] if len(rel) > 1 else os.path.basename(root.rstrip("/"))


class Hints:
    """The packs a project's docs/ASSETS.md names: per line (the pack on the same table row as a file name) and for the whole file."""

    def __init__(self, project):
        self.words, self.lines = set(), []
        path = os.path.join(project, "docs", "ASSETS.md") if project else ""
        if path and os.path.exists(path):
            with open(path, encoding="utf-8", errors="replace") as f:
                for line in f:
                    ws = {w.lower() for w in WORD.findall(line)}
                    self.words |= ws
                    self.lines.append(ws)

    def for_name(self, base):
        stem = os.path.splitext(base)[0].lower()
        out = set()
        for ws in self.lines:
            if stem in ws:
                out |= ws
        return out


def plain_first(cands):
    """The same candidates, the pack's own ready copy first: a file under FBX/ (or Models/, Meshes/) before one under a
    Source / SourceFiles / Unity_ / Unreal folder. CB 10 Dec: "POLYGON_Town/SM_Prop_ParkBench_01" came in 100x big and
    white, the source copy (other units, no material list) picked over the pack's FBX/ one by walk order."""
    def rank(c):
        ps = [x.lower() for x in parts(c[1])[:-1]]
        bad = any(x in ("source", "sourcefiles", "_sourcefiles", "source_files", "[source]") or x.startswith(("unity", "unreal"))
                  or "source" in x for x in ps)
        good = any(x in ("fbx", "models", "meshes", "staticmeshes") for x in ps)
        return (1 if bad else 0, 0 if good else 1)
    return sorted(cands, key=rank)


def pick(cands, wanted, hints=None, warn=None):
    """The best candidate for a wanted name (see the module doc for the order); warn(text) is told when the pick is a guess."""
    w = wanted.replace("\\", "/").lstrip("./").lower()
    cands = plain_first(cands)
    for r, p in cands:
        if p.replace("\\", "/").lower().endswith(w):
            return r, p
    if len(cands) == 1:
        return cands[0]
    folders = parts(w)[:-1]
    if folders:
        q = [(r, p) for r, p in cands if all(f in parts(p) for f in folders)]
        if q:
            return q[0]
    # Only the folders that differ between candidates say anything about the pack ("Models" is in every one). A folder's
    # words count too: docs/ASSETS.md says "Town" for POLYGON_Town (KD n109: SM_Env_Road_01 came from POLYGON_City).
    def folder_words(p):
        out = set()
        for c in parts(p)[:-1]:
            out.add(c)
            out.update(x for x in re.split(r"[_\-. ]+", c) if x)
        return out
    common = set.intersection(*[folder_words(p) for _, p in cands])
    if hints is not None:
        for words in (hints.for_name(os.path.basename(w)), hints.words):
            if not words:
                continue
            q = [(r, p) for r, p in cands if (folder_words(p) - common) & words]
            if q:
                return q[0]
    packs = sorted({pack_of(r, p) for r, p in cands})
    if warn is not None and len(packs) > 1:
        warn("%s is in %d packs (%s); took %s. Write Pack/Name or name the pack in docs/ASSETS.md."
             % (os.path.basename(wanted), len(packs), ", ".join(packs[:6]) + (" ..." if len(packs) > 6 else ""), pack_of(*cands[0])))
    return cands[0]


def texture_names(path):
    """The texture file names a model names: an .obj's .mtl maps (returned with the .mtl), or names found inside the file."""
    names = []
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError:
        return names
    if path.lower().endswith(".obj"):
        for line in data.decode("utf-8", "replace").splitlines():
            if line.strip().lower().startswith("mtllib "):
                names.append(line.split(None, 1)[1].strip())
        return names
    for m in TEXREF.finditer(data):
        n = m.group(0).decode("utf-8", "replace").replace("\\", "/").split("/")[-1].strip()
        if n and n not in names:
            names.append(n)
    return names


def mtl_maps(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.readlines()
    for line in lines:
        t = line.split()
        if t and t[0].lower().startswith(("map_", "bump", "disp", "norm")) and len(t) > 1:
            out.append(t[-1].replace("\\", "/").split("/")[-1])
    return out


def nearest(cands, near):
    """The candidate sharing the longest folder path with `near` (a texture from the model's own pack)."""
    np = parts(near)
    def shared(c):
        n = 0
        for a, b in zip(parts(c[1]), np):
            if a != b:
                break
            n += 1
        return n
    return max(cands, key=shared)


def copy_textures(by_name, root, model, dest, dry, done):
    """Copy the textures (and .mtl) a model names, next to where they sit in their pack. Returns [(rel, size)] copied or found."""
    out = []
    todo = texture_names(model)
    while todo:
        n = todo.pop(0)
        base = os.path.basename(n).lower()
        cands = by_name.get(base)
        while not cands and " " in base:
            # A name read out of a binary file can carry a few stray letters in front: drop words until it matches.
            base = base.split(" ", 1)[1]
            cands = by_name.get(base)
        if not cands or base in done:
            continue
        done.add(base)
        r, hit = nearest(cands, model)
        rel = bring(hit, r, dest, dry)
        out.append((rel, os.path.getsize(hit)))
        if base.endswith(".mtl"):
            todo += mtl_maps(hit)
    return out


ATLAS = re.compile(r"_texture_01(_a)?$")
LISTED = re.compile(r"^\s*(?:Prefab Name|Mesh Name)\s*:\s*(\S+)|^\s*[A-Za-z ]+:\s*([^:()]+?\.(?:png|tga|jpg|jpeg|bmp|tif|tiff))\b", re.IGNORECASE)
# "Slot: PolygonScifi_01_A (PolygonScifi_01_A)": the one-line slot names its image without an extension, which the
# engine finds by stem (AssetCatalog materialListImage); "Uses custom shader" means the slot's own name is the image.
SLOT = re.compile(r"^\s*Slot\s*:\s*(.*?)\s*\(([^()]*)\)\s*$", re.IGNORECASE)


def slot_images_on():
    """KHY_OPTION_GATHER_SLOT_IMAGES=off: only images named with an extension, as before row 26 round 2."""
    return os.environ.get("KHY_OPTION_GATHER_SLOT_IMAGES", "").lower() not in ("off", "0")


def pack_folder(root, model):
    """The model's pack: the nearest folder above it, below the search root, that holds a MaterialList_*.txt (itself or one down)."""
    at = os.path.dirname(os.path.abspath(model))
    stop = os.path.abspath(root)
    while at.startswith(stop) and at != stop:
        lists = []
        for dp, dn, fn in os.walk(at):
            if dp != at:
                dn[:] = []
            lists += [os.path.join(dp, f) for f in fn if f.lower().endswith(".txt") and "materiallist" in f.lower()]
        if lists:
            return at, sorted(lists)
        at = os.path.dirname(at)
    return None, []


def listed_images(lists, stem):
    """The image names a pack's material lists give the prefab or mesh called `stem`."""
    out, wanted, slot_images = [], stem.lower(), slot_images_on()
    for path in lists:
        prefab = mesh = ""
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = LISTED.match(line)
                if not m:
                    slot = SLOT.match(line) if slot_images and wanted in (prefab, mesh) else None
                    if slot:
                        inside = slot.group(2).strip().lower()
                        if inside == "uses custom shader":
                            out.append(slot.group(1).strip().lower())
                        elif inside and not inside.startswith("no "):
                            out.append(inside)
                    continue
                if m.group(1):
                    if line.strip().lower().startswith("prefab"):
                        prefab, mesh = m.group(1).lower(), ""
                    else:
                        mesh = m.group(1).lower()
                elif wanted in (prefab, mesh):
                    out.append(m.group(2).strip().lower())
    return out


def copy_pack_look(root, model, dest, dry, done):
    """For a model of a pack with material lists: the lists, the images they name for it and the pack's first atlas."""
    pack, lists = pack_folder(root, model)
    if not pack:
        return []
    wanted = set(listed_images(lists, os.path.splitext(os.path.basename(model))[0]))
    # An image named without its extension (a one-line slot), or as a .psd the pack ships as .png: the same stem.
    stems = {os.path.splitext(w)[0] for w in wanted} if slot_images_on() else set()
    take = list(lists)
    for dp, dn, fn in os.walk(pack):
        for f in sorted(fn):
            stem, ext = os.path.splitext(f.lower())
            # The pack's atlas sits directly in Textures/; the _Texture_01 files below it (Terrain/...) are not wanted unasked.
            if ext in TEX and (f.lower() in wanted or stem in stems or (os.path.basename(dp).lower() == "textures" and ATLAS.search(stem))):
                take.append(os.path.join(dp, f))
    out = []
    for hit in take:
        if hit in done:
            continue
        done.add(hit)
        rel = bring(hit, root, dest, dry)
        out.append((rel, os.path.getsize(hit)))
    return out


def impostor_tool():
    """khy_impostor, to ask which pictures the engine draws a model with ("" when it is not built)."""
    env = os.environ.get("KHY_IMPOSTOR", "")
    if env and os.path.isfile(env):
        return env
    build = os.environ.get("KHY_BUILD", "")
    for name in ("khy_impostor", "khy_impostor.exe"):
        if build and os.path.isfile(os.path.join(build, "bin", "tools", name)):
            return os.path.join(build, "bin", "tools", name)
    for pattern in ("build*/bin/tools/khy_impostor", "build*/bin/tools/khy_impostor.exe", "out/*/bin/tools/khy_impostor*"):
        hits = sorted(glob.glob(os.path.join(ROOT, pattern)), key=os.path.getmtime, reverse=True)
        if hits:
            return hits[0]
    return ""


def copy_engine_textures(tool, roots, root, model, dest, dry, done):
    """The pictures the engine draws `model` with (khy_impostor --list-textures), copied keeping their path in their pack."""
    if not tool:
        return []
    cmd = [tool, "--list-textures"]
    for r in roots:
        if os.path.basename(os.path.normpath(r)) == "synty" and os.path.isdir(r):
            cmd += ["--catalog", r]
    try:
        out = subprocess.run(cmd + [model], capture_output=True, text=True, timeout=120).stdout
    except (OSError, subprocess.SubprocessError):
        return []
    copied = []
    for line in out.splitlines():
        if not line.startswith("texture "):
            continue
        hit = os.path.abspath(line[len("texture "):].strip())
        if hit in done or not os.path.isfile(hit):
            continue
        # Its path in the same search folder as the model when it is inside it, else in the first one that holds it.
        base = next((r for r in [root] + list(roots) if hit.startswith(os.path.abspath(r) + os.sep)), None)
        if not base or os.path.abspath(dest) in hit:
            continue
        done.add(hit)
        rel = bring(hit, base, dest, dry)
        copied.append((rel, os.path.getsize(hit)))
    return copied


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
    ap.add_argument("--only", action="store_true",
                    help="search only the --search folders and the project (not <repo>/assets or $KHY_ASSETS_DIR): tests")
    ap.add_argument("--find", nargs="+", metavar="WORD", help="list the asset files whose name has all these words (no project needed)")
    ap.add_argument("--add", nargs="+", metavar="NAME", help="copy these models or animations, by name, into the project's assets/")
    a = ap.parse_args()
    if not a.project and not a.find:
        ap.error("name a project (games/racing) or use --find WORD...")
    proj = os.path.join(ROOT, a.project or "")
    roots = []
    if not a.only:
        roots = [os.path.join(ROOT, "assets"), os.path.join(ROOT, "assets", "synty"), os.path.join(ROOT, "assets", "animations")]
        if os.environ.get("KHY_ASSETS_DIR"):
            roots.append(os.environ["KHY_ASSETS_DIR"])
    roots += [os.path.abspath(s) for s in a.search] + [proj]
    by_name, by_stem = index_roots(roots)
    hints = Hints(proj if a.project else None)
    warnings = []
    def warn(text):
        warnings.append(text)
        print("warning:", text)
    tex_done = set()
    # (--only, tests with fake packs: only a tool named in $KHY_IMPOSTOR, never one found in the build folders)
    tool = (os.environ.get("KHY_IMPOSTOR", "") if a.only else impostor_tool())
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
            root, hit = pick(cands, n, hints, warn)
            target = os.path.normpath(os.path.join(dest, bring(hit, root, dest, a.dry)))
            print("%s -> %s" % (n, os.path.relpath(target, ROOT)))
            if hit.lower().endswith(MODEL):
                for rel, _ in (copy_textures(by_name, root, hit, dest, a.dry, tex_done) + copy_pack_look(root, hit, dest, a.dry, tex_done) +
                               copy_engine_textures(tool, roots, root, hit, dest, a.dry, tex_done)):
                    print("  texture %s" % rel)
            copied += 1
        print("%d of %d added%s" % (copied, len(a.add), " (dry run)" if a.dry else ""))
        return
    names = set()
    for dp, dn, fn in os.walk(proj):
        dn[:] = [d for d in dn if not d.startswith(".")]  # .khy's notes name assistant screenshots, not the game's art (n111)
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
    # assets/EXTRA.txt (G121): names or globs the project builds at run time ("SM_Prop_Rock_*", "sounds/step_*.wav"), one per line, a
    # "#" starts a comment. They are copied like any named asset; a glob with no extension means the model files of that name.
    extra_file = os.path.join(dest, "EXTRA.txt")
    expanded = {}
    if os.path.exists(extra_file):
        for line in open(extra_file, encoding="utf-8"):
            entry = line.split("#", 1)[0].strip()
            if not entry:
                continue
            if "*" in entry and not entry.lower().endswith(EXT):
                expanded[entry] = [entry + ext for ext in MODEL]
                names.update(expanded[entry])
            else:
                names.add(entry)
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
                rel = bring(hit, root, dest, a.dry)
                found.append((rel, os.path.getsize(hit)))
                if hit.lower().endswith(MODEL):
                    found += copy_textures(by_name, root, hit, dest, a.dry, tex_done)
                    found += copy_pack_look(root, hit, dest, a.dry, tex_done)
                    found += copy_engine_textures(tool, roots, root, hit, dest, a.dry, tex_done)
            continue
        cands = by_name.get(base) if base.endswith(EXT) else by_stem.get(base)
        if not cands and base.endswith(EXT):
            cands = by_name.get("\0loose:" + loose(base))
        if not cands:
            if base.endswith(EXT):
                missing.append(n)
            continue
        root, hit = pick(cands, n, hints, warn)
        rel = bring(hit, root, dest, a.dry)
        found.append((rel, os.path.getsize(hit)))
        if hit.lower().endswith(MODEL):
            found += copy_textures(by_name, root, hit, dest, a.dry, tex_done)
            found += copy_pack_look(root, hit, dest, a.dry, tex_done)
            found += copy_engine_textures(tool, roots, root, hit, dest, a.dry, tex_done)
    for entry, variants in expanded.items():  # one extension of a model glob is enough: the others are not "missing"
        left = [v for v in variants if v in missing]
        if len(left) < len(variants):
            missing = [m for m in missing if m not in left]
        else:
            missing = [m for m in missing if m not in left] + [entry]
    lines = ["# Assets this project uses", "", "Made by `tools/project/gather_assets.py`.", "", "## Copied here (%d)" % len(found), ""]
    lines += ["- `%s` (%.1f KB)" % (n, s / 1024) for n, s in found] or ["(none found on this machine)"]
    lines += ["", "## Named but not found (%d)" % len(missing), "", "Made at run time, downloaded by `khy_assets`, or in a pack this machine doesn't have.", ""]
    lines += ["- `%s`" % n for n in missing]
    if warnings:
        lines += ["", "## Guessed: a name in more than one pack (%d)" % len(warnings), ""] + ["- %s" % w for w in warnings]
    print("%s: %d copied/found, %d not found" % (a.project, len(found), len(missing)))
    if a.dry:
        for n in missing[:40]:
            print("  not found:", n)
    if not a.dry:
        os.makedirs(dest, exist_ok=True)
        open(os.path.join(dest, "MANIFEST.md"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
