#!/usr/bin/env python3
"""Writes the per-folder READMEs, IDEA.md and TASKS.md of a project in the per-project layout (task 223c).

    python3 tools/project/scaffold_docs.py games/racing

Never overwrites a file that exists (so hand-written text stays); delete one to have it made again.
The file lists come from each source file's first comment line, so they stay true to the code.
"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def first_comment(path):
    try:
        for line in open(path, encoding="utf-8", errors="replace"):
            s = line.strip()
            if s.startswith("//"):
                s = s.lstrip("/ ").strip()
                if s and not s.startswith("#"):
                    return s
            elif s and not s.startswith(("#pragma", "#include", "/*", "*")):
                break
    except OSError:
        pass
    return ""


def write(path, text):
    if os.path.exists(path):
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w", encoding="utf-8").write(text)
    print("  wrote", os.path.relpath(path, ROOT))


def listing(folder):
    rows = []
    for dp, dn, fn in os.walk(folder):
        dn.sort()
        for f in sorted(fn):
            if f.endswith((".cpp", ".h")):
                p = os.path.join(dp, f)
                rows.append("- `%s`: %s" % (os.path.relpath(p, folder), first_comment(p) or "(no summary line yet)"))
    return "\n".join(rows)


def main():
    proj = sys.argv[1].rstrip("/")
    d = os.path.join(ROOT, proj)
    name = os.path.basename(proj)
    meta = json.load(open(os.path.join(d, "game.json"), encoding="utf-8"))
    title, desc = meta.get("title", name), meta.get("description", "")
    kind = "demo" if proj.startswith("demos/") else "game"
    write(os.path.join(d, "src", "README.md"),
          "# %s: src/\n\nThe C++ of %s. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here\n(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.\n\n%s\n" % (title, title, listing(os.path.join(d, "src"))))
    if os.path.isdir(os.path.join(d, "animation")):
        write(os.path.join(d, "animation", "README.md"),
              "# %s: animation/\n\nThe code that moves bodies: procedural animation, gaits, IK and the controllers that drive them. Read this folder to see\nhow the procedural animation ties into the game: `src/` decides *what* the character does, these files decide *how it moves*.\n\n%s\n" % (title, listing(os.path.join(d, "animation"))))
    write(os.path.join(d, "assets", "README.md"),
          "# %s: assets/\n\nA copy of every model, animation, texture and sound this %s uses, so you can open them here and see what it is made of.\nFill it with `python3 tools/project/gather_assets.py %s` (needs the engine's asset folders; see docs/ASSETS.md).\nThe list of what was found is in `assets/MANIFEST.md`.\n" % (title, kind, proj))
    write(os.path.join(d, "docs", "README.md"),
          "# %s: docs/\n\nNotes for this %s: how it works and the choices behind it. Start with the project's `README.md` (how to run it, how it is built),\nthen `IDEA.md` (what it is for) and `TASKS.md` (what is done and what is open).\n" % (title, kind))
    write(os.path.join(d, "IDEA.md"),
          "# %s: the idea\n\n%s\n\n## Make a game like this\n\nStart from this %s: copy it (`tools/new_game`), keep the parts you like and change the rules in `scripts/` or `src/`.\n`README.md` says which file does what.\n" % (title, desc, kind))
    write(os.path.join(d, "TASKS.md"),
          "# %s: tasks\n\n- [x] On the engine API only (no SDL, RmlUi or ImGui includes), task 223\n- [x] Project layout: `src/`, `animation/`, `assets/`, `docs/`, README per folder\n- [ ] Look check on a real GPU (screenshots listed in the task 223c report)\n- [ ] Open items: see the project's `README.md` and the main TASKS.md\n" % title)
    ui = os.path.join(d, "ui")
    if os.path.isdir(ui):
        write(os.path.join(ui, "README.md"), "# %s: ui/\n\nThe screens as RML + RCSS, shown through `khy::ui::Page` (khy/ui/Page.h): the .rml reads values the game sets and calls handlers the game registers.\n" % title)


main()
