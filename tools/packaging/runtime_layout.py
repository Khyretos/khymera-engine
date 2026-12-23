#!/usr/bin/env python3
"""What a download's or an exported game's runtime/ folder may hold: an allow-list. A build's bin/runtime/ fills up
while its programs run on this PC (screenshots, saves, settings, window layouts), and none of that is anyone else's.

    python3 tools/packaging/runtime_layout.py trim FOLDER    # removes everything the list does not allow, and says what
    python3 tools/packaging/runtime_layout.py check FOLDER   # fails, naming each file that is not allowed
    python3 tools/packaging/runtime_layout.py copy RUNTIME DEST   # a build's runtime/, the allowed files only

FOLDER is a packaged download or an export (it holds runtime/). Allowed in runtime/: the folders the build fills
(FOLDERS), its few loose files (FILES) and, in an export, its marker files (MARKERS) and sealed bundle (BUNDLE). Nothing else at its top. Nowhere in FOLDER: a save, a settings
file, a window layout, a log or a project's assistant config with its key (PERSONAL); Python's own files in python/ are not looked at.
"""
import re
import shutil
import sys
from pathlib import Path

# The folders the build copies into runtime/ (CMakeLists.txt engine_copy_runtime_file, the shaders, the manual).
FOLDERS = {"api", "assets", "course", "data", "games", "levels", "manual", "marketplace", "mountains", "play_blocks", "scenes", "scripts",
           "shaders", "textures", "tracks", "ui"}
MARKERS = {"isolated", "project", "debug-tools", "console"}  # tools/packaging/export_game.py writes these
FILES = {"sandbox_build_bar.json"}  # files the build puts at the top of runtime/ itself (games/sandbox)
BUNDLE = "assets.kkpack"  # an export's sealed art (khy/AssetBundle.h)
# What a program writes for the person who ran it. The repository ships no file with such a name. A project's .khy/ holds
# its marker (project.json, shipped with the demos) and its assistant's working folder (screenshots, notes): the KD playable shipped 31 of its screenshots (n110, n111).
PERSONAL = re.compile(r"(^|/)(save|saves|logs)(/|$)|(^|/)\.khy/(?!(project\.json|\.gitignore)$)|(^|/)(settings\.json|imgui\.ini)$|(_save|_progress|_lobby)\.json$|\.(log|db)$"
                      # A project's own assistant.yaml may hold an API key (code review 22 Dec 2026, R24); also its .bak and other copies.
                      r"|(^|/)assistant\.(ya?ml|json)[^/]*$", re.IGNORECASE)
# The engine's own download carries this one: the example, filled in on the person's PC (install_layout.py).
ENGINES_ASSISTANT = re.compile(r"^(install/)?config/assistant\.(yaml|json)$")
NOT_LOOKED_AT = {"python"}  # the carried Python's own files


def personal(rel):
    return bool(PERSONAL.search(rel))


def allowed(rel):
    """rel: a file's path under runtime/, with forward slashes."""
    parts = rel.split("/")
    if len(parts) == 1:
        return parts[0] in MARKERS or parts[0] in FILES or parts[0] == BUNDLE
    return parts[0] in FOLDERS and not personal(rel)


def unwanted(folder):
    """Every file of FOLDER that may not be in it, as paths relative to it."""
    folder = Path(folder)
    out = []
    for p in sorted(folder.rglob("*")):
        if p.is_dir() and not p.is_symlink():
            continue
        rel = p.relative_to(folder).as_posix()
        top, _, rest = rel.partition("/")
        if top in NOT_LOOKED_AT:
            continue
        if top == "runtime" and rest:
            if not allowed(rest):
                out.append(rel)
        elif personal(rel) and not ENGINES_ASSISTANT.match(rel):
            out.append(rel)
    return out


def trim(folder, say=print):
    folder = Path(folder)
    gone = unwanted(folder)
    for rel in gone:
        (folder / rel).unlink()
    # Folders a program made for itself, now empty.
    for p in sorted((folder / "runtime").glob("*"), reverse=True):
        if p.is_dir() and not p.is_symlink() and p.name not in FOLDERS and not any(f.is_file() for f in p.rglob("*")):
            shutil.rmtree(p)
    if gone:
        say(f"left out {len(gone)} file(s) a program on this PC wrote: " + ", ".join(gone[:8]) + (" ..." if len(gone) > 8 else ""))
    return gone


def copy(runtime, dest):
    """Copies the allowed files of a build's runtime/ into dest (links stay links)."""
    runtime, dest = Path(runtime), Path(dest)
    for p in sorted(runtime.rglob("*")):
        if p.is_dir() and not p.is_symlink():
            continue
        rel = p.relative_to(runtime).as_posix()
        if allowed(rel) and not rel.endswith(".a"):
            (dest / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, dest / rel, follow_symlinks=False)


def main(argv):
    if len(argv) == 4 and argv[1] == "copy":
        copy(argv[2], argv[3])
        return 0
    if len(argv) != 3 or argv[1] not in ("trim", "check"):
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    if argv[1] == "trim":
        trim(argv[2])
        return 0
    bad = unwanted(argv[2])
    for rel in bad:
        print(f"runtime_layout: {rel} may not be in a download or an export", file=sys.stderr)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
