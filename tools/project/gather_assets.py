#!/usr/bin/env python3
"""Copies every model, animation, texture and sound a project names into its own assets/ folder (task 223c).

    python3 tools/project/gather_assets.py games/racing [--dry] [--search DIR ...]

Reads the project's C++, Lua, RML and data files, finds the quoted paths that end in a model, animation, texture or sound
extension, looks each up under the search folders (default: <repo>/assets and the project itself) and copies the ones it finds,
keeping the path under assets/. assets/MANIFEST.md lists what was copied and what was named but not found (generated or
downloaded at run time, or in a pack this machine doesn't have). Existing copies are left alone.
"""
import argparse, os, re, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXT = (".glb", ".gltf", ".fbx", ".obj", ".bvh", ".anim", ".png", ".jpg", ".jpeg", ".ktx2", ".wav", ".ogg", ".flac", ".mp3", ".vrm", ".kka", ".kkm")
STR = re.compile(r'"([^"\n\\]+(?:' + "|".join(re.escape(e) for e in EXT) + r'))"', re.I)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project")
    ap.add_argument("--dry", action="store_true")
    ap.add_argument("--search", nargs="*", default=[])
    a = ap.parse_args()
    proj = os.path.join(ROOT, a.project)
    roots = [os.path.join(ROOT, "assets")] + [os.path.abspath(s) for s in a.search] + [proj]
    dest = os.path.join(proj, "assets")
    names = set()
    for dp, dn, fn in os.walk(proj):
        if os.path.abspath(dp).startswith(os.path.abspath(dest)):
            continue
        for f in fn:
            if f.endswith((".cpp", ".h", ".lua", ".rml", ".rcss", ".json", ".yaml", ".yml", ".md")):
                for m in STR.finditer(open(os.path.join(dp, f), encoding="utf-8", errors="replace").read()):
                    names.add(m.group(1))
    found, missing = [], []
    for n in sorted(names):
        rel = n.lstrip("./")
        hit = next((os.path.join(r, rel) for r in roots if os.path.isfile(os.path.join(r, rel))), None)
        if hit is None:
            missing.append(n)
            continue
        target = os.path.join(dest, rel)
        if os.path.abspath(hit) != os.path.abspath(target) and not a.dry:
            os.makedirs(os.path.dirname(target), exist_ok=True)
            if not os.path.exists(target):
                shutil.copy2(hit, target)
        found.append((n, os.path.getsize(hit)))
    lines = ["# Assets this project uses", "", "Made by `tools/project/gather_assets.py`.", "", "## Copied here (%d)" % len(found), ""]
    lines += ["- `%s` (%.1f KB)" % (n, s / 1024) for n, s in found] or ["(none found on this machine)"]
    lines += ["", "## Named but not found (%d)" % len(missing), "", "Made at run time, downloaded by `kke_assets`, or in a pack this machine doesn't have.", ""]
    lines += ["- `%s`" % n for n in missing]
    print("%s: %d copied/found, %d not found" % (a.project, len(found), len(missing)))
    if not a.dry:
        os.makedirs(dest, exist_ok=True)
        open(os.path.join(dest, "MANIFEST.md"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


main()
