#!/usr/bin/env python3
"""The editor's own download holds what a beginner's first hour needs; anything missing fails the package.

    python3 tools/packaging/check_editor_package.py STAGE [--no-python]

STAGE is the packaged folder (editor/, games/, runtime/, install/), as package.sh --editor-only builds it. Checked:

* the starter game's program;
* the download's own Python (python/bin/python3, or python/python.exe on Windows): nothing to install
  (--no-python: a local test package made with package.sh --no-python, which skips this line);
* install/kits with each of this repository's kits, and the starter template in install/games/template;
* the mannequin's animation file in runtime/assets/animations;
* every manual page the editor or a lesson names: docs/NAME.md is runtime/manual/NAME.html.

Whether each kit's own files make a project is tools/packaging/check_kits_in_download.py's job.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
MANNEQUIN = "runtime/assets/animations/UAL1_Standard.fbx"
# The carried Python's interpreter: Linux, Windows.
PYTHON = ("python/bin/python3", "python/python.exe")
# A docs page named in a string the editor shows or opens.
NAMED = re.compile(r"\bdocs/([A-Za-z0-9_\-]+(?:/[A-Za-z0-9_\-]+)*\.md)\b")
# Stand-ins in messages that say what a page's name looks like, not pages.
PLACEHOLDERS = {"NAME.md", "X.md"}
# Pages of the open GAME's own docs/ folder that the editor makes or opens (G454: "Start docs/design.md" in the Docs
# panel), not pages of the engine's manual (U1 round 2: they were asked for as runtime/manual/design.html).
GAME_PAGES = {"design.md"}
# A Markdown link to another page: [words](page.md) or [words](../PAGE.md#part).
LINK = re.compile(r"\]\(\s*<?([^)\s>#]+\.md)(?:#[^)\s>]*)?>?(?:\s+\"[^\"]*\")?\s*\)")


def editor_pages(root=ROOT):
    """{page under docs/: the first editor source that names it}. Comment lines are not shown to anyone, so they do not count."""
    found = {}
    sources = sorted((root / "engine" / "src" / "modules").glob("Editor*")) + [root / "engine" / "src" / "modules" / "LiveLinkModule.cpp"]
    for source in sources:
        if not source.is_file():
            continue
        for line in source.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.lstrip().startswith(("//", "*", "/*")):
                continue
            code = line.split(" // ")[0]
            for m in NAMED.finditer(code):
                if m.group(1) not in PLACEHOLDERS and m.group(1) not in GAME_PAGES:
                    found.setdefault(m.group(1), source.name)
    return found


def lesson_pages(root=ROOT):
    """{page under docs/: the lesson that is it or links to it}."""
    docs = (root / "docs").resolve()
    found = {}
    for lesson in sorted((docs / "manual").glob("lesson-*.md")):
        found.setdefault(lesson.relative_to(docs).as_posix(), lesson.name)
        for m in LINK.finditer(lesson.read_text(encoding="utf-8", errors="replace")):
            if "://" in m.group(1):
                continue
            target = (lesson.parent / m.group(1)).resolve()
            if target.is_relative_to(docs):  # pages outside docs/ (a demo's README) are the book's own business
                found.setdefault(target.relative_to(docs).as_posix(), lesson.name)
    return found


def html_for(page, root=ROOT):
    """Where the offline manual puts docs/<page> (tools/docs_site/book.py out_for)."""
    p = pathlib.PurePosixPath(page)
    if p.name == "index.md" or (p.name == "README.md" and not (root / "docs" / p.parent / "index.md").exists()):
        return p.with_name("index.html").as_posix()
    return p.with_suffix(".html").as_posix()


def check(stage, root=ROOT, python=True):
    """What the download lacks, one line each. Empty: nothing."""
    stage = pathlib.Path(stage)
    problems = []
    if not any((stage / "games" / name).is_file() for name in ("starter_game", "starter_game.exe")):
        problems.append("the starter game's program is missing (games/starter_game)")
    if python and not any((stage / rel).is_file() for rel in PYTHON):
        problems.append("the download's own Python is missing (python/bin/python3 or python/python.exe): package.sh adds it unless --no-python")
    ours = sorted(p.parent.name for p in (root / "kits").glob("*/kit.json"))
    problems += [f"the starter kit {kit} is missing (install/kits/{kit}/kit.json)" for kit in ours
                 if not (stage / "install" / "kits" / kit / "kit.json").is_file()]
    if not ours:
        problems.append(f"no starter kits found in {root / 'kits'} to look for")
    for rel in ("install/games/template/game.json", MANNEQUIN):
        if not (stage / rel).is_file():
            problems.append(f"{rel} is missing")
    wanted = {**lesson_pages(root), **editor_pages(root)}
    for page, by in sorted(wanted.items()):
        rel = "runtime/manual/" + html_for(page, root)
        if not (stage / rel).is_file():
            problems.append(f"{rel} is missing: {by} names docs/{page}")
    return problems


def main(argv):
    args = [a for a in argv[1:] if a != "--no-python"]
    if len(args) != 1:
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    python = "--no-python" not in argv[1:]
    problems = check(args[0], python=python)
    for p in problems:
        print(f"check_editor_package: {p}", file=sys.stderr)
    if problems:
        return 1
    print(f"check_editor_package: starter game, {'Python, ' if python else ''}kits, template, mannequin and {len({**lesson_pages(), **editor_pages()})} manual pages are there")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
