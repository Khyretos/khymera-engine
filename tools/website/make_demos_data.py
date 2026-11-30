#!/usr/bin/env python3
"""Writes docs/website/data/demos.json, the website's Demos section, from the games' and demos' own files.

    python3 tools/website/make_demos_data.py          write it
    python3 tools/website/make_demos_data.py --check  exit 1 when it is out of date

For every folder in games/ and demos/ with a game.json (the command_kit library apart): the title and description
(game.json), the guide's first paragraph, its "How it plays" or "The scenes" points and its Controls table
(README.md), the licensed art packs it uses (docs/ASSETS.md "What each game needs") and whether a browser build of it
is on the site (WEB). Pictures come from docs/website/data/demo_media.yaml.
"""

import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "docs_site"))
from book import PUBLIC_WORDS  # noqa: E402  the website names no folders, machines or other people

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "docs/website/data/demos.json"
SKIP = {"command_kit"}                     # a library the pet and platoon games share, not a game
WEB = {"template": "play/"}                # folder -> the page its browser build is played on
GAMES = {"kreative_destruction", "chaos_buddies"}  # the games; every other project is a "Demo plus"
FIRST = ["template", "showcase", "kreative_destruction", "chaos_buddies"]
PLAY_HEADS = ("how it plays", "the scenes", "what to try", "stations")


def plain(text):
    """Markdown with its links reduced to their words (their paths are the repository's, not the site's)."""
    text = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"\s*\((?:tasks?|batch|bug) [0-9a-z., -]+\)", "", text)
    for pattern, words in PUBLIC_WORDS:
        text = re.sub(pattern, words, text)
    # A tag written about ("real <textarea> elements") is code: as HTML it swallowed the rest of its page, the Play
    # button with it.
    spans = re.split(r"(`[^`]*`)", text)
    text = "".join(s if i % 2 else re.sub(r"</?[a-zA-Z][^<>`]*>", lambda m: f"`{m.group(0)}`", s) for i, s in enumerate(spans))
    return " ".join(text.split())


# Working notes (progress, whom it waits for) are for the guide in the manual, not for a visitor's first look.
NOTES = re.compile(r"\bKees\b|\bStatus\b|\btask \d|\bTASKS\.md|DECISIONS\.md")


def public(text):
    return "" if NOTES.search(text) else text


def sections(readme):
    head, body, out = "", [], {}
    for line in readme.split("\n"):
        if line.startswith("## "):
            out.setdefault(head, body)
            head, body = line[3:].strip().lower(), []
        else:
            body.append(line)
    out.setdefault(head, body)
    return out


def paragraph(lines):
    current = []
    for line in lines:
        s = line.strip()
        if s.startswith(("#", "|", ">", "```", "![", "<", "- ", "* ")) and not current:
            continue
        if not s:
            if current:
                break
            continue
        current.append(s)
    return plain(" ".join(current))


def bullets(lines, limit=7):
    out, take = [], None
    for line in lines:
        m = re.match(r"^(?:[-*]|\d+\.) (.*)", line)
        if m:
            if take:
                out.append(plain(take))
            take = m.group(1)
        elif take and line.startswith("  ") and line.strip():
            take += " " + line.strip()
        elif take:
            out.append(plain(take))
            take = None
            if not line.strip():
                continue
            break
    if take:
        out.append(plain(take))
    return out[:limit]


def table(lines):
    rows = []
    for line in lines:
        if line.strip().startswith("|"):
            cells = [plain(c) for c in re.split(r"(?<!\\)\|", line.strip().strip("|"))]
            if not all(re.fullmatch(r":?-{2,}:?", c or "---") for c in cells):
                rows.append([c.replace("\\|", "|") for c in cells])
        elif rows:
            break
    return {"head": rows[0], "rows": rows[1:]} if len(rows) > 1 else None


def packs():
    text = (ROOT / "docs/ASSETS.md").read_text(encoding="utf-8")
    block = text.split("## What each game needs", 1)[1].split("`khy_assets needs`", 1)[0]
    out = {}
    for name, cell in re.findall(r"^\| ([a-z0-9_]+) \| (.*) \|$", block, re.M):
        used = [p.strip() for p in cell.split(",")]
        out[name] = [p.split(" (")[0] for p in used if p.startswith(("POLYGON", "SIDEKICK"))]
    return out


def data():
    needs = packs()
    items = []
    for base in ("games", "demos"):
        for folder in sorted((ROOT / base).iterdir()):
            manifest = folder / "game.json"
            if not manifest.is_file() or folder.name in SKIP:
                continue
            info = json.loads(manifest.read_text(encoding="utf-8"))
            readme = folder / "README.md"
            parts = sections(readme.read_text(encoding="utf-8")) if readme.is_file() else {"": []}
            tries = next((bullets(parts[h]) for h in PLAY_HEADS if h in parts and bullets(parts[h])), [])
            control_head = next((h for h in parts if h.startswith("controls")), None) or next((h for h in parts if "control" in h), None)
            run = folder.name if folder.name != "template" else "starter_game"
            run = "khy_demo" if folder.name == "showcase" else run
            items.append({"id": folder.name.replace("_", "-"), "folder": folder.name, "kind": "game" if folder.name in GAMES else "plus",
                          "title": info.get("title") or info.get("name") or folder.name, "summary": plain(info.get("description", "")),
                          "intro": public(paragraph(parts.get("", []))), "try": [t for t in tries if public(t)],
                          "controls": table(parts[control_head]) if control_head else None,
                          "packs": needs.get("khy_demo" if folder.name == "showcase" else folder.name, []), "program": run,
                          "web": WEB.get(folder.name, "")})
    items.sort(key=lambda d: (FIRST.index(d["folder"]) if d["folder"] in FIRST else len(FIRST), d["kind"] != "game", d["title"]))
    return json.dumps(items, indent=1, ensure_ascii=False) + "\n"


def main(argv):
    text = data()
    if "--check" in argv:
        if not OUT.is_file() or OUT.read_text(encoding="utf-8") != text:
            print("make_demos_data: docs/website/data/demos.json is out of date: run python3 tools/website/make_demos_data.py", file=sys.stderr)
            return 1
        return 0
    OUT.write_text(text, encoding="utf-8")
    items = json.loads(text)
    print(f"make_demos_data: {len(items)} entries, {sum(1 for d in items if d['controls'])} with controls, {sum(1 for d in items if d['try'])} with things to try")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
