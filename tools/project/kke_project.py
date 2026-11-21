#!/usr/bin/env python3
"""kke project: every demo and game is a project (its folder with game.json).

  kke_project.py list [--root REPO]            projects: kind, name, title, files
  kke_project.py sync NAME [--root REPO] [--build DIR]
                                               write NAME/.clangd and NAME/.vscode so that
                                               opening that one folder in VS Code resolves
                                               every include (no red squiggles)

Why sync: a project's code includes the engine's headers and libraries that live in the
build folder's _deps; the editor tooling (clangd) finds them only through the build's
compile_commands.json. sync points the project at it, so nothing is hand-written.
The generated files are not committed (.gitignore: .clangd and .vscode).
"""
import argparse, json, os, sys


def repo_root(arg):
    if arg:
        return os.path.abspath(arg)
    here = os.path.dirname(os.path.abspath(__file__))
    return os.path.abspath(os.path.join(here, "..", ".."))


def projects(root):
    out = []
    for kind, folder in (("demo", "demos"), ("game", "games")):
        base = os.path.join(root, folder)
        if not os.path.isdir(base):
            continue
        for name in sorted(os.listdir(base)):
            d = os.path.join(base, name)
            if not os.path.isdir(d):
                continue
            manifest = os.path.join(d, "game.json")
            info = {"kind": kind, "name": name, "dir": d, "title": name, "tags": [], "manifest": False}
            if os.path.isfile(manifest):
                try:
                    j = json.load(open(manifest, encoding="utf-8"))
                    info["title"] = j.get("title", name) if isinstance(j.get("title"), str) else name
                    info["tags"] = j.get("tags", [])
                    info["manifest"] = True
                except (OSError, ValueError):
                    pass
            n = 0
            for _, _, files in os.walk(d):
                n += len(files)
            info["files"] = n
            out.append(info)
    return out


def find(root, name):
    for p in projects(root):
        if p["name"] == name or p["name"] == name + "_demo":
            return p
    sys.exit("kke project: no project '%s' (try: list)" % name)


def cmd_list(a):
    for p in projects(repo_root(a.root)):
        note = "" if p["manifest"] else "  (no game.json)"
        print("%-5s %-22s %3d files  %s%s" % (p["kind"], p["name"], p["files"], p["title"], note))


def cmd_sync(a):
    root = repo_root(a.root)
    p = find(root, a.name)
    build = os.path.abspath(a.build) if a.build else None
    if build is None:
        for c in ("build", "build-release", "../build"):
            if os.path.isfile(os.path.join(root, c, "compile_commands.json")):
                build = os.path.abspath(os.path.join(root, c))
                break
    if build is None or not os.path.isfile(os.path.join(build, "compile_commands.json")):
        sys.exit("kke project: no compile_commands.json: configure the engine first (cmake -S . -B build) or pass --build DIR")
    with open(os.path.join(p["dir"], ".clangd"), "w") as f:
        f.write("# Written by tools/project/kke_project.py sync; do not edit.\nCompileFlags:\n  CompilationDatabase: %s\n" % build)
    vs = os.path.join(p["dir"], ".vscode")
    os.makedirs(vs, exist_ok=True)
    settings = {
        "clangd.arguments": ["--compile-commands-dir=" + build, "--header-insertion=never"],
        "C_Cpp.intelliSenseEngine": "disabled",
        "files.associations": {"*.rml": "html", "*.rcss": "css"},
    }
    with open(os.path.join(vs, "settings.json"), "w") as f:
        json.dump(settings, f, indent=2)
        f.write("\n")
    with open(os.path.join(vs, "extensions.json"), "w") as f:
        json.dump({"recommendations": ["llvm-vs-code-extensions.vscode-clangd", "sumneko.lua"]}, f, indent=2)
        f.write("\n")
    print("kke project: %s ready: open %s in VS Code (build db: %s)" % (p["name"], p["dir"], build))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("list")
    s = sub.add_parser("sync")
    s.add_argument("name")
    s.add_argument("--build")
    a = ap.parse_args()
    {"list": cmd_list, "sync": cmd_sync}[a.cmd](a)


if __name__ == "__main__":
    main()
