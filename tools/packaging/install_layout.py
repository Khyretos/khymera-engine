#!/usr/bin/env python3
"""Writes the folder an installed Khymera Engine lives in (task 158-40j, docs/INSTALL.md): the built programs plus
everything the editor's AI assistant, the agent tools and a person need, laid out so that each part is easy to find.

    python3 tools/packaging/install_layout.py BIN OUT [--no-manual] [--no-demos] [--editor-only]
    python3 tools/packaging/install_layout.py --payload BIN BIN/install     # the installer's payload, next to the programs

BIN is a built bin/ folder (build/bin, or a download's folder); OUT the install folder. Run again over an existing
install to update it: the programs, docs and tools are replaced, while games/, kits/, skills/ and config/ keep what the
person changed (a file already there is never overwritten). A folder with other files in it is refused (R23).

    OUT/
      khy, khy.cmd           the launcher: ./khy editor (KHY_REPO and KHY_BIN point at this folder)
      bin/                   the programs: editor/, games/, demos/, tools/, runtime/ (with the offline manual), lib/
      games/                 the games as projects: yours, the starter template and the example games
      demos/                 the feature demos as projects (--no-demos leaves them out)
      kits/                  the starter kits a new project starts from (Blank, 3D base, 2D base)
      docs/                  the manual's pages (Markdown) and index.html, which opens the offline manual
      skills/                agent skills, yours to change: the assistant reads the one that fits
      config/assistant.yaml  which AI models the assistant talks to (copied once from the example)
      tools/                 the agent tools the assistant and ./khy use (agent/, lessons/, check_game, new games)
      AGENT-RULES.md         what the assistant and other agents may and may not do here
      README.md              this map

Standard library only.
"""
import argparse
import json
import os
import pathlib
import shutil
import stat
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]

# Docs that are for the engine's own development, not for someone making games.
DOCS_LEFT_OUT = {"website", "qwen-log", "qwen-situations"}
# The tools an install needs: the agent tools and what they call.
TOOLS = ["agent", "lessons", "runner", "check_game", "new_game.cmake", "launcher/khy.sh",
         "packaging/export_game.py", "packaging/runtime_layout.py", "packaging/third_party_licenses.py", "packaging/art_guard.sh",
         "packaging/private_only.txt"]  # File > Export Game works in an install: it packs the programs that came
BIN_LEFT_OUT = {"tests"}
# Folders under a project's assets/ that hold art or sounds from packs on this PC (licensed, or filled in by
# tools/project/isolate.py): never part of an install, whatever a checkout holds.
PACK_FOLDERS = {"synty", "animations", "sounds", "unity-store", "mixamo", "zips", "incoming"}
# The one exception: the starter kits' own CC0 sounds, <kit>/assets/sounds/kenney/ (in the repository, with their licence files).
# Without them New project fails for every kit that lists a sound.
KIT_SOUNDS = ("assets", "sounds", "kenney")

LAUNCHER = """#!/usr/bin/env bash
# Khymera Engine, installed (docs/INSTALL.md): ./khy editor opens the editor on its project list; ./khy shows the rest.
here="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"
export KHY_REPO="$here" KHY_BIN="$here/bin" KHY_INSTALL=1
exec "$here/bin/khy" "$@"
"""

LAUNCHER_CMD = """@echo off
rem Khymera Engine, installed (docs/INSTALL.md): khy editor opens the start screen, khy editor <folder> a game.
set "KHY_REPO=%~dp0"
set "KHY_BIN=%~dp0bin"
set "KHY_INSTALL=1"
set "KHY_PY=%~dp0bin\\python\\python.exe"
if not exist "%KHY_PY%" set "KHY_PY=python"
if /I not "%~1"=="editor" ( "%KHY_PY%" -X utf8 "%~dp0tools\\agent\\khy_agent.py" %* & exit /b )
rem khy editor: the start screen. khy editor <folder>: that game.
set "KHY_EDITOR_PAGE=projects"
set "KHY_LIVE=1"
if not "%~2"=="" set "KHY_OPEN=%~f2"
start "" "%~dp0bin\\editor\\khy_editor.exe"
"""

RULES = """# What agents may and may not do here

These rules hold for the editor's AI assistant (View > AI Assistant) whatever model it talks to. They are in the
assistant's own code (`Guard` in tools/agent/khy_assistant.py), not only in what it is told, so a model can't talk
its way past them. docs/ASSISTANT.md says more.

| It may | It may not |
|---|---|
| read the manual, the lessons, the skills, the engine's tools and every project | read files outside this folder |
| change files inside the project that is open in the editor | change another project, the programs in bin/, its own config (config/, a project's assistant.yaml) or a project's .khy/ folder |
| run and picture the game, run Lua in the running game (the game's sandboxed Lua: no files, no programs) | run a shell or any program other than the engine's own tools and the MCP servers in config/assistant.yaml |
| open panels and pick things in the open editor | close the editor or switch to another project |
| replace a whole file, delete a key or make a new game once you press Allow | do those without asking (unless config/assistant.yaml says `confirm: never`) |

- Before it changes a file, the file is copied to `<project>/.khy/assistant/undo/`; the Undo button in the panel puts
  the last turn back.
- Keys for online models are read from the file or environment variable the config names, when a request goes out,
  and are never written anywhere.
- skills/ is yours: change a skill to change how the assistant works, add a folder to teach it something new.
"""

README = """# Khymera Engine

Fuse your ideas. A product of Kreative Kompas.

Start the editor: `./khy editor` (Linux) or `khy editor` / the Start menu entry (Windows). It opens on your projects:
double-click one to open it.

| Folder or file | What is in it |
|---|---|
| `bin/` | The programs: the editor, the example games, the demos, helper tools, and `runtime/` (shaders, fonts, the offline manual). Replaced when you update. |
| `games/` | Your games, each a folder (scripts/, assets/, game.json), with the starter template and the example games. |
| `demos/` | One project per engine feature, to learn from and copy. |
| `docs/` | The manual. `docs/index.html` opens it in your browser, offline; the editor opens it with Help > Manual (Shift+F1). |
| `skills/` | What the AI assistant knows how to do, one folder per job (`SKILL.md`). Yours to change and add to. |
| `config/assistant.yaml` (`.json` in a download that carries Python) | Which AI models the assistant talks to: Ollama, any OpenAI-compatible server, OpenAI or Claude with your key. |
| `tools/` | The agent tools the assistant and `./khy` use. |
| `AGENT-RULES.md` | What the assistant may and may not do. |

Updating keeps games/, skills/ and config/ as you left them.
"""

DOCS_INDEX = """<!doctype html><meta charset="utf-8"><title>Khymera Engine manual</title>
<meta http-equiv="refresh" content="0; url=../bin/runtime/manual/index.html">
<p><a href="../bin/runtime/manual/index.html">Open the manual</a></p>
"""


def tracked_files(folder):
    """The files git knows under `folder` (a source checkout), or None when it is not one (an installed engine)."""
    try:
        r = subprocess.run(["git", "-C", str(folder), "ls-files", "-z", "--", "."], capture_output=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return None
    return {folder / f for f in r.stdout.decode("utf-8", "surrogateescape").split("\0") if f}


def from_a_pack(rel):
    parts = rel.parts
    return any(a == "assets" and b in PACK_FOLDERS for a, b in zip(parts, parts[1:]))


def run_log(rel):
    """A log a run wrote (a project's logs/editor-run.log): never shipped, also when src is not a git checkout."""
    return "logs" in rel.parts or rel.suffix.lower() == ".log"


def copy_tree(src, dst, skip=(), keep_existing=False, sources=False, kits=False):
    """Copies src into dst. keep_existing: files already in dst stay as they are (the person's own). sources: src is part of
    the engine's source: only the repository's own files go (never what this PC added beside them: pack art, saves), and
    no pack folder under assets/. kits: src is the starter kits' folder, whose KIT_SOUNDS ship."""
    known = tracked_files(src) if sources else None
    folders = {p for f in known for p in f.parents} if known is not None else set()
    for path in sorted(src.rglob("*")):
        rel = path.relative_to(src)
        if rel.parts and rel.parts[0] in skip or "__pycache__" in rel.parts or rel.name.startswith(".khy"):
            continue
        if sources and run_log(rel):
            continue
        if sources and from_a_pack(rel) and not (kits and rel.parts[1:4] == KIT_SOUNDS):
            continue
        if known is not None and path not in (folders if path.is_dir() and not path.is_symlink() else known):
            continue
        out = dst / rel
        if path.is_symlink() and path.resolve().is_relative_to(src.resolve()):
            if out.is_symlink() or out.exists():
                if keep_existing:
                    continue
                out.unlink()
            out.parent.mkdir(parents=True, exist_ok=True)
            os.symlink(os.readlink(path), out)
        elif path.is_dir():
            out.mkdir(parents=True, exist_ok=True)
        elif path.is_file():
            if keep_existing and out.exists():
                continue
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, out)


def write(path, text, mode=None, keep_existing=False):
    if keep_existing and path.exists():
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8", newline="\n" if mode else None)
    if mode:
        path.chmod(path.stat().st_mode | mode)


def config_as_json(text):
    """The example assistant config as JSON (the packaging PC reads the YAML)."""
    import yaml  # noqa: PLC0415  (PyYAML on the PC that packages; the download needs none)
    return json.dumps({"_help": "docs/ASSISTANT.md says what each key does.", **yaml.safe_load(text)}, indent=2) + "\n"


def may_install_in(out):
    """An empty or new folder, or an earlier install: bin/, docs/ and tools/ are replaced as whole folders, so anywhere else
    that would erase the person's own (R23; engine/src/Installer.cpp mayInstallIn)."""
    if not out.exists() or (out / ".khy-install").is_file():
        return True
    if not out.is_dir():
        return False
    if not any(out.iterdir()):
        return True
    try:  # an install or payload this tool wrote before it left the mark
        return "KHY_INSTALL=1" in (out / "khy").read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return False


def layout(bin_dir, out, manual=True, demos=True, log=print, payload=False, editor_only=False):
    """payload: write everything but bin/ (the installer's bin/install/ folder: the editor's installer screen copies
    the programs from its own folder and the rest from there, engine/src/Installer.cpp).
    editor_only: no example games or demos (they are downloads of their own): games/ holds the starter template only."""
    demos = demos and not editor_only
    out = pathlib.Path(out).resolve()
    if not may_install_in(out):
        raise SystemExit(f"install_layout: there are other files in {out}: name an empty folder or a new one")
    out.mkdir(parents=True, exist_ok=True)
    if not payload:
        bin_dir = pathlib.Path(bin_dir).resolve()
        if not (bin_dir / "editor").is_dir() or not (bin_dir / "runtime").is_dir():
            raise SystemExit(f"install_layout: {bin_dir} is not a built bin/ folder (no editor/ or runtime/)")
        write(out / ".khy-install", json.dumps({"manual": manual, "demos": demos}) + "\n")  # what the installer's own run writes
        log("programs -> bin/")
        if (out / "bin").exists():
            shutil.rmtree(out / "bin")  # the programs are replaced as a whole on update
        skip = set(BIN_LEFT_OUT) | {"install"} | (set() if demos else {"demos"})
        copy_tree(bin_dir, out / "bin", skip=skip)
        if not manual and (out / "bin" / "runtime" / "manual").exists():
            shutil.rmtree(out / "bin" / "runtime" / "manual")
    if editor_only:
        log("starter template -> games/template/ (the example games are separate downloads)")
        copy_tree(ROOT / "games" / "template", out / "games" / "template", keep_existing=True, sources=True)
    else:
        log("games -> games/ (yours are kept)")
        copy_tree(ROOT / "games", out / "games", keep_existing=True, sources=True)
    log("starter kits -> kits/ (yours are kept)")
    if payload and (out / "kits").exists():
        shutil.rmtree(out / "kits")
    copy_tree(ROOT / "kits", out / "kits", keep_existing=True, sources=True, kits=True)
    if demos:
        log("demos -> demos/")
        copy_tree(ROOT / "demos", out / "demos", keep_existing=True, sources=True)
    log("manual -> docs/")
    if (out / "docs").exists():
        shutil.rmtree(out / "docs")
    copy_tree(ROOT / "docs", out / "docs", skip=DOCS_LEFT_OUT, sources=True)
    if manual:
        write(out / "docs" / "index.html", DOCS_INDEX)
    log("skills -> skills/ (yours are kept)")
    copy_tree(ROOT / "docs" / "skills", out / "skills", keep_existing=True, sources=True)
    example = (ROOT / "tools" / "agent" / "assistant.example.yaml").read_text(encoding="utf-8")
    programs = pathlib.Path(bin_dir).resolve() if bin_dir else None
    if programs and (programs / "python").is_dir():  # the carried Python reads JSON, not YAML (no PyYAML in it)
        log("assistant config -> config/assistant.json (yours is kept)")
        write(out / "config" / "assistant.json", config_as_json(example), keep_existing=True)
    else:
        log("assistant config -> config/assistant.yaml (yours is kept)")
        write(out / "config" / "assistant.yaml", example, keep_existing=True)
    log("agent tools -> tools/")
    for t in TOOLS:
        src = ROOT / "tools" / t
        dst = out / "tools" / t
        if src.is_dir():
            if dst.exists():
                shutil.rmtree(dst)
            copy_tree(src, dst, sources=True)
        else:
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
    for name in ("AGENTS.md", "LICENSE"):
        if (ROOT / name).exists():
            shutil.copy2(ROOT / name, out / name)
    write(out / "AGENT-RULES.md", RULES)
    write(out / "README.md", README)
    write(out / "khy", LAUNCHER, mode=stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    write(out / "khy.cmd", LAUNCHER_CMD)
    log(f"installed in {out}")
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("bin", help="a built bin/ folder")
    ap.add_argument("out", help="the install folder")
    ap.add_argument("--no-manual", action="store_true", help="leave the offline manual out (the Markdown pages stay)")
    ap.add_argument("--no-demos", action="store_true", help="leave the feature demos out")
    ap.add_argument("--editor-only", action="store_true", help="no example games or demos: games/ holds the starter template")
    ap.add_argument("--payload", action="store_true", help="write everything but bin/: the installer's payload (BIN/install)")
    a = ap.parse_args(argv)
    layout(a.bin, a.out, manual=not a.no_manual, demos=not a.no_demos, payload=a.payload, editor_only=a.editor_only)
    return 0


if __name__ == "__main__":
    sys.exit(main())
