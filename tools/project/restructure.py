#!/usr/bin/env python3
"""Moves a project's C++ into the per-project layout (task 223c).

    python3 tools/project/restructure.py games/racing [--animation Wheels,Cameras]

    <project>/game.json  src/  animation/  scripts/  ui/  assets/  docs/  README.md

src/        the C++ of the game (modules, rules, HUD, net)
animation/  the C++ that moves bodies: procedural animation, IK, gaits, controllers (--animation lists the file stems)
Quoted includes keep working: the project's CMake adds both folders as include directories.
Idempotent: files already in src/ or animation/ are left alone.
"""
import argparse, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def git_mv(a, b):
    os.makedirs(os.path.dirname(b), exist_ok=True)
    subprocess.check_call(["git", "mv", a, b], cwd=ROOT)


def fix_references(proj, where):
    """Other files (tests/CMakeLists.txt, docs, CI scripts, other games) that name a moved file by its repo path."""
    out = subprocess.run(["git", "grep", "-lI", proj + "/", "--", ".", ":!docs/qwen-log", ":!*.jsonl"], cwd=ROOT, capture_output=True, text=True).stdout.split()
    for path in out:
        full = os.path.join(ROOT, path)
        t = open(full, encoding="utf-8", errors="surrogateescape").read()
        n = t
        for f, sub in where.items():
            n = re.sub(r"(?<![\w])" + re.escape(proj + "/" + f) + r"(?![\w])", proj + "/" + sub + "/" + f, n)
        for child in os.listdir(os.path.join(ROOT, proj, "src")):
            if os.path.isdir(os.path.join(ROOT, proj, "src", child)):
                n = re.sub(r"(?<![\w/])" + re.escape(proj + "/" + child + "/"), proj + "/src/" + child + "/", n)
        if n != t:
            open(full, "w", encoding="utf-8", errors="surrogateescape").write(n)
            print("  updated", path)


def fix_readme(d):
    """The project's own README/docs link to files as [Sim.cpp](Sim.cpp); point them at src/ or animation/."""
    where = {}
    for sub in ("src", "animation"):
        base = os.path.join(d, sub)
        if os.path.isdir(base):
            for f in os.listdir(base):
                where[f] = sub
    for name in ("README.md", "DESIGN.md"):
        full = os.path.join(d, name)
        if not os.path.isfile(full):
            continue
        t = open(full, encoding="utf-8").read()
        n = t
        for f, sub in where.items():
            n = re.sub(r"\]\((?:\./)?" + re.escape(f) + r"([#)])", "](" + sub + "/" + f + r"\1", n)
        if n != t:
            open(full, "w", encoding="utf-8").write(n)
            print("  readme links fixed in", full)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project")
    ap.add_argument("--animation", default="")
    a = ap.parse_args()
    proj = a.project.rstrip("/")
    d = os.path.join(ROOT, proj)
    anim = {s for s in a.animation.split(",") if s}
    where = {}
    for f in sorted(os.listdir(d)):
        if not f.endswith((".cpp", ".h")):
            continue
        stem = os.path.splitext(f)[0]
        sub = "animation" if stem in anim else "src"
        git_mv(os.path.join(proj, f), os.path.join(proj, sub, f))
        where[f] = sub
    cm = os.path.join(d, "CMakeLists.txt")
    t = open(cm, encoding="utf-8").read()
    # only the bare file names (whole word, in the source list), not ${...}/path/ ones
    for f, sub in where.items():
        if f.endswith(".cpp"):
            t = re.sub(r"(?<![\w/.\}])" + re.escape(f) + r"(?![\w])", sub + "/" + f, t)
    # minigames/*.cpp style subfolders stay where they are (they are code too): move into src/
    for child in sorted(os.listdir(d)):
        p = os.path.join(d, child)
        if os.path.isdir(p) and any(x.endswith((".cpp", ".h")) for x in os.listdir(p)) and child not in ("src", "animation"):
            git_mv(os.path.join(proj, child), os.path.join(proj, "src", child))
            t = t.replace("${CMAKE_CURRENT_SOURCE_DIR}/" + child + "/*.cpp", "${CMAKE_CURRENT_SOURCE_DIR}/src/" + child + "/*.cpp")
            t = t.replace("${CMAKE_CURRENT_SOURCE_DIR}/" + child + "/*.h", "${CMAKE_CURRENT_SOURCE_DIR}/src/" + child + "/*.h")
    m = re.search(r"khy_add_game\(\s*(\$\{\w+\}|\w+)", t)
    target = m.group(1) if m else None
    if target and "# project layout" not in t:
        dirs = "${CMAKE_CURRENT_SOURCE_DIR}/src" + (" ${CMAKE_CURRENT_SOURCE_DIR}/animation" if "animation" in where.values() else "")
        t = t.rstrip("\n") + "\n\n# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there\ntarget_include_directories(" + target + " PRIVATE " + dirs + ")\n"
    open(cm, "w", encoding="utf-8").write(t)
    fix_references(proj, where)
    fix_readme(d)
    print(proj, "->", len(where), "files moved,", sum(1 for v in where.values() if v == "animation"), "to animation/")


if __name__ == "__main__":
    main()
